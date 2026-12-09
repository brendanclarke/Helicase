# S109 P3 — Advanced FX fixes and the Alkaline level: plan

Your review of the landed S109 P2 effects, item by item, with what is wrong, why, what to do
about it, and what each fix costs. There are no code changes this turn.

**What the figures rest on (2026-12-09):**
- **Loop costs:** measured on compiled candidate loops. A scratch file, built with the firmware's
  own DSP flags around the landed `AdvFx.c`, was measured with `elf_looppath.py`. The same
  method reproduces the landed loops exactly, which checks it.
- **The Alkaline levels:** measured by rendering the landed Alkaline code on the host.
- **Records:** `tools/dsp_test/baselines/s109/p3/` holds `loops.txt` and `alk_level.txt`, and the
  probe sources (`probe.c`, `alk_level.c`, `alk_sweep.c`).
- **Not yet measured:** where a figure includes a per-block control part that does not exist
  yet, it says so. Those parts are built and measured in the schedule (§12), before anything
  is handed over.

Budgets (instructions a sample, from `advfx_cpu.py` on the landed image): every Advanced effect
type must cost no more than the chorus on its engine, **Alkaline 47.59, Colloid 46.75**.

---

## 0. Summary

### 0.1 Open items, first

| # | Item | Needs |
|---|---|---|
| O1 | **The Alkaline level: two causes found, and one thing only you can check.** It is quiet against everything else: it peaks 10 to 17 dB below full scale at any setting. Its level also moves 11 to 12 dB with its drive knob. What changed after your reboot cannot be reproduced on the host: the voice's own level does not drift over time. Your `AlkxTime` Scene file loads with the **bus compressor on** (`bus_comp_mode=1`, amount 62, sidechain 3), whatever was set by hand before the reboot. §8. | your answers in §8.4 |
| O2 | Decisions P3-D1 to P3-D8 (§11). Each has a recommendation. | you |
| O3 | **Several numbers are not final.** The per-block parts of the new phaser rate law, the fold types' control and the anti-click ramps on the stereo forms are not built yet. Their loops are measured; the totals in §9 use today's per-block figures for them and are marked. | the schedule's prototype |
| O4 | The P2 device items (the two-Advanced Scenes, by ear) and S109 P1's steps 9–10 and K5c are still open. P3 changes what P2's device run would test, so P2's run should be done on P3's code. | — |

### 0.2 Your points, short answers

| You asked | Answer |
|---|---|
| How many poles is the phaser, why so weak? | **4 poles** (4 first-order allpass stages, 2 notches). It is weak for three reasons I caused (§1), worst first: (1) its output is **dry + wet on the left and dry − wet on the right**, so the notches on each side are the other side's peaks, and in mono they cancel completely; (2) at mix 127 you hear the allpass chain alone, **which has no notches at all**; (3) feedback stops at 0.7. Then 4 stages is a mild phaser even when wired right. |
| Is mix 127 full wet? | For `chr`, `fld`, `phs` and `cmb`: yes, measured: dry 0.000, wet 1.000 at 127. For the phaser, "wet" was the allpass chain, which is why 127 sounded like nothing. **`oct` is the exception: its third row was `lvl`, with the dry stuck at 100 %.** |
| Do all three rows behave alike across types? | **No.** `oct`'s third row was a level over a fixed dry, not a mix. The fix: every type's third row is `mix`, fully dry at 0 and fully wet at 127 (§3). |
| The rate range | It is the chorus's 0.1–10 Hz log table, with no stop and no audio range. The new law: 0 = stopped at the reset phase, 1 = stopped where it is, then LFO rates, then audio rates tuned to the played note (§2). |
| `oct` steps | Today `int` maps 128 values onto 7 stops and `dtn` maps ±25 cents across 127 values, so many pot steps change nothing you can see or hear. New: `int` one semitone a step, −63 … +64; `dtn` one cent a step, −63 … +64 (§4). |
| Wavefolders | One effect type per Drum fold type (`Tri TrD Sin SnD Asn Chb TrI Fd2`) after `oct`, rows `vol frq mix`. The Alkaline gets all eight. **The Colloid gets the four that fit in stereo: `Tri TrD TrI Chb`** (§6). Today's fold is also nearly inaudible for a reason I missed (§6.3). |
| Clicks | Found per type: most come from per-block steps in gains, bias and feedback, and from the comb's period jumping in one block (§7). |
| Alkaline level | §8. |

---

## 1. The phaser: why it is weak, and how to fix it

### 1.1 What was built

- **The chain:** four first-order allpass stages (4 poles, 2 notches). The coefficient is swept by
  a triangle LFO over 100 Hz … 6.4 kHz (each stage's −90° point). Feedback rises from 0 to 0.7
  over `dpt` 65 … 127; `dpt` 0 … 64 is the sweep depth.
- **The output** (`AdvFx.c adv_phsRender*`): `L = gd·x + gw·ap`, `R = gd·x − gw·ap`, where `ap`
  is the chain's output and gd / gw are the chorus's equal-power mix gains.

### 1.2 Why it sounds weak (most to least)

1. **The ± stereo.** A phaser's notches come from the dry and the allpass output cancelling.
   With + on one side and − on the other, every notch on the left is a peak on the right. Your
   ears hear the two summed, and in any mono path (a mono speaker, or the Alkaline panned
   centre into a mono bus) the wet cancels exactly. This came from the draft's "form C" and was
   my choice. It is the wrong one for a phaser you want to hear.
2. **Mix 127 = allpass only.** A pure allpass has a flat magnitude: no notches. The notches are
   deepest where dry and wet are equal (mix 64 here), and they vanish as mix goes to 127.
3. **Feedback is capped at 0.7.** The resonant peaks between the notches are what make a phaser
   "speak".
4. **4 stages** give 2 notches. 8 stages give 4.

### 1.3 The fixes

- **Same-sign output, with "wet" defined as the phaser's own output** (the dry and the allpass
  summed equally, which is what a phaser pedal outputs). The mix crossfades the clean input with
  that. So at 127 the output is the phaser at full notch depth with no extra dry, and at 0 it is
  dry. Implemented as a gain law on today's arithmetic: `gd = 1 − m/2`, `gw = m/2` (m 0..1),
  both sides `+`. **Cost: measured −3 a sample (mono 36 → 33) and +2 on the stereo form (40 →
  42)**, from removing the second output on mono and from register allocation on stereo.
- **Feedback up to 0.9**, bipolar if you want it (P3-D2; negative feedback moves the emphasis
  between notch and peak). It is control-rate only, with no per-sample cost.
- **More stages, at half rate.** The chain runs once per output pair (the chorus's half-rate
  trade): the wet band is 11 kHz, and the sweep's top, 6.4 kHz, stays below it. Measured loops,
  instructions per pair (÷ 2 for a sample). Each includes the audio-rate coefficient of §2:

  | Form | Loop | A sample | Fits? |
  |---|---|---|---|
  | Alkaline, 8 stages, half rate | 71 a pair | 35.5 | **yes**: ≈ 40.3 with today's per-block figures, under 47.59 |
  | Colloid, 4 stages, half rate | 75 a pair | 37.5 | **yes**, ≈ 42.5 |
  | Colloid, 6 stages, half rate | 83 a pair | 41.5 | ≈ 46.5 against 46.75: **0.25 of margin**, too thin to promise before the control is built |
  | Colloid, 8 stages, half rate | 91 a pair | 45.5 | **no**, ≈ 50.5 |

  At full rate, measured for comparison (same-sign, no audio rate): Alkaline 4 / 6 / 8 stages
  loop 33 / 41 / 49 (8 does not fit). Colloid 42 / 50 / 58, of which **not even 4 stages fits**
  (≈ 47.0). So the Colloid's phaser must go to half rate anyway for the audio-rate sweep.

Recommendation (P3-D1): **Alkaline 8 stages, Colloid 6 stages if the built control leaves ≥ 0.25,
else 4**, both at half rate. The engines then differ in notch count; the alternative is 4 on both.

---

## 2. The phaser's rate (`rte`)

### 2.1 Today

`bbdRateHz[rte]`, the chorus's table: 0.1 Hz at 0 to 10 Hz at 127, log. It has no stop, no
reset and no audio range. The coefficient is computed once a block and ramped, so the sweep
cannot follow anything faster than the 1.4 kHz block rate.

### 2.2 Proposed law (P3-D3)

| `rte` | Meaning |
|---|---|
| 0 | stopped, phase held at the reset point (the sweep's start), so `dpt` then places the notches by hand at a repeatable spot |
| 1 | stopped, phase frozen wherever it was |
| 2 … 63 | free LFO, 0.05 … 20 Hz, log |
| 64 … 127 | audio rate, **tuned**: the played note's frequency × 2^((rte − 96) / 12): 96 = the note, one semitone a step, −32 … +31 semitones |

"Tuned" here means the rate follows the note being played (the Alkaline's `osc.freq`, the
Colloid's root note, the same pitch source as the comb), so the sidebands an audio-rate sweep
makes are harmonic, in semitone steps. If you meant absolute note frequencies instead (C0, C#0
… regardless of the played note), it is the same table with a fixed base.

### 2.3 Cost

An audio-rate sweep needs the coefficient every pass, not once a block: a triangle per pass and
a linear map to the coefficient. That is included in the half-rate loops of §1.3. At full rate it
costs +6 a sample (measured 33 → 39 mono). The sweep at audio rate is then linear in the
coefficient, not exactly the table's log-frequency spacing; a second-order map to bring it
closer costs about 2 more per pass (**not measured**).

The chorus uses the same rate table. Its Juno modes need their fixed rates, so this plan leaves
it alone unless you say otherwise (P3-D4).

---

## 3. One `mix` row for every type

### 3.1 The rule

Every type's third row is `mix`: **fully dry at 0, fully wet at 127**, with the same law. "Wet" is
the effect's own output:
- the chorus's wet;
- the phaser's output (§1.3);
- the comb's output;
- the folded signal;
- the shifted voice.

### 3.2 The law (P3-D5)

The mix is one table (`bbdMixGain`), today equal-power (−3 dB each at 64).

- **`oct` with a true mix:** in equal-power form its Colloid loop is 87 a pair, measured: ≈ 48.0
  in total, **over** 46.75. A linear crossfade (`x + (wet − x)·m`, three instructions an output
  instead of four) measures 82 a pair: ≈ 45.5, fits. Mono: 68 a pair, ≈ 38.3.
- **Everyone else:** a linear law is only a different table for the other types, with no extra
  cost.

Recommendation: **linear for all six types, the chorus included**, so the row means exactly the
same thing everywhere. The audible difference is only at the middle of the knob: −6 dB each at 64
instead of −3 dB, so the chorus's middle settings get about 3 dB quieter.

---

## 4. `oct`

| Row | Today | New |
|---|---|---|
| `dpt` → `int` | 7 stops (−24 −12 −5 +7 +12 +19 +24), 18 pot steps each | **one semitone a step, −63 … +64** (63 = 0, the project's bipolar convention). The ratio reaches 2^(64/12) ≈ 40; the head's step still fits its 32-bit phase word. At the extremes the shifter is very grainy: that is the method. |
| `rte` → `dtn` | ±25 cents over 127 steps (about 0.4 cent a step; the display repeats) | **one cent a step, −63 … +64.** Bipolar is right for a doubler: a copy a few cents flat and one a few cents sharp sound different against the dry, and stacking `int` and `dtn` lets you land anywhere. |
| `mix` (was `lvl`) | the shifted voice over a dry fixed at 100 % | **dry 0 → wet 127** (§3) |

Costs: the two rows are control only (a stop table in place of a law). The mix is §3.2.

---

## 5. `cmb`

| Row | Today | New |
|---|---|---|
| `fbk` | −63 … +64, one step each | unchanged |
| `tun` | −24 … +24 semitones over 127 steps: fractional semitones, and the display repeats | **one semitone a step, −63 … +64**; the comb's lowest pitch (21.6 Hz Alkaline, 10.8 Hz Colloid) clamps the bottom |
| `mix` | dry → wet | unchanged (linear if P3-D5) |

The clicks on tuning are §7.

---

## 6. Wavefolders: the Drum's eight types

### 6.1 The list

After `oct`, one type per Drum fold type, in the Drum's order and with its names: **`Tri TrD Sin
SnD Asn Chb TrI Fd2`**. The rows are the Drum's:
- `vol`: the depth / drive, the Drum's law;
- `frq`: each type's second control (bias, decay time, accent, blend or ratio, as on the Drum);
- `mix`: dry 0 → wet 127.

The decay types (`TrD`, `SnD`) need a note trigger to restart their decay, so the control record
gains a "note started" flag. Today's `fld` is the Drum's `Tri` with different row names.
Recommendation (P3-D6): **remove `fld`**. The new `Tri` replaces it, and under the no-migration
rule the ids are simply renumbered: `off chr phs cmb oct Tri TrD Sin SnD Asn Chb TrI Fd2`.

### 6.2 What fits

Measured loops with the mix fused in, depth ramped per sample. Totals use the Drum's own
per-block entry (`voiceFold_process()`, 124 a block, up to 4 divides) as the stand-in for the new
control (**not built**).

| Type | Kernel | Alkaline loop | Alkaline total | Colloid loop (stereo) | Colloid total |
|---|---|---|---|---|---|
| `Tri`, `TrD`, `TrI` | triangle | 19 | ≈ 26.3 | 31 | ≈ 38.5 ✓ |
| `Sin`, `SnD` | sine poly | 29 | ≈ 36.3 | 51 | ✗ (the loop alone is over 46.75) |
| `Asn` | sine + accent | 29 | ≈ 36.3 | 51 | ✗ (loop alone over) |
| `Chb` | Chebyshev T3 | 21 | ≈ 28.3 | 35 | ≈ 42.5 ✓ |
| `Fd2` | double fold | 27 | ≈ 34.3 | 47 | ✗ (loop alone over) |

- **Alkaline:** all eight fit.
- **Colloid:** `Tri TrD TrI Chb` fit in stereo, in the same row format. `Sin SnD Asn Fd2` cannot,
  whatever the control costs, because their stereo loops alone exceed the budget. As you
  preferred, there is no mid-only variant.
- **Colloid's list:** the four that do not fit are left out of its type list (not shown, not
  selectable). The table gains a per-engine "available" flag that the writer and the menu
  follow.

### 6.3 Why today's fold sounds bad (and why the Drum types would too, unfixed)

Two reasons, both mine:

1. **Level.** A triangle fold only folds where the drive takes the input past full scale. The
   Alkaline peaks around −17 dBFS at its init settings (§8), 4,700 of 32,767, so with drive ×1 …
   ×8 it does not fold at all until about ×7. Most of the knob is just gain. The Drum avoids this
   with a per-engine input gain (`VOICE_FOLD_IN_GAIN_MAX`, up to ×16) that brings its signal up
   to full scale first.
   - **Fix:** a fixed input gain per engine, set from that engine's measured nominal peak, so
     folding starts in the first quarter of `vol`.
   - Fixing the Alkaline's own level (§8) changes what that gain must be, so §8 goes first.
2. **Position.** On the Drum, the fold sits **before the filter** (on the tone oscillator for the
   Snare), so the filter smooths what the fold adds. On the Advanced types the effect slot is
   **after the whole voice**, so every fold harmonic and its aliasing goes straight out.
   - The same type will sound harsher here than on a Drum.
   - Putting a fold before the Alkaline's ladder is a different, much bigger job: its oscillator
     read is fused into the ladder loop, so it needs a new fused ladder mode per wave. It is not
     part of this plan (P3-D7: say if you want it investigated).

---

## 7. Clicks

The cause of each, found by reading the landed code; the fixes are built and listened to in the
schedule.

| Type | Parameter | Cause | Fix | Cost |
|---|---|---|---|---|
| `cmb` | `tun`, and a new note | the read position glides to the new period within **one block** (0.7 ms): the ringing content is resampled abruptly | slew the period in the log domain over about 20 ms (per block; the per-sample ramp already exists) | per-block only |
| `cmb` | `fbk` | the feedback steps once a block | ramp it per sample | ≈ +1 a sample (not measured) |
| all | `mix` | the gains step once a block (1.4 kHz zipper) | ramp the packed gain pair per sample (one `SADD16`) | **+2 a sample, measured** on `cmb` mono (33 → 35); the stereo forms are not measured |
| `fld` / the fold types | `frq` (bias) | the bias and its DC term step once a block: a DC step | ramp the bias per sample, as the depth already is | ≈ +1 (not measured) |
| `phs` | `dpt` (feedback), `mix` | feedback and gains step once a block | ramp per pass (the half-rate forms halve the cost) | not measured |
| `oct` | `int`, `dtn` | the head rate jumps: inherent, a pitch change | no fix needed beyond the mix ramp | — |
| any | `fx` (type change) | the unit is re-seeded | inherent to a type change | — |

**Budget watch:** the Colloid's `oct` (≈ 45.5 with the true mix) has about 1.2 left. A mix ramp
there may not fit; if not, its gains are slewed per block (a smaller step every block) instead.

---

## 8. The Alkaline's level

### 8.1 Measured on the host (`alk_level.txt`; the landed Alkaline code)

**Against everything else, it is quiet at any setting.** At velocity 100, 16th notes:

| Patch | Peak | RMS |
|---|---|---|
| Init (all 64, drive 0) | −16.8 dBFS | −34.1 dBFS |
| Your `AlkxTime` patch (cutoff 15, reso 66, env 127, decay 15, accent 66, drive 36) | −12.0 | −29.9 |
| Init with drive 127 | −10.3 | −21.7 |
| Cutoff 127, reso 0, env 0, drive 127 | −10.7 | −19.1 |

No setting comes within 10 dB of full scale. At max volume it will sit well under instruments
that are normalised near full scale.

**Its level depends on drive, a lot.** RMS relative to `alk_drive` 64:

| Knob | Saw | Square |
|---|---|---|
| `alk_drive` 0 → 127 | −7.6 → +4.5 dB | −3.1 → +8.0 dB |
| `instrument_drive` (Overdrive) 0 → 127 | −7.6 → −0.1 dB | −3.1 → +3.3 dB (peaks near 96) |

The make-up gains (`alkDriveMakeup[]`, `alkOvdMakeup[]`) were meant to hold the level, and they
don't.

**Over time it does not drift.** 32 identical notes from a fresh voice sit within 0.86 dB of each
other at drive 0 (and at drive 0.5, and Overdrive 64). The only slow-acting state is the 303
accent sweep (`accNet`): successive accented notes rise about +1.3 dB RMS over the first five,
as on the original. That is too small to be what you hear.

### 8.2 What the files show (`SD_CARD_S109`)

- `Scene/002 AlkxTime/sceneset.scg` has **`bus_comp_mode=1` (ST1: on), `bus_comp_amount=62`,
  `bus_comp_sidechain=3`**. Loading that Scene, which includes booting into it, turns the bus
  compressor on, keyed from source 3. If you switched it off by hand and did not save, a reboot
  brings it back. A compressor keyed from a drum makes the whole mix, the Alkaline included,
  pump with that drum.
- The Alkaline's file in that kit has `[params]` and `[morph]` sets that differ (the morph set is
  init: cutoff 64, drive 0). Measured, the two differ by 4.2 dB RMS (4.9 dB peak). The Scene
  stores `morph_amount=0`, so after a load the patch plays its `[params]` set. Any Morph move
  changes the level.
- `Instrument/Alkaline/init.alk` has `alk_drive=0` (the quietest end of the drive curve) and no
  `instrument_drive` key, so that row loads its reset value.

### 8.3 The fixes (P3-D8)

1. **Normalise the Alkaline's output level:** a fixed output gain so a typical patch peaks near
   the other instruments' level (the target to be measured against the Drum and the Colloid on
   the host, then confirmed on the device).
2. **Flatten the drive knobs:** regenerate the two make-up tables by RMS-matching on the host,
   with a law that checks the level stays within ±1 dB across both knobs and both waves. They
   are already looked up per block, so there is no CPU change. If the two knobs do not combine
   as a product (the current form assumes they do), a small 2-D table, to be decided when
   measured.

   This changes every saved Alkaline's loudness, and both the Basic and the Advanced Alkaline
   (one engine). Under the no-migration rule nothing is converted; the sound simply gets
   louder and evener.

### 8.4 What I need from you to find the "changes over time" part

The host voice does not do it, so it is outside the voice: the compressor, Morph, the bus
Effect send (`fx_send_amount` is 127 for the Alkaline in this Scene), or something on the device
only. Three answers would narrow it:

1. When it changes: over one held note, over the first bars after Play, or only after a load or
   reboot?
2. Does it still happen with the bus compressor confirmed **off on the screen** after the reboot?
3. Does it happen with the Effect send at 0?

---

## 9. Cost summary (instructions a sample; budget Alkaline 47.59, Colloid 46.75)

"Loop" is measured. The total adds today's per-block figures, so a total is marked (est.) where
the new per-block control is not built.

| Type, form | Alkaline | Colloid |
|---|---|---|
| `phs` 8 stages, half rate, audio-rate sweep | 35.5 loop, ≈ 40.3 (est.) | — |
| `phs` 6 stages, half rate, audio-rate | — | 41.5 loop, ≈ 46.5 (est.), thin |
| `phs` 4 stages, half rate, audio-rate | — | 37.5 loop, ≈ 42.5 (est.) |
| `oct` true mix (linear) | 34 loop, ≈ 38.3 | 41 loop, ≈ 45.5 |
| `cmb` + mix ramp | 35 loop, ≈ 43.9 | not measured |
| `Tri` `TrD` `TrI` | 19 loop, ≈ 26.3 (est.) | 31 loop, ≈ 38.5 (est.) |
| `Chb` | 21, ≈ 28.3 (est.) | 35, ≈ 42.5 (est.) |
| `Sin` `SnD` `Asn` | 29, ≈ 36.3 (est.) | 51: does not fit |
| `Fd2` | 27, ≈ 34.3 (est.) | 47: does not fit |

---

## 10. Memory

- **RAM:** no change. The new state lives in the voice unit, which already holds every type's
  state, and every proposed state fits its 288 B tail.
- **Flash:** the eight fold types and the phaser's new loops add code. This is not measured yet;
  headroom today is 52,564 B.

---

## 11. Decisions

| # | Decision | Recommendation |
|---|---|---|
| P3-D1 | Phaser stages | Alkaline 8, Colloid 6 if it fits after the control is built, else 4; half rate on both |
| P3-D2 | Phaser feedback: up to 0.9, positive only, or bipolar (the low half of `dpt` negative) | positive only, to 0.9, unless you want both |
| P3-D3 | Phaser rate law (§2.2), and "tuned" = relative to the played note | as §2.2 |
| P3-D4 | The chorus's rate | unchanged (its Juno modes need theirs) |
| P3-D5 | The mix law for all six types | linear |
| P3-D6 | Remove `fld`, renumber | yes |
| P3-D7 | A fold before the Alkaline's ladder | not now |
| P3-D8 | Normalise the Alkaline's output and flatten its drive knobs | yes |

The row changes of §4 and §5 follow what you asked and need no decision.

---

## 12. Order of work

0. Baselines on the landed image.
1. The Alkaline level (§8.3): host-measured tables and output gain, a level law, then by ear.
2. The mix law and `oct` / `cmb` rows (§3–§5).
3. The phaser: topology, feedback, half-rate stages, the rate law.
4. The fold types: the table's per-engine availability, the per-engine input gain, the trigger
   flag.
5. The anti-click ramps (§7).
6. The menu (labels, value texts, the per-engine type list).
7. Release build, then the device run, which also covers P2's open device items.

Each step is gated by `advfx_cpu.py` (every type ≤ the chorus on its engine), the host laws
(extended for the new rows), `ui_os_check` and the usual engine gates. Before the schedule is
written, every (est.) above is replaced by a measured figure from a built prototype.

---

## 13. Statements this makes out of date

- `S109_P2_EXPANDED_ADV_FX.md` §3 (the four types' rows and forms) and §11's list.
- `MEMORY.md` (root):
  - the Advanced effect page;
  - the chorus's mix law, if P3-D5;
  - the Alkaline's level and drive make-up.
- `ALKALINE_MODULE_REFERENCE.md`: the make-up tables and the drive laws.
