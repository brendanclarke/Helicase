# S109 P3 — Advanced FX fixes and the `pre` fader: plan

Your review of the landed S109 P2 effects, item by item: what is wrong, why, what to do about it,
and what each fix costs. Revision 2 (2026-12-09) folds in your notes on it:
- the phaser's depth becomes bipolar, selecting the stage count;
- the octave doubler slews;
- the Colloid gets every fold type in its mono routes;
- volume under the `pre` fader: it now also sets the FX send (revision 3);
- the Alkaline level is deferred.

There are no code changes this turn.

**What the figures rest on:**
- **Loop costs:** measured on compiled candidate loops. A scratch file, built with the firmware's
  own DSP flags around the landed `AdvFx.c`, was measured with `elf_looppath.py`. The same
  method reproduces the landed loops exactly, which checks it.
- **The Alkaline figures:** measured by rendering the landed Alkaline code on the host.
- **Records:** `tools/dsp_test/baselines/s109/p3/` holds `loops.txt` and `alk_level.txt`, and the
  probe sources (`probe.c`, `alk_level.c`, `alk_sweep.c`).
- **Marked (est.):** where a total includes a per-block control part that does not exist yet. Every
  (est.) is replaced by a measured figure from a built prototype before the schedule is written.

Budgets (instructions a sample, from `advfx_cpu.py` on the landed image): every Advanced effect
type must cost no more than the chorus on its engine, **Alkaline 47.59, Colloid 46.75**.

---

## 0. Summary

### 0.1 Open items, first

| # | Item | Needs |
|---|---|---|
| O1 | **The `pre` fader change (§8) is expected to cost nothing,** but that rests on reading the code, not on a measurement. It is inlined into the mixer's LTO function, so the schedule's first step confirms it on the disassembly and the mixer's gates. | measurement |
| O2 | Decisions P3-D1 to P3-D10 (§12). Each has a recommendation. | you |
| O3 | **Several totals are (est.):** the per-block parts of the new phaser control, the fold types' control and the stereo anti-click ramps are not built. Their loops are measured. | the prototype |
| O4 | The P2 device items (the two-Advanced Scenes, by ear) and S109 P1's steps 9–10 and K5c are still open. P3 changes what P2's device run would test, so P2's run should be done on P3's code. | — |
| O5 | The Alkaline level is **deferred** at your request (§9 keeps what was measured). | — |

### 0.2 Your points, short answers

| You asked | Answer |
|---|---|
| How many poles is the phaser, why so weak? | **4 poles** (4 first-order allpass stages, 2 notches). It is weak for three reasons I caused (§1), worst first: (1) its output is **dry + wet on the left and dry − wet on the right**, so the notches on each side are the other side's peaks, and in mono they cancel completely; (2) at mix 127 you hear the allpass chain alone, **which has no notches at all**; (3) feedback stops at 0.7. Then 4 stages is a mild phaser even when wired right. |
| Bipolar phaser depth | `dpt` 63 = no sweep. Below 63: the smaller chain. Above 63: the larger chain. Alkaline 4 / 8 stages. Colloid in stereo 4 / 6 if 6 fits, else 2 / 4; in its mono routes, the Alkaline's 4 / 8 (§1.4). |
| Is mix 127 full wet? | For `chr`, `fld`, `phs` and `cmb`: yes, measured (dry 0.000, wet 1.000 at 127). For the phaser, "wet" was the allpass chain, which is why 127 sounded like nothing. **`oct` was the exception: its third row was `lvl`, with the dry stuck at 100 %.** |
| Do all three rows behave alike across types? | **No.** The fix: every type's third row is `mix`, fully dry at 0 and fully wet at 127 (§3). |
| The rate range | It is the chorus's 0.1–10 Hz log table, with no stop and no audio range. New law: 0 = stopped at the reset phase, 1 = stopped where it is, then LFO rates, then audio rates tuned to the played note (§2). |
| `oct` steps and slew | `int` one semitone a step, −63 … +64; `dtn` one cent a step, −63 … +64. The interval slews when changed: the Colloid at its own `slw` rate, the Alkaline at its slide's rate (§4). |
| Wavefolders | One effect type per Drum fold type after `oct`, with rows `vol frq mix`. **The Alkaline gets all eight; so does the Colloid in its mono routes** (its outputs are identical there, and the voice itself costs 26.8 less). In the stereo route the four dear types fall back to the matching triangle type (§6). Today's fold is nearly inaudible for a reason I missed (§6.4). |
| Clicks | Most come from gains, bias and feedback stepping once a block, and from the comb's period jumping within one block (§7). |
| Volume and the send under `pre` | Confirmed: today the volume (and so its modulation) moves only the dry; it is not fixed in any session log. Your choice (revision 3): under `pre`, the volume sits ahead of the split with the fader, so the volume, its modulation and the fader set the dry and the send alike. The other modes are unchanged (§8). |

---

## 1. The phaser

### 1.1 What was built

- **The chain:** four first-order allpass stages (4 poles, 2 notches), swept by a triangle LFO over
  100 Hz … 6.4 kHz (each stage's −90° point). Feedback rises from 0 to 0.7 over `dpt` 65 … 127;
  `dpt` 0 … 64 is the sweep depth.
- **The output** (`AdvFx.c adv_phsRender*`): `L = gd·x + gw·ap`, `R = gd·x − gw·ap`, where `ap`
  is the chain's output and gd / gw are the chorus's equal-power mix gains.

### 1.2 Why it sounds weak (most to least)

1. **The ± stereo.** A phaser's notches come from the dry and the allpass output cancelling. With
   + on one side and − on the other, every notch on the left is a peak on the right. Your ears
   hear the two summed, and in any mono path the wet cancels exactly. This came from the
   draft's "form C" and was my choice. It is the wrong one for a phaser you want to hear.
2. **Mix 127 = allpass only:** a flat magnitude, no notches.
3. **Feedback capped at 0.7.**
4. **4 stages**, 2 notches.

### 1.3 The output and feedback fixes

- **Same-sign output, with "wet" defined as the phaser's own output** (the dry and the allpass
  summed equally, which is what a phaser pedal outputs). The mix crossfades the clean input with
  that, so 127 is the phaser at full notch depth with no extra dry. It is only a gain law on
  today's arithmetic: `gd = 1 − m/2`, `gw = m/2`, both sides `+`. **Measured: −3 a sample on the
  mono form (36 → 33), +2 on the stereo form (40 → 42).**
- **Feedback:** with `dpt` now the bipolar depth (§1.4), feedback has no row of its own. It
  becomes one fixed amount, set by ear on the device, with 0.7 as the starting value (P3-D2). It
  is control-rate only.

### 1.4 Bipolar depth: the stage count follows the sign

| `dpt` | Meaning |
|---|---|
| 63 | depth 0 (no sweep; the notches sit where the LFO's phase puts them) |
| 62 … 0 | depth rising to full, the **smaller** chain |
| 64 … 127 | depth rising to full, the **larger** chain |

- **How:** one chain of the larger count, with the output (and the feedback) taken after the
  smaller count on the negative side. The loop costs the larger chain whichever side is chosen
  (constant CPU), plus a tap select, about 1 an output (**not measured**).
- **Crossing 63:** the two taps differ even at zero depth (the static notches move), so the
  switch crossfades the two taps over one block instead of jumping.

The chain runs at half rate (once per output pair, the chorus's trade), which makes room for
more stages and for the audio-rate sweep of §2. The wet band is 11 kHz; the sweep's top, 6.4 kHz,
stays below it.

Measured loops, including the audio-rate coefficient (instructions per output pair; ÷ 2 for a
sample):

| Engine, form | Pair (stages) | Loop of the larger chain | Total, a sample | Fits? |
|---|---|---|---|---|
| Alkaline | 4 / 8 | 71 a pair (8) | ≈ 40.3 (est.) | yes (47.59) |
| Colloid stereo | 4 / 6 | 83 a pair (6) | ≈ 46.5 (est.) | **0.25 of margin**: only if the built control allows |
| Colloid stereo | 2 / 4 | 75 a pair (4) | ≈ 42.5 (est.) | yes (46.75) |
| Colloid stereo | 4 / 8 | 91 a pair (8) | ≈ 50.5 | no |
| Colloid mono route | 4 / 8, the Alkaline's form | 71 a pair (8) | ≈ 40.5 (est.) | yes, with room: the voice itself costs 26.8 less in its mono routes (§6.2) |

For comparison, at full rate (same-sign, no audio rate), the measured loops are:
- Alkaline 4 / 6 / 8 stages: 33 / 41 / 49 (8 does not fit).
- Colloid stereo 4 / 6 / 8 stages: 42 / 50 / 58. **Not even 4 fits** (≈ 47.0).

So the Colloid's stereo phaser must go to half rate whatever else is decided.

Recommendation (P3-D1):
- **Alkaline 4 / 8.**
- **Colloid stereo 4 / 6 if the built prototype fits under 46.75, else 2 / 4.**
- **Colloid mono routes 4 / 8.** The type's stage counts then follow the Colloid's route, as the
  chorus's source does today.

---

## 2. The phaser's rate (`rte`)

### 2.1 Today

`bbdRateHz[rte]`, the chorus's table: 0.1 Hz at 0 to 10 Hz at 127, log. It has no stop, no
reset and no audio range. The coefficient is set once a block, so nothing faster than the
1.4 kHz block rate is possible.

### 2.2 Proposed law (P3-D3)

| `rte` | Meaning |
|---|---|
| 0 | stopped, phase held at the reset point (the sweep's start), so the notches sit at a repeatable spot set by `dpt` |
| 1 | stopped, phase frozen wherever it was |
| 2 … 63 | free LFO, 0.05 … 20 Hz, log |
| 64 … 127 | audio rate, **tuned**: the played note's frequency × 2^((rte − 96) / 12): 96 = the note, one semitone a step, −32 … +31 semitones |

"Tuned" follows the played note (the Alkaline's `osc.freq`, the Colloid's root, the same pitch
source as the comb), so the sidebands an audio-rate sweep makes are harmonic, in semitone steps.
If you meant absolute note frequencies instead, it is the same table with a fixed base.

### 2.3 Cost

An audio-rate sweep needs the coefficient every pass: a triangle and a linear map to the
coefficient. That is included in the half-rate loops of §1.4. The sweep at audio rate is linear in
the coefficient, not exactly the table's log spacing; a second-order map that comes closer costs
about 2 more a pass (**not measured**).

The chorus shares the rate table. Its Juno modes need their fixed rates, so this plan leaves it
alone (P3-D4).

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

- **`oct` with a true mix:** in equal-power form its Colloid stereo loop is 87 a pair, measured: ≈
  48.0 in total, **over** 46.75. A linear crossfade (`x + (wet − x)·m`, three instructions an output
  instead of four) measures 82 a pair: ≈ 45.5, fits. Mono: 68 a pair, ≈ 38.3.
- **Everyone else:** a linear law is only a different table for the other types, with no extra
  cost.

Recommendation: **linear for all six types, the chorus included**, so the row means exactly the
same thing everywhere. The audible difference is only at the middle of the knob: −6 dB each at 64
instead of −3 dB.

---

## 4. `oct`

| Row | Today | New |
|---|---|---|
| `dpt` → `int` | 7 stops (−24 −12 −5 +7 +12 +19 +24), 18 pot steps each | **one semitone a step, −63 … +64** (63 = 0, the project's bipolar convention). The ratio reaches 2^(64/12) ≈ 40; the head's step still fits its 32-bit phase word. At the extremes the shifter is very grainy: that is the method. |
| `rte` → `dtn` | ±25 cents over 127 steps (about 0.4 cent a step; the display repeats) | **one cent a step, −63 … +64.** Bipolar is right for a doubler: a copy slightly flat and one slightly sharp sound different against the dry, and with `int` it lands anywhere. |
| `mix` (was `lvl`) | the shifted voice over a dry fixed at 100 % | **dry 0 → wet 127** (§3) |

### 4.1 Slew

When `int` or `dtn` changes (automation, a knob, Morph, an LFO), the shifted pitch glides to
the new interval instead of jumping. There is no new control: the glide follows the host
instrument's own setting.

| Host | Glide | Source |
|---|---|---|
| Colloid | its `slw` row's law: a constant rate in log pitch; 0 = instant, 1 = 1 octave per ms … 127 = 1 octave per 10 s | `ColloidVoice.c` (`COL_SLEW_STEP_MAX`, `COL_SLEW_OCT`) |
| Alkaline | always at its slide's rate: exponential, a 22 ms time constant, as when `slide` is on | `AlkalineVoice.c` `ALK_SLIDE_KEEP` (0.967561 a block) |

- **How:** the shifter keeps its interval in octaves and moves it toward the target once a block
  by the host's law. The head's rate is then computed from the glided interval, so the pitch
  moves in 1.4 kHz steps, below audibility.
- **The control record** gains the Colloid's `slw` byte (the record grows from 12 to 16 bytes, on
  the stack).
- **Cost:** control only. The Colloid's rate law needs one `alk_exp2f()` a block (about 0.5 a
  sample, **not measured**), or a 128-entry table (512 B of flash, the precedent being the
  Katran's slew table).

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

The decay types (`TrD`, `SnD`) restart their decay on each note, so the control record gains a
"note started" flag. Today's `fld` is the Drum's `Tri` with other row names; recommendation
(P3-D6): **remove `fld`**. Under the no-migration rule the ids are simply renumbered: `off chr
phs cmb oct Tri TrD Sin SnD Asn Chb TrI Fd2`.

### 6.2 The Colloid: every type in its mono routes

- **Checked in the source:** in the Colloid's mono routes (`rte` = a filter type, not `str`) the
  output loop writes the same value to both sides (`ColloidVoice.c:1906`: `outL[n] = right[n]`).
  The effect can therefore run the one-channel form the Alkaline runs, on the left, and write
  both.
- **Fits with room:** the same comment records that the mono routes cost **26.8 instructions a
  sample less** than the stereo routes. The stereo routes set the Colloid's charge, so a mono-form
  effect in a mono route has that 26.8 on top of the 46.75.
- **Stereo route (`str`):** the four dear types play the matching triangle type, using the same
  rows:

  | Chosen | Plays in `str` | Why that one |
  |---|---|---|
  | `Sin` | `Tri` | the same fold without the sine rounding; `frq` is the bias in both |
  | `SnD` | `TrD` | the same decaying fold; `frq` is the decay time in both |
  | `Asn` | `Tri` | the nearest plain fold; `frq` becomes the bias (it was the accent) |
  | `Fd2` | `TrI` | the dense multi-fold; `frq` becomes the bias (it was the stage-2 ratio) |

  The cell keeps showing the chosen type, so switching the route back gives the dear type again.
  P3-D7 decides whether the cell should also mark that it is playing a fallback.
- **Switching routes live:** the form changes at the next block. The folds keep no ring, only the
  depth ramp, which carries over, so there is no state to rebuild.

The same route rule applies to every type: in a mono route, the Colloid uses the Alkaline's
mono form. So it also gets the 4 / 8 phaser (§1.4) and the mono `oct` and `cmb`.

### 6.3 What fits (measured loops, mix fused in, depth ramped per sample)

Totals use the Drum's own per-block entry (`voiceFold_process()`, 124 a block, up to 4 divides)
as the stand-in for the new control (**not built**: est.).

| Type | Kernel | Mono loop (Alkaline; Colloid mono routes) | Total | Stereo loop (Colloid `str`) | Total |
|---|---|---|---|---|---|
| `Tri` `TrD` `TrI` | triangle | 19 | ≈ 26.3 (est.) | 31 | ≈ 38.5 (est.) ✓ |
| `Chb` | Chebyshev T3 | 21 | ≈ 28.3 (est.) | 35 | ≈ 42.5 (est.) ✓ |
| `Fd2` | double fold | 27 | ≈ 34.3 (est.) | 47 | ✗ the loop alone is over 46.75 |
| `Sin` `SnD` | sine poly | 29 | ≈ 36.3 (est.) | 51 | ✗ loop alone over |
| `Asn` | sine + accent | 29 | ≈ 36.3 (est.) | 51 | ✗ loop alone over |

### 6.4 Why today's fold sounds bad (and the Drum types would too, unfixed)

1. **Level.** A triangle fold only folds where the drive takes the input past full scale. The
   Alkaline peaks around −17 dBFS at its init settings (§9), 4,700 of 32,767, so with drive ×1 …
   ×8 it does not fold at all until about ×7. Most of the knob is just gain. The Drum avoids this
   with a per-engine input gain (`VOICE_FOLD_IN_GAIN_MAX`, up to ×16) that brings its signal up
   to full scale first. **Fix:** a fixed input gain per engine, set from that engine's measured
   nominal peak, so folding starts in the first quarter of `vol`.
2. **Position.** On the Drum, the fold sits before the filter (on the tone oscillator for the
   Snare), so the filter smooths what the fold adds. Here the effect is after the whole voice,
   so every fold harmonic and its aliasing goes straight out; the same type will sound harsher.
   A fold before the Alkaline's ladder is a much bigger job (its oscillator read is fused into the
   ladder loop) and is not part of this plan (P3-D8).

---

## 7. Clicks

The cause of each, found by reading the landed code; the fixes are built and listened to in the
schedule.

| Type | Parameter | Cause | Fix | Cost |
|---|---|---|---|---|
| `cmb` | `tun`, and a new note | the read position glides to the new period within **one block** (0.7 ms): the ringing content is resampled abruptly | slew the period in the log domain over about 20 ms (per block; the per-sample ramp already exists) | per-block only |
| `cmb` | `fbk` | the feedback steps once a block | ramp it per sample | ≈ +1 a sample (not measured) |
| all | `mix` | the gains step once a block (1.4 kHz zipper) | ramp the packed gain pair per sample (one `SADD16`) | **+2 a sample, measured** on `cmb` mono (33 → 35); the stereo forms are not measured |
| fold types | `frq` (bias) | the bias and its DC term step once a block: a DC step | ramp the bias per sample, as the depth already is | ≈ +1 (not measured) |
| `phs` | `mix`, the depth sign change | gains step once a block; the tap switch at 63 | ramp per pass; crossfade the taps (§1.4) | not measured |
| `oct` | `int`, `dtn` | the head rate jumps | the slew of §4.1 | control only |
| any | `fx` (type change) | the unit is re-seeded | inherent to a type change | — |

**Budget watch:** the Colloid's stereo `oct` (≈ 45.5 with the true mix) has about 1.2 left. If a
per-sample mix ramp does not fit there, its gains are slewed per block (a smaller step every
block) instead.

---

## 8. Volume under the `pre` fader: ahead of the send split

### 8.1 What happens now (checked in the code)

`mixer_faderGains()` (`mixer.c:547`), per slot, per block:

| Mode | Dry gain | Send gain |
|---|---|---|
| `pre` (default) | `volume × fader` | `send × fader` |
| `pst` | `volume × fader` | `send` |
| `fx` | `volume` | `send × fader` |
| `xfd` | `volume × fader` | `send × mirrored fader` |

`volume` is `instrumentManager_runtimeVolume()`: the voice's `vol` field, which the menu, a
load, Morph and every modulation of `instrument_vol` write. In particular, an LFO writes it
through its adapter (`InstrumentManager.c:5380–5398`), and velocity modulation through its
pointer. So in every mode the volume and its modulation reach the dry only; the send was left
pre-volume on purpose ("the voice volume remains on the dry tap for all modes").

The session logs cover the fader modes (S072, S074 `xfd`) and the fader smoothing (S088), but
nothing about volume modulation and the send.

### 8.2 The change (your decision, revision 3)

Under **`pre` only**, the volume joins the fader **ahead of the split**, so one gain feeds both
taps:

```c
const float pre = volume * fader;   /* ahead of the dry / send split */
*mix_gain  = pre;
*send_gain = send * pre;
```

- **In `pre`:** turning `vol` down (menu, Morph, automation) lowers the dry and the FX send
  together. Its modulation (an LFO, velocity) does the same. The fader does as it does now.
- **`pst`, `fx`, `xfd`:** unchanged; their branches set the taps exactly as today. The send stays
  independent of the volume there.
- **The roll gate fade** (`instrumentManager_gateGain()`) still multiplies both taps afterwards,
  unchanged.
- **Pan:** unchanged. The send is panned for bus Effects with a stereo input and enters
  mono-input Effects unpanned, in every mode, as now.
- **Ramps:** both taps keep their per-block gain ramps (the caller interpolates from the last
  block's gains), so a volume move or an LFO stays click-free on the send as on the dry.

**What changes for saved Scenes:** in `pre` mode (the default), an instrument whose volume is
below 127 now sends less to the Effect than before, by its volume (volume 100 sends 100/127 of
what it did). Nothing is converted (the no-migration rule). If a Scene's effect level drops,
raise its send.

### 8.3 Cost

- **Instructions:** two multiplies a slot per block, as now (`volume × fader`, then `send × pre`,
  in place of `volume × fader` and `send × fader`). No load, no divide, no state. **Expected: no
  change.**
- **To be confirmed:** this code is inlined into `mixer_calcNextSampleBlock()` (the LTO unit),
  so the schedule confirms it on the disassembly and runs the mixer's gates: `ui_os_check`, the
  mixer's hot loops, `crumpbit_cpu_check`.
- **RAM:** none.

### 8.4 Laws

A host law on the extracted `mixer_faderGains()`:
- `pre`: dry = volume × fader and send = send × volume × fader, for volume, fader and send each
  at 0, a middle value and 1, with the gate at 1 and at a middle value;
- `pst`, `fx`, `xfd`: their gains exactly as before the change (a reference copy of today's
  function);
- volume 1 in `pre`: the send equals today's exactly.

---

## 9. The Alkaline's level (deferred, findings kept)

Deferred at your request ("possibly related to Morph"). What was measured stays here for when it
comes up again (`alk_level.txt`):

- **Against everything else, it is quiet at any setting.** At velocity 100, 16th notes:

  | Patch | Peak | RMS |
  |---|---|---|
  | Init | −16.8 dBFS | −34.1 dBFS |
  | Your `AlkxTime` patch (cutoff 15, reso 66, env 127, decay 15, accent 66, drive 36) | −12.0 | −29.9 |
  | Init with drive 127 | −10.3 | −21.7 |
  | Cutoff 127, reso 0, env 0, drive 127 | −10.7 | −19.1 |

  No setting comes within 10 dB of full scale.
- **Its level depends on drive, a lot.** RMS relative to `alk_drive` 64:

  | Knob | Saw | Square |
  |---|---|---|
  | `alk_drive` 0 → 127 | −7.6 → +4.5 dB | −3.1 → +8.0 dB |
  | `instrument_drive` (Overdrive) 0 → 127 | −7.6 → −0.1 dB | −3.1 → +3.3 dB (peaks near 96) |

  The make-up tables don't hold the level.
- **Over time the voice does not drift.** 32 identical notes sit within 0.86 dB of each other.
  The 303 accent sweep adds about +1.3 dB over five successive accents.
- **The files:**
  - `Scene/002 AlkxTime/sceneset.scg` loads with the bus compressor **on** (`bus_comp_mode=1`,
    amount 62, sidechain 3).
  - Its Alkaline's `[morph]` set (the init values) plays 4.2 dB quieter in RMS than its `[params]`
    set, so a Morph move changes the level. That fits your Morph suspicion.

Possible fixes when you want them:
- an output gain to bring the Alkaline up to the other instruments' level;
- make-up tables regenerated so drive no longer changes the level.

Neither costs CPU.

---

## 10. Cost summary (instructions a sample; budget Alkaline 47.59, Colloid 46.75)

"Loop" is measured. "(est.)" totals add today's per-block figures for control that is not built.

| Type, form | Alkaline | Colloid stereo (`str`) | Colloid mono routes |
|---|---|---|---|
| `phs` 4 / 8, half rate, audio-rate sweep | 35.5 loop, ≈ 40.3 (est.) | — | 35.5 loop, ≈ 40.5 (est.) |
| `phs` 4 / 6, half rate | — | 41.5 loop, ≈ 46.5 (est.), thin | — |
| `phs` 2 / 4, half rate | — | 37.5 loop, ≈ 42.5 (est.) | — |
| `oct` true mix (linear) | 34 loop, ≈ 38.3 | 41 loop, ≈ 45.5 | as the Alkaline |
| `cmb` + mix ramp | 35 loop, ≈ 43.9 | not measured | as the Alkaline |
| `Tri` `TrD` `TrI` | 19, ≈ 26.3 (est.) | 31, ≈ 38.5 (est.) | 19, ≈ 26.4 (est.) |
| `Chb` | 21, ≈ 28.3 (est.) | 35, ≈ 42.5 (est.) | 21, ≈ 28.4 (est.) |
| `Fd2` | 27, ≈ 34.3 (est.) | falls back to `TrI` | 27, ≈ 34.4 (est.) |
| `Sin` `SnD` `Asn` | 29, ≈ 36.3 (est.) | fall back to `Tri` / `TrD` | 29, ≈ 36.4 (est.) |

The Colloid's mono routes are charged against the same 46.75, though the voice itself is 26.8
cheaper there.

---

## 11. Memory

- **RAM:**
  - The effects: no change. Their state lives in the voice unit, and every proposed state fits its
    288 B tail.
  - The `pre` fader: none (§8.3).
- **Flash:** the eight fold types, the phaser's new loops, and possibly a 512 B slew table. Not
  measured; headroom today is 52,564 B.

---

## 12. Decisions

| # | Decision | Recommendation |
|---|---|---|
| P3-D1 | Phaser stage pairs | Alkaline 4 / 8; Colloid stereo 4 / 6 if it fits once built, else 2 / 4; Colloid mono routes 4 / 8 |
| P3-D2 | Phaser feedback, now without a row | one fixed amount set by ear on the device, starting at 0.7 |
| P3-D3 | Phaser rate law (§2.2); "tuned" relative to the played note | as §2.2 |
| P3-D4 | The chorus's rate | unchanged |
| P3-D5 | The mix law for all six types | linear |
| P3-D6 | Remove `fld`, renumber | yes |
| P3-D7 | In the Colloid's stereo route, should a fallback fold type show it on the cell (e.g. the chosen name with a mark)? | show the chosen name only; the fallback is in the manual |
| P3-D8 | A fold before the Alkaline's ladder | not now |
| P3-D9 | Under `pre`, the volume sits ahead of the send split (§8) | **decided (yours)** |
| P3-D10 | The Colloid's effects follow its route (mono routes use the Alkaline's mono forms) | yes |

The row changes of §4 and §5 and the slew of §4.1 follow what you asked and need no decision.

---

## 13. Order of work

0. Baselines on the landed image.
1. The `pre` fader (§8): the change, its host law, the disassembly and the mixer's gates.
2. The mix law, the `oct` and `cmb` rows, the `oct` slew (§3–§5).
3. The phaser: topology, bipolar depth with the tap select, half rate, the rate law, by route.
4. The fold types: per-route forms and fallbacks, the per-engine input gain, the trigger flag.
5. The anti-click ramps (§7).
6. The menu (labels, value texts, the type list).
7. Release build, then the device run, which also covers P2's open device items.

Each step is gated by:
- `advfx_cpu.py`, extended to charge each type per route;
- the host laws, extended for the new rows, the slew and the route forms;
- `ui_os_check` and the usual engine gates;
- the mixer's hot loops for step 1.

Every (est.) above is replaced by a measured figure from a built prototype before the schedule
is written.

---

## 14. Statements this makes out of date

- `S109_P2_EXPANDED_ADV_FX.md` §3 (the four types' rows and forms) and §11's list.
- `MEMORY.md` (root):
  - the Advanced effect page;
  - the chorus's mix law, if P3-D5;
  - the fader modes (under `pre`, the volume also sets the send).
- `EFFECTS_MIXER_DSP_REFERENCE.md`: the fader modes and their gains (`pre`: send = send ×
  volume × fader).
- `COLLOID_MODULE_REFERENCE.md`: the Advanced effects by route.
