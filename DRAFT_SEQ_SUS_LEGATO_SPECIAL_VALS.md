# DRAFT — Step special values `leg`, `sus`, `l+s` (Colloid legato and sustain)

**Date:** 2026-11-29. **Status:** draft for a later phase. Not scheduled; no code.
**Origin:** moved out of S106 (the generators phase), where it rode along as plan §7
(`S106_P1_GENERATORS_PLAN.md`) and schedule steps 7 and 9 (`S106_P1_IMPLEMENTATION.md`,
entries K-1..K-6 and L-1..L-15). The two S106 implementation runs are recorded in
`S106_P1x_FAILED_IMPLEMENTATION.md` and `S106_P1_IMPLEMENTATION.md` §13–§14.
**Depends on nothing in S106.** The S106 arp can use these values later (§6).

**Labels:**
- **Code:** read from the tree at `adfdb720`.
- **Measured:** taken from a build.
- **Est.:** an estimate, with its basis.
- **Verify:** for the deep dive to check.

---

## 1. What it is

Three new values of the step special `rol` (roll):

| Value | Name | Meaning |
|---:|---|---|
| 10 | `leg` | the step's note is legato: no restart of attack-decay |
| 11 | `sus` | no release during this step |
| 12 | `l+s` | both |

- They are settable from the STEP menu on every track.
- **Only Colloid acts on them**; on every other instrument the step plays as a plain step.
- Live record writes `leg` under a strict rule (§3.3). No recording ever writes `sus`.

## 2. Rules (carried from the S106 P1 plan; decided 2026-11-28)

- **G35** Only Colloid reads `leg`/`sus`/`l+s`. Live MIDI does not write them on a
  non-Colloid track. The menu can set them on any track.
- **G36** `sus` on a step: a note may not enter its release phase during that step. That
  is all `sus` does, so it has an effect only while Colloid's `col_sustain` row is `off`
  (FQ8).
- **G37** `leg` on a step: no restart of the attack-decay phase on that step, as
  written, whatever state the voice is in (FQ6). A `leg` set from the menu on a note in
  release leaves it in release (accepted, P1 R10).
- **G38** Neither: the normal rules.
- **G39** No recording writes `sus`. The paraphonic `col_sustain` automation and the
  release mechanism are unchanged.
- **G40** Live record writes `leg` (with the step active) only when all of these hold:
  - a note-on arrives while other keys are held;
  - one of those *other* keys is released within the same step;
  - the Colloid amp envelope is in attack, decay or sustain (not release or idle) at
    the note-on.
- **G41** Not in the PERF overlays. Portamento may come later.
- **FQ7** `sus` wins over `fil` < 100 on the same step.

## 3. Design (as worked out in S106; for the deep dive to confirm)

### 3.1 Encoding

- `stepRollRateNames` grows 10 → 13 entries; the STEP roll clamp 9 → 12.
- `seq_rollPpq()` is unchanged; it returns 0 for ≥ 10.
- **Hazard today (Code, P1 plan §1.6):** a stored roll ≥ 10 enters `seq_rollBegin()`,
  which returns at `ppq == 0` without firing, so the step is silent. Every roll-rate test
  must become a rate class test, with `SEQ_ROLL_IS_RATE()` true for 1..9 only. The
  sites: the trigger branch, the roll cut, the carry test, and the deferral record.
- Macros `SEQ_ROLL_IS_RATE/IS_GATE/HAS_LEG/HAS_SUS` in `sequencer.h` (P1 K-1).

### 3.2 Colloid behaviour

- **Legato trigger:** a twin `Colloid_triggerVoiceLegato()` over a shared static body.
  It skips only the three envelope stage writes (amp, filter, pitch); the note,
  velocity, gate, LFO retrigger and per-note draws are as for a first hit (P1 SD7).
- **The legato flag** rides in bit 7 of the pending trigger's `layers` byte, which only
  Tetrakt reads (bits 0..3). `instrumentManager_triggerTrack()` strips it (P1 L-1, L-7).
- **Sustain hold:**
  - at a passing `sus`/`l+s` step, TIM3 cancels the track's length window and requests a
    gate hold for the slot;
  - the slot consumes the hold before its release request: it renews the gate to the
    step length + 64 samples (two blocks, P1 SD8) and drops a pending window-end release;
  - forced releases still act;
  - RAM +6 B (`instrumentManager_gateHold[6]`), or none if the hold is encoded in the
    existing release-request byte (OD-L2).

### 3.3 Live record

- **Normal-mode held state** per track: the held count, the candidate step, and **the
  candidate's own key** (RAM +21 B).
- A release of **any key other than the candidate's own** on the candidate's step marks
  `leg` on the last recorded hit (`liveRec_markLegato()`; `l+s` if the step already
  holds a menu-set `sus`).
- The candidate's own release ends the candidate (S106 F-B4: counting releases alone
  marked `leg` on a tap).
- A read-only accessor gives the slot's Colloid amp stage; it returns "not sounding" for
  non-Colloid slots.
- `liveRec_lastHitStep[7]` (+7 B) records the step each hit was placed on.

## 4. Lessons from S106 that apply here

- **Extractable logic.** Put the trigger dispatch and the hold in small static helpers
  (the P1 revision-2 design: `seq_fireStepTrigger()`, `seq_firePlainStep()`,
  `seq_sustainHold()`). Host tests can then extract and test the real branch.
  Run 1's `seq_rolltypes` tested its own copy of the macros and proved nothing.
- **Slot ≠ track.** Tracks 6 and 7 share slot 5, so the hold request maps a track to
  its slot, and the step length comes from the triggering track.
- **The mixer body.** Run 1 attributed a +25-instruction change in
  `mixer_calcNextSampleBlock` to the hold consumption. Run 2 showed the same change with
  no hold code: it was code layout. The hold consumption itself does sit in
  `instrumentManager_calcSlotAsync()`, which is inlined into the mixer, so it does add
  per-block work there. Measure it on its own (hot loops exact; the per-block delta
  counted by the S093 rule).
- **Tests** compile firmware text with break proofs on the extracted text: CL-LEG1..4,
  RT-LEG/RT-SUS/RT-HOLD, NM-LEG1..5 (P1 revision 2 §L-14 has the laws).

## 5. Cost (Est.)

- Flash: Est. ≈ 1–1.5 KB. Basis: run 1's symbols (`col_trigger` 644 B LTO, the
  MidiNoteModes held-state code, `liveRec_markLegato()`, the sequencer helpers).
- RAM: +34 B as designed (6 + 21 + 7), or +28 B with OD-L2.
- CPU: no per-sample change; one TIM3 test per Colloid step; a small per-block cost in
  the slot's async (measure).

## 6. Interaction with the S106 arp (for when both exist)

The P1 plan's G27/FQ9 rule: an arp input step whose roll is `leg`, `sus` or `l+s` keeps
the arp's sequence position instead of restarting it, on every track whatever the
instrument. S106 P2 builds the arp without this rule (every input restarts). This phase
adds it, as one test in the arp build.

## 7. Open decisions

| # | Decision |
|---|---|
| OD-L1 | Whether `leg`/`sus` should apply to instruments other than Colloid later (G35 says Colloid only) |
| OD-L2 | Sustain hold: a separate 6 B array (P1 design), or a value of the existing `instrumentManager_gateRelease[]` byte (no RAM; the hold must not override a forced release) |
| OD-L3 | Whether the arp position rule (§6) lands with this phase or later |
| OD-L4 | The live-record rule's scope: MIDI and the chromatic keyboard only (P1), or also the paraphonic mode |
