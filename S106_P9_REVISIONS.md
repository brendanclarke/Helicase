# S106 P9 — The arp on live notes, with the transport running or stopped: revisions and plan

**Date:** 2026-11-30. **Branch:** `dev-ph7-alkaline`.
**Base:** the P8 working tree as assessed in `S106_P8_IMPLEMENTATION.md` §9 (uncommitted on
`8b4418f1`; image 727,416 B).
**Status:** diagnosis and plan, no code. A deep dive and a schedule follow once §8's questions
are answered.

**Labels:**
- **Code:** read from the tree for this document, with a location.
- **Est.:** an estimate, with its basis. The dive measures every flash figure before the
  schedule quotes it.
- **Verify:** for the deep dive.

**Binding rules that apply** (`MEMORY.md`, S106):
- RAM growth needs your sign-off;
- no per-sample DSP cost increase;
- the TIM3 order and the step-reset rule do not change; timing is read only from
  `seq_effectiveTrack*[]`;
- the Pattern region is never written from Morph or automation (S078);
- automation priority is unchanged; a MIDI write is a menu edit;
- live record writes only the Pattern (G30);
- no 1 ms blocking in the main loop or in any ISR at priority ≤ 4;
- no backward compatibility;
- reuse first, and a quoted flash figure is a measurement;
- any change to the AutoSave format, the `sceneset` keys or the target IDs is announced before
  you flash;
- no plan, schedule or implementation step edits `MEMORY.md` or `knowledge_files/`.

---

## 0. Summary

- **What you saw:** on a Colloid track with `arp` and intervals set, transport running, held
  notes on the chromatic overlay played only the held note itself. No arp.
- **Why:** P8 built only the **Pattern** arp. Its input is the track's recorded or entered
  steps, and it plays only during transport playback (plan §3.3).
  - Live notes (MIDI, the chromatic overlay, the PERF overlay) still play the voice directly.
  - The **live** arp (P1 G20/§6.6, `MNM_ARP`) was deferred: P8 plan §8 and Q4 ("commit and the
    live MIDI arp stay later").
  - With an empty Pattern, the arp therefore has nothing to play. **This is not a P8 defect, but
    P8 did not deliver what you expected.** I should have said plainly before your device test
    that held notes would not arpeggiate.
- **What you have now specified:**
  - **N1:** the arp retriggers **once per step of the track while something sustains the
    track**;
  - **N2:** the arp plays **with the transport stopped**, at the current BPM.
- **What P9 does:** adds the live arp, so held notes drive it:
  - **running transport:** in time with the track's steps;
  - **stopped transport:** on a free step clock at the track's step length.

  It reuses the P8 arp's sequence and velocity code, the note-mode key pool, the live engine's
  master-clock tick and the routed step read.
- **Cost (Est.):** flash ≈ 2.0–3.0 KB (P1 run-1 measured ≈ 1.5 KB for a smaller live arp);
  RAM ≈ 60–80 B SRAM1 (needs your sign-off, §6); no DSP cost; one mask test per track per step
  in TIM3.

---

## 1. Diagnosis (Code)

### 1.1 Where a held note goes

- **Chromatic overlay key** (`buttonHandler_chromaKeyOn()`, `buttonHandler.c:1727`):
  - a single-type key → `midiNoteMode_noteOn()`;
  - a flam/roll-type key → the overlay engine (`buttonHandler_overlayStart()`, `:1204`).
- **Received MIDI note** (`MidiNotes.c:182–197`): the BAR overlay takes it first, else
  `midiNoteMode_noteOn()`.
- **`midiNoteMode_noteOn()`** (`MidiNoteModes.c:624`) resolves the mode with
  `midiNoteMode_trackMode()` (`:170`):
  - `MNM_LAYER4` for a Tetrakt;
  - `MNM_PARA` for a Colloid on its own channel;
  - else `MNM_NORMAL`, which triggers the voice directly (`seq_triggerVoiceEx()`, with the
    S106 P4 key hold on a Colloid in sustain mode).
  - **No mode consults the generator.**
- **The P8 arp** fires only at a track's step events, through the routed read (`seq_stepRead()`,
  `sequencer.c:4024`), and only from the store built from the Pattern
  (`gen_rebuildTrack()` → `gen_arpBuild()`).
  - With the transport stopped there are no step events, so the Pattern arp is silent by
    design.

### 1.2 How to confirm on the device that the P8 (Pattern) arp works

Use the same track, `arp`, `in1` set (for example `+ 7`), transport running. Then either:
- **STEP page:** on step 1 set `rlt` = `sus`; on step 5 (no trigger) set `rlt` = `rel`. The arp
  plays steps 1–5, one note per step, through the intervals; or
- **live record (LATCH/OVERDUB):** with sustain mode on (choosing `arp` turned it on), hold a
  note for about a bar. From the next loop the recorded `sus`…`rel` span arpeggiates.

A plain step plays one transposed note (P8 R6). If either check stays silent, that is a P8
defect to raise before P9 starts (§8 Q1).

### 1.3 What already exists for the live arp (Code)

| Need | Existing mechanism | Where |
|---|---|---|
| A clock that runs with the transport stopped, at the current BPM | the live overlay engine's 96-PPQ tick, called before the running gate (internal sync) and from `seq_tick()` under external sync while stopped | `seq_processLiveTicks()` `sequencer.c:7505`; its comment `:7488–7503` |
| The track's step length | `stepScale_ticksQ8(seq_effectiveTrackScale[t])`, Q8.8 ticks, 1,536..49,152 (6..192 ticks), fits a `uint16_t` | `StepScale.c:83`; used by `seq_relStart()` |
| A note's gate | `seq_lenStart(track, fill)` (the `nln` window); `seq_firePlainStep()` | `sequencer.c:3796`, `:3947` |
| Held keys per track, in press order | the `MidiNoteModes` group pool (six groups, 388 B each, approved), today used by `MNM_PARA` | `MidiNoteModes.c` `midiNoteMode_newGroup()` `:237`, `findKey`/`removeKey` |
| Held-key count, the sustain-mode hold and its recording | `midiNoteMode_held[]`, `liveRec_gestureRelease()`, `liveRec_triggerIn()` | `MidiNoteModes.c:126`, `:703–720` |
| The arp's notes and velocities | `gen_arpOffset()`, `gen_arpVelocity()`, the field table | `GeneratorArp.c` (static today) |
| Running-transport note per step, with shuffle, micro-timing, deferral and the `nln` window | the routed read: the step event asks `seq_stepRead()` for trigger + specials | `sequencer.c:4024` and its callers |
| A plan for exactly this | P1 G20 / §6.6 (`MNM_ARP`, held set, root = lowest, other keys replace intervals, the store ignored under a hold, P1 FQ10); P8 plan §8 (run 1 measured `arpPublish` 636 B; `gen_live[]` +140 B) | `S106_P1_GENERATORS_PLAN.md` §6.6 |

---

## 2. Requirements for P9

| # | Requirement | Source |
|---|---|---|
| N1 | While something sustains the track, the arp plays one note per step of the track | you, 2026-11-30 |
| N2 | The arp plays with the transport stopped, at the current BPM | you, 2026-11-30 |
| G20 | MIDI notes drive the arp: the lowest held note is the root, active while it or another note is held; other held notes replace the intervals, within the field limits; one note at a time, on Colloid too | P1 (your decision) |
| — | Everything P8 does with the Pattern still holds when nothing live is held | P6/P8 |

**Readings this plan takes (correct any that are wrong):**
- **"Something sustains the track"** means a held live key on the track: a MIDI note, a
  chromatic-overlay single, and (Q6) a PERF overlay single. A Pattern `sus` window already
  sustains the track during playback (the P8 arp). A sustain pedal (CC64) is not in scope
  unless you say so (Q7).
- **"Once per step of the track"** is the track's own step length (its scale, `scl`) at the
  current tempo. That is the same rate as the Pattern arp.
- **"At the current BPM" with the transport stopped** means the master tempo the live overlay
  rolls already use. Under external sync with no clock arriving, nothing ticks, exactly as for
  live rolls today (§7 R4).

---

## 3. Design (proposal; the dive verifies each Code anchor)

### W1 — The live arp mode (`MNM_ARP`) in `MidiNoteModes`

- `midiNoteMode_trackMode()` returns `MNM_ARP` when the active Scene's generator for the track is
  `arp`. It takes precedence over `MNM_PARA` and `MNM_LAYER4` (P1 §6.6).
- **Note-on in `MNM_ARP`:**
  - the key joins the slot's group (press order; the pool `MNM_PARA` uses);
  - **no direct trigger and no key hold** (P1: "held notes do not trigger the voice directly");
  - the held count and the LiveRecord report stay as in `MNM_NORMAL`, so recording and the
    sustain-mode hold record exactly as today (G30);
  - the live arp is (re)published (W2).
- **Note-off:** the key leaves the group. The last key-up ends the live arp and the
  sustain-mode hold (as today), and the track returns to its store at its next step.
- **Mute, Scene change, type change, track change:** a muted track consumes its notes, as today.
  `midiNoteMode_service()`'s revalidation ends an `MNM_ARP` group whose track is no longer
  `arp`, as it does for `MNM_PARA`.

### W2 — What the live arp plays (foreground)

- **One key held:** root = the key; intervals, `oct`, `dir`, `vel`, `nln` from the track's
  effective lanes, the same sequence the Pattern arp builds.
- **Several keys held:** G20. Q2 picks between G20's literal rule and the chord-as-notes form.
- **All intervals `off` with one key:** pass, so the key plays the voice directly as
  `MNM_NORMAL` does (G22). With several keys the keys supply the notes, so the arp runs.
- **Velocity:** the newest key's velocity is v; the `vel` pattern applies per note, with k
  counted from the hold's start.
- **Position:** starts at 0 on the first key of a hold. It is kept while keys stay held (P1
  §6.6), so adding or releasing a key changes the notes, not the place in the sequence.
- **Mechanism (reuse):**
  - `GeneratorArp.c`'s sequence builder (U/S lists), `gen_arpOffset()` and `gen_arpVelocity()`
    become shared helpers. The Pattern build and the live arp call the same code; nothing is
    duplicated.
  - The foreground keeps a per-track **next-note mailbox** (note, velocity, fill), refilled
    after each fired note. TIM3 only fires what is in the mailbox. It never computes a
    sequence. That is also why it is not given the whole sequence (P1's 140 B `gen_live[]`).

### W3 — When it plays (the clock)

- **Transport running (N1):** at the track's step events.
  - The routed read (`seq_stepRead()`) returns the live mailbox's note as the step's trigger
    and specials while the track has a live arp. The existing step machinery then applies
    everything P8's store notes get:
    - shuffle and micro-timing deferral;
    - the `nln` window (`seq_firePlainStep()` → `seq_lenStart()`);
    - the step-reset rule.
  - The store (Pattern arp) is ignored under a live hold (P1 §6.6).
  - **Verify:** the deferred re-read (`seq_fireDeferred()`) and the ramp predictor call
    `seq_stepRead()` too. The mailbox is advanced once per step event, never per read.
- **Transport stopped (N2):** a per-track Q8.8 step accumulator in the live engine's tick
  (`seq_processLiveTicks()`, `SEQ_LIVE_ARP`).
  - Each master tick subtracts 256.
  - At ≤ 0 the mailbox note fires (`seq_triggerVoiceEx()` reset 1, no `SEQ_TRIG_KEY`, then the
    `nln` window), and one step length is added.
- **First note:** Q3. Recommended: it plays at the key press, so there is no latency of up to a
  step. The next note follows:
  - running: at the first track step boundary at least half a step after the press;
  - stopped: one step length after the press.
- **Transport start or stop during a hold:**
  - start: the live arp moves to the step events at the first step;
  - stop: it continues on the free clock from the last note.
  - The position is kept either way.

### W4 — The output note

- Each arp note is a plain resetting trigger with no `SEQ_TRIG_KEY` (V7), and its gate is the
  `nln` window. On a Colloid it never holds (no `SEQ_TRIG_HOLD`). The key is held, but the
  note is not.
- Velocity ≥ 1; note clamped 0..127; no condition (live notes have none).

### W5 — The PERF overlay (Q6)

PERF VOICE overlay singles reach the voice through `buttonHandler_overlayStart()`, not the note
modes. If they should sustain the arp, their start and end call the same live-arp key on/off as
W1, with the overlay's note. Overlay flams and rolls keep their own engine.

### W6 — Recording (G30; Q5)

- Live record still writes the **input**: the held keys as today, with sustain-mode `sus`, `s-l`
  and `rel`.
- On playback the **Pattern** arp re-plays one root per input step. That matches a one-key live
  arp exactly.
- A held **chord** records as overlapping `s-l` steps, so it plays back as root changes, not as
  a chord arp (§7 R2).
- Recording the arp's **output** is the later commit (`cmt`).

### W7 — Tests

- **Host:** `gen_arp` gains the shared-helper laws (the Pattern build unchanged:
  GA-1 … GA-14 must still pass).
- **New `midi_test` laws** (the note-mode module is already host-tested there, NM-*):
  - `MNM_ARP` precedence over `MNM_PARA`/`MNM_LAYER4`;
  - no direct trigger;
  - the held set and root rule (Q2);
  - the mailbox advance once per step;
  - pass with one key and all intervals off;
  - the last key-up ends the arp.
- **The stopped-transport accumulator:** a host law on the extracted tick function: one fire per
  step length, Q8.8 exact over 1,000 ticks at a triplet scale.
- **Device:** §5.

---

## 4. Carried from P8 (`S106_P8_IMPLEMENTATION.md` §9)

| Item | State | P9 |
|---|---|---|
| A1: P8 flash +8,472 B over the plan's +7,400 line | needs your answer | — (Q8) |
| A4: a track change on the Generator page can leave the cursor on a hidden cell | proposed fix, < 60 B | **in P9** (recommended; Q9) |
| A5: a step held across a mode change keeps flashing | needs a device check | in P9 if the device shows it |
| F-6: `GEN_BUILD_BUDGET_US` from the `'p'` n = 26..28 records | needs your device run | the same run as §5 |
| P8 device test (plan §9) | not yet reported | items 1–14 still apply; §5 adds the live items |

---

## 5. Device test (after P9)

1. **Pattern arp unchanged:** §1.2's two checks; P8 plan §9 items 1–5.
2. **One key, transport running:** hold a chromatic key. Arp notes play once per track step, in
   time with the Pattern on other tracks. Change `scl`: the rate follows. Release: it stops at
   once, and the track's own Pattern resumes at its next step.
3. **One key, transport stopped:** the arp plays at the BPM; change the BPM while holding and the
   rate follows.
4. **Chord** (Q2): hold C-E-G; the chosen rule is audible. Add and release keys: the position
   continues.
5. **First note** (Q3): it sounds at the press, with no double note at the next step boundary.
6. **MIDI keyboard** on the track's channel and on G; a Colloid on its own channel: the arp, not
   paraphonic (`MNM_ARP` precedence).
7. **Intervals all `off`, one key:** the key plays the voice directly (pass).
8. **Shuffle and micro-timing** on the track: arp notes are deferred like Pattern steps
   (running).
9. **Transport start and stop during a hold:** no gap, no double note.
10. **Recording** (LATCH, one key held for a bar): the next loop plays the same arp from the
    Pattern (W6).
11. **PERF overlay single** (if Q6 = yes).
12. **CPU:** the worst Scene, seven arp tracks held live: no new underruns. This is also F-6's
    `'p'` n = 26..28 capture.

---

## 6. Cost (Est.; the dive measures)

| Part | Est. | Basis |
|---|---:|---|
| `MNM_ARP` on/off, group use, precedence, revalidation | 600–900 B | `MNM_PARA`'s on/off are ≈ 1 KB of similar shape (`MidiNoteModes.c:448–620`) |
| The mailbox refill (shared sequence helper, root/interval rule) | 500–800 B | P1 run 1 `arpPublish` 636 B |
| The routed-read branch and the stopped-transport tick | 300–500 B | `seq_processLiveTicks()`'s roll branch is of similar size |
| `GeneratorArp.c` refactor to shared helpers | ±200 B | moves, not new code |
| A4 fix | < 60 B | P8 §9 |
| **Total** | **≈ 1.6–2.5 KB** | flash headroom 26,248 B; practical ceiling 9,864 B |

**RAM (for your sign-off):**

| Row | Owner | Region | Bytes | Object |
|---|---|---|---:|---|
| L | `MidiNoteModes.c` / `sequencer.c` | SRAM1 | ≈ 56 | per track: mailbox note, velocity, fill (3); position, k (2); Q8.8 accumulator (2); flags (1) |
| — | the group pool | SRAM1 | 0 | already allocated (approved 2,404 B) |

**CPU:**
- No per-sample or per-block DSP cost.
- TIM3: one mask test per track per step event, and per master tick while stopped (seven
  tests, only tracks with a live arp do work).
- Foreground: one mailbox refill per fired note (tens of µs at most).

---

## 7. Risks

- **R1 Two writers of a track's notes.** Under a live hold the store must not also fire (W3).
  The routed read takes the live mailbox first. A missed path (deferred fire, ramp predictor)
  would double notes. Host laws and device item 8 cover it.
- **R2 Live chord ≠ recorded playback** (W6). Recording a held chord gives root changes on
  playback, not the chord arp. One key records and plays back the same.
- **R3 First-note timing** (Q3). An immediate first note plus a grid-aligned second note can sit
  closer than a step. The half-step rule prevents a flam but makes the second gap
  irregular.
- **R4 External sync, stopped, no clock:** no ticks, so a stopped live arp is silent. This is
  the same as live overlay rolls today.
- **R5 Colloid paraphonic users:** `MNM_ARP` takes precedence, so an `arp` Colloid on its own
  channel loses paraphony while the type is `arp` (P1 decided this).
- **R6 TIM3 body change.** The routed read and the live tick change `seq_stepRead()` and
  `seq_processLiveTicks()`. They are measured; the loop gates must stay exact.

---

## 8. Open questions

Each has a recommendation, so "as recommended, except …" is a complete answer.

| # | Question | Recommendation |
|---|---|---|
| Q1 | **Before P9:** run §1.2's two checks. If the Pattern arp is silent there, that is a P8 defect, and P9 starts by fixing it | Run them first; report what you hear |
| Q2 | **Several keys held:** (a) G20 literally: root = lowest; each other key's distance from it replaces `in1`, `in2`, `in3` in press order; an interval not replaced keeps its lane value; the root itself sounds only if some interval is 0. (b) **Chord as notes:** root = lowest; the sequence is the held keys themselves (root included, up to four), over `oct`, in `dir` order; the lane intervals are not used while two or more keys are held | **(b).** Holding C-E-G then plays C, E, G. Under (a) it would play E, G and any leftover lane interval, without C |
| Q3 | **First note of a hold:** (a) at the track's next step (P1 §6.6; up to one step late); (b) at the press, the next one at the first step boundary at least half a step later (running) or one step later (stopped) | **(b)** |
| Q4 | **The `vel` pattern's k and window length** under a live hold: k counts from the hold's start, and W is open-ended. `rup`/`rdn`/`pk`/`zig`/`zag` need a length: use one sequence period (N notes) as W, repeating | Yes: W = one sequence period, k mod W |
| Q5 | **Recording:** keep G30 (live record writes the held keys as input), accepting R2 for chords, with output recording left to the later commit | Yes |
| Q6 | **PERF overlay singles** (VOICE buttons with the BAR overlay) sustain the arp too, with the overlay's note as the key | Yes. They are a key hold of the track since S106 P4 |
| Q7 | **Sustain pedal (CC64):** should a pedal keep the live arp running after the keys are released? | Not in P9; a later item if you want it |
| Q8 | **P8's flash overrun** (A1): accept +8,472 B | Accept; P9's ≈ 2.5 KB still leaves ≈ 7 KB under the practical ceiling |
| Q9 | **Fold P8's A4 fix** (cursor on a hidden cell after a track change) **into P9** | Yes |
| Q10 | **Files:** is the live arp's code in `MidiNoteModes.c` (the mode, held set and mailbox refill) and `sequencer.c` (the routed-read branch and the stopped-transport tick), with `GeneratorArp.c` exposing the shared helpers? Any new file? | Yes to those three; no new file. The schedule is `S106_P9_IMPLEMENTATION.md` |
| Q11 | **RAM row L** (≈ 56 B SRAM1, §6) | Approve, with the dive's exact figure |

---

## 9. Follow-ups after the device test (2026-11-30)

**Status:** analysis and proposal, **no code yet**. The live arp from P9 works on the device
(your report). These three items change it.

**Your requests:**
- **F1 — velocity modes:** "the generator velocity modes don't seem to do anything". They
  should change the velocity at every retrigger of the arp (each step), taking the incoming
  velocity (MIDI, chromatic mode, the track's step) as the maximum and scaling from it. Tested
  in chromatic mode.
- **F2 — octaves:** a positive scale from 0 to +7. Negative intervals still sit below the
  played note, and each octave transposes the whole set up from there.
- **F3 — intervals:** each interval control has `off` in the middle, with 0 above it, −1 below
  it, and limits +63 and −63.

### 9.1 F1 — why the velocity modes are inaudible

There are two causes, one in the arp and one in the patch.

**Cause 1 (the arp; a defect against your intent).** The velocity pattern's position and length
come from the arp's *window*, not from the retriggers:
- **Live arp:** `gen_arpLiveNote()` passes k = p mod N and W = N, the sequence's period
  (`GeneratorArp.c:610`; Q4).
- **Pattern arp:** `gen_arpBuild()` passes k = the note's index in its window and W = the
  window's length (`:457–458`).
- `gen_arpVelocity()` then returns the input velocity unchanged for every pattern but `rnd`
  whenever W ≤ 1 (`:270`, the P8 Q24 rule "a one-note window plays v").

So in chromatic mode with one key and **one interval** at `oct 0`, N = 1 and every pattern
plays the key's velocity. With two or three intervals the mask patterns cycle inside N, so
`h-l` over N = 3 gives H L H | H L H…, not an alternation. The ramps span only N notes.
In the Pattern arp every plain step is a one-note window, so no pattern changes anything there.

**Cause 2 (the patch; not a code defect).** A Colloid uses the trigger velocity **only**
through the platform's velocity modulation: `Colloid_triggerVoice()` feeds it to
`velocityModulators[slot]` and `instrumentManager_applyVelocityModulationTarget()`
(`ColloidVoice.c:1289–1290`). There is no built-in velocity-to-level. The routing is the
Colloid's Velocity page, `velo_mod_dest` and `velo_mod_amount` (`ColloidParameters.c:359–360`).
- With no destination set, *every* velocity change is silent, from the arp, MIDI or the
  Pattern.
- **Check:** set the destination to the amp level (or the filter) and the amount high, then
  compare `---` with `h-l`.

**Result (2026-11-30, device):** Cause 2 was the cause you heard. Two sources were driving the
level, so the velocity destination was masked. With that cleared, the arp's velocity reaches the
voice. The velocity path needs no code change: the trigger passes `vol` through
`seq_triggerVoiceEx()` → `voiceControl_noteOn()` → `Colloid_triggerVoice()` → the velocity
modulation node. Cause 1 still stands as a separate defect: at N = 1, and in every Pattern-arp
plain step, the patterns do nothing, and at small N they cycle inside the period. F1 is still
needed for the per-retrigger behaviour you described.

The chromatic keyboard's singles always play one velocity per BAR type (127, 100, 64 or 32;
`buttonHandler.c:1789`). That is the maximum the patterns scale from, as you describe.

**Proposed fix (F1):**
- **Position:** k = the retrigger count, never the window or the period.
  - Live arp: notes since the hold began (the arp's position p, kept across key changes).
  - Pattern arp: the note's order in the loop, counted in the build's walk order (the walk
    starts at the first reset input), so consecutive plain-step notes alternate too. The order
    repeats identically every loop, so a rebuild changes nothing audible.
- **Max:** v, the input velocity (the key's, or the input step's). Every pattern scales from v
  and never exceeds it, as now.
- **The W ≤ 1 rule is removed.** Every pattern acts on every retrigger.
- **Pattern lengths** become fixed cycles:

  | `vel` | Per retrigger k (H = v, L = v / 2, at least 1) |
  |---|---|
  | `---` | v |
  | `h-l` `l-h` `hll` `hhl` `lhl` `hl3` `tre` `cin` | the mask at k mod its length (2, 2, 3, 3, 3, 4, 8, 8), unchanged |
  | `rup` | a ramp over a fixed cycle of R retriggers: v × (25 + 75 × (k mod R) / (R − 1)) / 100 |
  | `rdn` | the reverse ramp over R |
  | `pk` | up then down over R (peak at R / 2) |
  | `zig` / `zag` | even k: v; odd k: the `rup` / `rdn` value at k mod R |
  | `rha` | k = 0: H; then H or L by the seeded draw at k |
  | `rnd` | 50..100 % by the seeded draw at k |

  R = 8 is proposed (half a bar of 1/16 steps; Q12).
- **Code:** `gen_arpVelocity(pat, v, k, seed)` (the W argument goes); both callers pass the
  retrigger count. The P8 laws GA-11 and GA-17 change with it. A new law: consecutive
  plain-step arp notes alternate under `h-l`.

### 9.2 F2 — octaves 0 to +7

**Today (Code):**
- `oct` is eight *sets*: `0 +1 +2 +3 -1 -2 +-1 +-2`, from `gen_arpOctLo[]` and
  `gen_arpOctCount[]` (`GeneratorArp.c:95`, `:115–116`).
- A set can start below the played octave.
- The field switches at 50 % under Morph (no `ORDERED` flag, `:143`).

**Proposed:**
- `oct` = 0 … +7, the number of octaves **above** the played one that the sequence climbs
  through (value n plays octaves 0 … n).
- The interval set is repeated unchanged in each octave, so a negative interval stays below its
  octave's root and moves up 12 semitones with it. For example, `in1 0`, `in2 -5`, `oct +1`
  plays 60, 55, 72, 67 from a played C (60). Names: `  0`, ` +1`, …, ` +7`.
- `oct` becomes `ORDERED`, so Morph steps one octave at a time (Q13).

**Consequences:**
- **Sequence length:** N grows to 3 intervals × 8 octaves = 24 (Pattern arp) and 4 keys × 8 =
  **32** (live chord), so `ARP_MAX_NOTES` 20 → 32. `skp`'s period 2N reaches 64; the 8-bit
  position still holds it.
- **Offsets:** interval ±63 plus 7 octaves (84) reaches +147, beyond `int8_t`, so the sequence
  lists and `gen_arpOffset()` move to `int16_t`. That is +64 B of stack (two lists of 32),
  foreground only. Notes still clamp to 0..127.
- **Stored data:** a lane 3 byte keeps its bits but changes meaning (for example `-1`, value 4,
  becomes `+4`). No migration (the standing rule). Re-set `oct` on existing arp tracks.

### 9.3 F3 — `off` in the middle of each interval

**Today (Code):** raw 0 = `off`, 1..127 = −63..+63, 64 = the root (`GEN_FIELD_OFF_ZERO |
GEN_FIELD_SIGNED`, `GeneratorArp.c:137–142`), so turning the knob from `off` goes straight to
−63.

**Proposed raw layout (7 bits, 128 values):**

| Raw | 0 | … | 62 | **63** | 64 | 65 | … | 127 |
|---|---|---|---|---|---|---|---|---|
| Shows | −63 | … | −1 | **off** | 0 | +1 | … | +63 |

- Turning down from `off` gives −1, and up gives 0, +1, ….
- Default = 63 (`off`), so a new arp still passes (G22).

**Engine change (type-agnostic, reusable by later types):** one new field flag,
`GEN_FIELD_OFF_MID` (the middle value, count / 2 − 1, is `off`; below it is value − 63, above
it value − 64), with one decode helper used everywhere a field's off state or signed value is
read:
- `gen_fieldText3()` (`GeneratorEngine.c:208`): `off`, `-NN`, `  0`, `+NN`. The root shows
  `  0`, not `+ 0` (Q14);
- `gen_passes()` (`:471`): the pass test reads "off" through the helper (today `value != 0`);
- `gen_morphLanes()` (`:385`): an ordered middle-off field interpolates in **semitones**
  (−2 → +2 passes through 0, never through `off`); `off` on either side switches at 50 %, as
  today;
- the arp's two interval reads (`GeneratorArp.c:380`, `:576`) use the helper instead of
  `v − 64`.

`GEN_FIELD_OFF_ZERO`/`GEN_FIELD_SIGNED` stay for any type that wants them (the host type `tst`
uses `OFF_ZERO`).

**Consequences:**
- **Lane automation and held-step edits** store the raw byte; nothing changes in those paths.
- **The STEP automation editor** shows lane 0–2 bytes raw (P8 Q27), now with 63 = `off`.
- **Stored data — read this before flashing:**
  - an interval stored as **0** (`off` today) will read as **−63**;
  - so every existing arp track whose intervals are `off` will start arpeggiating five octaves
    down;
  - an interval at the root (64) stays the root, and every non-negative interval keeps its
    value;
  - a negative interval −n (stored 64 − n) moves one semitone: it reads −(n − 1).

  No migration (the standing rule). **Re-choose `arp` on each existing arp track** (the type
  change writes the new defaults) **or set its intervals again.** This is a change in what
  stored lane bytes mean, not in the AutoSave format, `sceneset` keys or target IDs; it is
  announced here under the P7 warning rule anyway.

### 9.4 Cost (Est.; the implementation measures)

| Part | Est. |
|---|---|
| F1: the retrigger count in both callers, fixed ramp cycles, the W rule removed | ±100 B |
| F2: tables, `int16_t` lists, `ORDERED` | +50–150 B flash; +64 B stack |
| F3: the `OFF_MID` flag and decode helper in three engine paths, the arp's two reads | +150–300 B |
| RAM | 0 B static |

No TIM3, mixer or render change: all of it is foreground (the builds, the live arp's note
source, the menu text).

### 9.5 Tests to change or add

- **`gen_arp`:**
  - interval raw values in every law (`off` 0 → 63);
  - GA-1 defaults (lanes 0–2 = 63);
  - GA-9 (octave sets → 0..+n with a negative interval: 60, 55, 72, 67);
  - GA-11/GA-17 (velocity per retrigger, ramp cycle R);
  - GA-14 (Morph in semitones across 0);
  - new laws for the F3 display, for `off` in the middle, and for consecutive plain-step notes
    alternating under `h-l`;
  - GA-7's "every note visited" bitmask widens to 64 bits (N up to 32).
  - **Breaks:** decode the negatives one off (value − 64 below the middle) → the F3 laws fail;
    restore W ≤ 1 → the plain-step `h-l` law fails.
- **`gen_engine`:** a law for the `OFF_MID` pass rule and text through the engine's own field
  path.
- **`menu_genfield`, `scene_targets`, MIDI suite:** unchanged (their types use `OFF_ZERO` or no
  fields).

### 9.6 Open questions

Each has a recommendation, so "as recommended, except …" is a complete answer.

| # | Question | Recommendation |
|---|---|---|
| Q12 | **Ramp cycle R** for `rup`/`rdn`/`pk`/`zig`/`zag`: a fixed number of retriggers (8 = half a bar of 1/16 steps), or 16 (a bar), or the sequence period N (today's live rule, which is what made them flat at N = 1)? | **8** |
| Q13 | **`oct` under Morph:** step one octave at a time (`ORDERED`), or switch at 50 % as today? | Step (it is now one ordered scale) |
| Q14 | **The root's display:** `  0` (no sign), or keep `+ 0`? | `  0` |
| Q15 | **The Pattern arp's velocity counter:** the note's order in the loop, so plain steps alternate (proposed); or reset per input window (today, so a plain step always plays v)? | Order in the loop |
| Q16 | **Stored arp tracks after F2/F3** (§9.3): accept the meaning change and re-set the arp tracks by hand (no migration, the standing rule)? | Yes, with the warning above before you flash |
| Q17 | **Velocity check on the device:** confirm that your Colloid patch has a velocity destination and amount (Cause 2) when you test F1 | **Answered:** the velocity reaches the voice. A second level source was masking it. Cause 1 remains |

---

## 10. Step Multiple — the arp's repeat interval (2026-11-30)

**Status:** design and questions, **no code yet**. F1–F3 (§9) are implemented
(`S106_P9_IMPLEMENTATION.md` §9).

**Your request:**
- A new arp parameter, **Step Multiple**, that is **not automatable**: the arp's repeat
  interval, in steps of the track.
- Default **1**, one note per track step. That is also the shortest: it is the shortest repeat
  the track can record.
- Values `1`, `1d` (dotted, 50 % longer), `2`, `2d`, `3`, `3d`, and a triplet (`t`) form of
  each. Nothing beyond 3.
- Each repeat is placed inside its step by an automatic `tim` (micro-timing) delay, according
  to the multiple.

### 10.1 What the values mean (Q18 — please read this one first)

Take the usual musical meanings (dot = × 1½, triplet = × ⅔). Then **only six of the twelve
names are different lengths of at least one step**:

| Name | Length (steps) | Notes land at (fraction of their step) | Note |
|---|---|---|---|
| `1` | 1 | 0 | the default |
| `1d` | 1½ | 0, ½ | |
| `2` | 2 | 0 | |
| `2d` | 3 | 0 | **same as `3`** |
| `3` | 3 | 0 | |
| `3d` | 4½ | 0, ½ | |
| `1t` | ⅔ | 0, ⅔, ⅓ | **shorter than one step:** some steps would need two notes. The track fires at most one trigger per step event, and you set 1 as the floor |
| `1dt` | 1 | 0 | **same as `1`** (a dotted triplet is always the straight value: 1½ × ⅔ = 1) |
| `2t` | 1⅓ | 0, ⅓, ⅔ | the only triplet that lands inside steps |
| `2dt` | 2 | 0 | same as `2` |
| `3t` | 2 | 0 | same as `2` |
| `3dt` | 3 | 0 | same as `3` |

So the literal twelve give a knob with five duplicates, one value that cannot play, and a single
triplet feel (`2t`). Three ways forward:

- **(a) Recommended: the distinct lengths, in length order, with musical names.**
  - The list: `  1` (1), ` 2t` (1⅓), ` 1d` (1½), `  2` (2), ` 4t` (2⅔), `  3` (3), ` 3d` (4½).
  - `4t` is added because it is the other triplet that lands inside steps (3 notes across 8
    steps) and is still under 3 steps.
  - Seven values, ordered, so turning the knob always lengthens or shortens the interval.
- **(b) Your twelve names with "t" meaning × 4/3** (three notes in the span of four).
  - `1t` = 1⅓, `2t` = 2⅔, `3t` = 4, `1dt` = 2, `2dt` = 4, `3dt` = 6.
  - Every value is at least one step, and there are two triplet feels.
  - But the names disagree with musical convention, and three entries still repeat (`2d` = `3`,
    `1dt` = `2`, `2dt` = `3t`).
- **(c) The twelve literally**, with `1t` clamped to `1` and the duplicates kept.

The design below works for any of these. Every length is a whole number of **sixths of a step**,
and every in-step position is 0, ⅓, ½ or ⅔.

### 10.2 Where the value is stored: not a lane (Q19)

**Why it cannot be an ordinary field (Code):**
- The five 7-bit lanes are full. `in1`/`in2`/`in3` use lanes 0–2, `oct`+`nln` use lane 3 and
  `dir`+`vel` use lane 4 (`GeneratorArp.c:151–163`).
- Lanes are also exactly what makes a field automatable, Morph-able and editable per held step.
  Step Multiple must be none of those.

**Proposed: a 4-bit "aux" field in the track's generator type byte** (zero RAM, no AutoSave
format change):
- **The type byte** (`SceneData.h:176–202`) holds the type id in bits 0..6 and `ato` in bit 7.
  Only two types exist.
  - Narrow the type id to bits 0..2 (8 types; registry order is still the schema).
  - Give bits 3..6 to one non-automatable field per type, the **aux field**.
  - Every read already goes through `GEN_TYPE_MASK` (`GeneratorEngine.h:44`; 10 sites: engine
    `:142`, `:584`, `:662`, `:881`; menu `:5416`, `:5457`, `:5469`, `:5482`, `:5518`,
    `:5524`). The mask becomes 0x07. The writers that rebuild the byte (`gen_setType()`, the
    menu's `ato` toggle at `menu.c:5482`) keep or reset the aux bits explicitly.
- **Type-agnostic, in the engine:**
  - A field whose lane is `GEN_LANE_AUX` (5) reads and writes the aux bits. `gen_effectiveLanes()`
    returns it as a sixth entry of the lane image, so a type's build and the live note source
    read it like any field.
  - It is **never** morphed: its Morph image equals Normal.
  - It is never a lane target, because `sceneModTarget_genLaneOf()` maps lanes 0..4 only.
  - It has no held-step overrides: `gen_setStepOverride()` refuses lane 5.
  - A type change writes its default, as for every field ("all settings reset on a type
    change").
- **Stored data:** existing arp tracks have aux bits 0, which reads as the first value, `1`.
  Nothing to redo. The `sceneset` key `gen_type` keeps its format; only the bits mean more.
  Announced here under the P7 rule anyway.
- **The alternative** is a new 7-byte array per Scene (`gen_aux[NUM_TRACKS]`): +119 B RAM
  (7 × 17 Scenes), an AutoSave cell range change (v4 → v5), a new `sceneset` key and the
  Preset field lists. It costs more and does nothing extra for one field per type.

**On the page (Q20):**
- The Generator page's sub-page 1 has `ato` in cell 0, cell 1 reserved for the commit cell
  (AQ8), and cells 2–7 empty (`menuPages.h:252–268`).
- Proposed: **cell 2**, `mul` / `StepMult`, the values' names as in §10.1.
- It shows when the type has an aux field. `menu_genCellVisible()` (`menu.c:5356`) gains one
  test.
- **While steps are held** on the Generator page, it still edits the Scene's value: there is no
  per-step value to show.

### 10.3 Timing model

**Units:** M6 = the multiple in sixths of a step. Under (a): 6, 8, 9, 12, 16, 18, 27; under (b)
up to 36. One byte.

**The in-step position as a `tim` value:**
- `tim` is a 0–99 % delay of the track's own step. The step event turns it into master ticks
  as `(step ticks × tim) / 100`, truncated (`sequencer.c:4605–4613`).
- Mapping: ⅓ → **34**, ½ → **50**, ⅔ → **67**. The round-up makes the truncation land on the
  exact tick for every even step length. For example, at 1/16 (24 ticks): 8, 12 and 16 ticks.
- The worst error is one master tick, at the 192-tick step: ⅓ gives 65 instead of 64.
- `tim` < 100 always, so a repeat is never pushed past its own step. The existing "flush a
  pending deferral at the next step event" rule (`:4590–4596`) never cuts one off.

**Shuffle (Q21):** the step event adds shuffle to `tim` on odd steps (`:4599–4603`), for every
Pattern step. An arp note that lands on an odd step would get both.
- **Recommended:** keep that. It is what a hand-entered step with that `tim` would do, and
  `1d` under shuffle still swings.
- The alternative is to skip shuffle for in-step arp notes, which needs a flag through the
  deferral.

### 10.4 The live arp, transport running

P9 today: the routed read gives every non-guarded step the mailbox note with `tim` 0
(`seq_stepRead()`, `sequencer.c:4111–4126`). The fire is counted in `seq_firePlainStep()`
(`:4016–4033`).

**Proposed: one decision per step event, made before any reader.**
- **Where:** right after the step index moves in `seq_advanceTrackStep()` (`:4296–4303`).
  That is before the muted-step probe (`:4340`), the main read (`:4404`) and any deferred re-read
  of the same step. Every reader of the step then sees the same answer, as P9 requires.
- **New per-track state** (TIM3-owned):
  - `seq_liveArpPhase[t]`: sixths from this step's start to the next arp note.
  - `seq_liveArpTim[t]`: this step's note `tim`, or 0xFF for no note this step.
- **At each step event of an armed track:**
  - inside the guard: no note;
  - else, if the phase is < 6: a note at `tim` = the position of `phase / 6` (0, 34, 50 or 67);
    then phase += M6 − 6;
  - else: no note; phase −= 6.

  With M = 1, M6 = 6, so the phase stays 0 and every step plays: exactly today's behaviour.
- **`seq_stepRead()`'s live branch** returns a trigger only when this step has a note, with
  `sp->timing` = that `tim`. The existing deferral then places it. The fire count stays in
  `seq_firePlainStep()`, so only real notes advance the position (and F1's velocity counter).
- **The first note of a hold** keeps P9's Q3 (b): it sounds at the press, and the half-step
  guard prevents a flam.
  - The guard's end now anchors the grid: the first step event after it sets the phase to
    M6 − 6, so the second note lands M − 1 steps after that boundary (with its `tim`).
  - The gap from the first note to the second is therefore between M − ½ and M + ½ steps, the
    same rule P9 uses for M = 1.
- **A muted track:** the phase keeps advancing with the grid, so an unmute stays in time. The
  note neither plays nor counts (P9 I-9).
- **Step Multiple changed during a hold:** the new M applies from the next note. If the phase is
  ≥ the new M6 (a long wait left over from a longer multiple), it is clamped to M6 − 6.

### 10.5 The live arp, transport stopped

- The stopped clock adds **M × one step** (Q8.8 master ticks) per note instead of one step
  (`seq_processLiveArpTicks()` `:7714`; restarted in `seq_firePlainStep()` `:4031`).
- Positions are exact, because the clock is already fractional, so no `tim` is needed.
- **Width:** `seq_liveArpRem[]` is `uint16_t` (`:990`). 4½ × the longest step (49,152) is
  221,184, so it becomes `uint32_t` (+14 B).
- **Transport stop during a hold:** unchanged. The next note comes when M steps have passed
  since the last.
- **Transport start during a hold:** the stopped rhythm should continue, not restart.
  - The first step event sets the phase from the time left in the stopped clock, rounded up to
    the next sixth.
  - That is one divide at the transport start, in TIM3.
  - P9 today simply plays at the first step; the dive checks this against P9's device item 9.

**Where M comes from:** `gen_arpLiveNote()` adds `mul6` to `gen_arp_live_note_t`
(`GeneratorEngine.h:229–233`). `seq_liveArpBegin()`/`Set()` (`:7766`, `:7787`) take it into
`seq_liveArpMul6[t]`, which TIM3 reads. TIM3 never touches the registry.

### 10.6 The Pattern arp (from recorded or entered steps)

**This matters for your "shortest it can record" point.** A held key records as a `sus` … `rel`
input (W6). Playback must repeat at the same multiple, or the recording and the live arp would
disagree.

**The build** (`gen_arpBuild()`, the note loop `GeneratorArp.c:490–524`):
- A window of w steps from input step s plays notes at s + k × M, for k = 0, 1, … while inside
  the window.
- Each note goes on step ⌊s + k × M⌋, with its position (⅓, ½, ⅔) as `tim`.
- The note count is ⌈6w / M6⌉, and the legato carry advances by that count.
- The `rel` cap (V5) applies to the last note at or inside the `rel` step.
- A plain input is a one-note window, so M changes nothing there.
- The velocity counter (F1, `vk`) counts notes, as now.
- Steps between repeats have no generated trigger. They play silence, not the Pattern (the
  window owns them).

**Carrying the position in the store (Q22).** The store holds four specials per step: note,
velocity, fill, condition (`gen_spec[7][128][4]`, `GeneratorEngine.c:65`). It has no timing.
- **Recommended, 0 B: pack the position into the condition byte.**
  - Conditions are 0..36 (`PatternData.h:275`), so bits 6–7 are free.
  - A new slot kind, `GEN_SLOT_COND_POS`, decodes bits 0..5 as the condition and bits 6..7 as
    the position code (0, 34, 50, 67) into `sp->timing`.
  - The decode is one case in `gen_applySpecial()` (`:840`). The arp's slot map changes its
    fourth slot to it.
  - It is generic: any later type that places notes inside steps uses the same slot kind.
- **Alternative:** a fifth slot (`GEN_SPECIAL_SLOTS` 4 → 5) costs **+896 B RAM**
  (7 × 128).

### 10.7 Note length with a multiple (Q23)

`nln` is a percentage of **one step** (the step's `len`, `seq_lenStart()`), capped at 100. With
M = 3 and `nln 100`, each note sounds for one step, then two steps of silence.
- **Recommended:** keep `nln` as a fraction of one step. A gate longer than a step needs the
  hold machinery (`sus`/`rel`), which the arp's notes deliberately do not use (W4).
- Making it a fraction of the repeat interval would need longer gates. That is a separate
  change, and on a Colloid it means holding notes.

### 10.8 Cost (Est.; the implementation measures)

| Part | Est. |
|---|---|
| Engine: aux field (type-byte bits, lane image entry 5, no Morph/target/override, default on type change) | 200–350 B |
| `GEN_SLOT_COND_POS` decode | 40–80 B |
| Arp: the value table, the Pattern build's multiple and positions, `mul6` in the live note | 200–350 B |
| Sequencer: the step-event phase decision, the read's `tim`, the stopped clock × M, `uint32_t` remainder, the transport-start phase | 200–350 B |
| Menu: the sub-page 1 cell and its visibility | 80–150 B |
| **Total** | **≈ 0.7–1.3 KB** (headroom 22,932 B) |

**RAM (for your sign-off):**

| Object | Bytes |
|---|---:|
| `seq_liveArpPhase[7]` | 7 |
| `seq_liveArpTim[7]` | 7 |
| `seq_liveArpMul6[7]` | 7 |
| `seq_liveArpRem[7]` `uint16_t` → `uint32_t` | +14 |
| Storage (aux bits in the type byte; position bits in the condition slot) | 0 |
| **Total** | **≈ 35 B SRAM1** |

**CPU:**
- **TIM3:** a compare and an add per armed track per step event, plus the `tim` deferral
  already there.
- **Stopped:** one multiply when a note fires.
- No DSP or render cost.

### 10.9 Tests

- **`gen_arp`:**
  - a `sus` window under each multiple gives the right steps, the `tim` codes and the note count;
  - the legato carry across windows;
  - the `rel` cap on the last note;
  - a plain input unaffected;
  - the condition slot's position bits round-trip;
  - the live note carries `mul6`.
- **`gen_engine`:**
  - the aux field reads and writes only bits 3..6;
  - it is not morphed and not a target;
  - its default is written at a type change;
  - `GEN_TYPE_MASK` 0x07 keeps the type;
  - the `ato` toggle keeps the aux bits.
- **`seq_rollclass` (live arp):**
  - under `1d`, steps alternate between a note at 0 and a note at 50 %;
  - under `2t`, the pattern is note 0, then 34 %, then 67 %, then the next at 0, with no step
    holding two notes;
  - the guard anchor gives a first gap of M ± ½;
  - the stopped clock is exact over 3,000 ticks at 4½ × a triplet step;
  - a muted track keeps its phase;
  - a clamp on an M change.
- **Breaks:**
  - the phase not advanced on non-note steps → the `1d` law fails;
  - the position bits dropped in the slot decode → the Pattern law fails;
  - the aux bits overwritten by the `ato` toggle → the engine law fails.

### 10.10 Risks and limits

- **The ramp predictor.** `seq_rampPredict()` reads the *next* step through `seq_stepRead()`
  (`:5443`), but the live arp's decision is made per step event. So on a live-arp track with
  automation ramps, the prediction of the next step's deferral can be off by the arp's `tim`.
  The ramp ends at the wrong sub-step time, not on the wrong step. Accepted (as P9 L1/L2:
  automation under a live hold is a corner case).
- **Two triggers in a step** cannot happen with any value ≥ 1 step. This is why `1t` (⅔) is
  excluded under (a) and clamped under (c).
- **Odd-step shuffle** adds to the in-step position (§10.3, Q21).
- **External sync, stopped, no clock:** silent, as today (R4).

### 10.11 Open questions

Each has a recommendation, so "as recommended, except …" is a complete answer.

| # | Question | Recommendation |
|---|---|---|
| Q18 | **The value list** (§10.1): (a) the seven distinct lengths in length order (`1 2t 1d 2 4t 3 3d`); (b) your twelve names with t = × 4/3; (c) the twelve literally, `1t` clamped | **(a)** |
| Q19 | **Storage:** the aux bits of the type byte (0 B, type ids limited to 8) or a new per-track byte per Scene (+119 B RAM, AutoSave v5, a new `sceneset` key) | **Type byte** |
| Q20 | **Name and place:** `mul` / `StepMult`, Generator sub-page 1, cell 2 (next to `ato`); editable while steps are held, with the Scene value | Yes |
| Q21 | **Shuffle on in-step arp notes:** keep adding shuffle on odd steps (as any step with that `tim`), or skip it | **Keep** |
| Q22 | **The Pattern arp's position in the store:** pack it into the condition byte's spare bits (0 B), or a fifth special slot (+896 B RAM) | **Pack** |
| Q23 | **`nln` with a multiple:** a fraction of one step (recommended), or of the repeat interval (needs longer gates; a separate change) | **One step** |
| Q24 | **Transport start during a held live arp:** continue the stopped rhythm (the phase from the stopped clock), or restart at the first step (P9 today) | **Continue** |
| Q25 | **RAM ≈ 35 B SRAM1** (§10.8) | Approve, with the measured figure |
