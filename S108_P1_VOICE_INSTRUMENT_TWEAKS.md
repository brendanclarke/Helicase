# S108 P1 — Voice and instrument tweaks: plan

**Date:** 2026-12-02. **Branch:** `dev-ph8-generators`. **Base:** HEAD `6c1f6b6e` ("S107 p3
post implement checkin"), clean tree. Line numbers below are for that commit. Every function,
row, label and line cited was read from it. **Status:** plan, **not adopted**. No source is
changed by this document. **Next:** your answers to §10, then the code deep dive and the
implementation schedule (`S108_P1_IMPLEMENTATION.md`).

**Request (user, 2026-12-02):**
> - katran should soft-start on perf switches instead of needing a 'kick', the same way as
>   transport start.
> - katran pitch slew parameter like colloid
> - katran clear out ANY 'torcido' reference or name in the code or any parameters or
>   anywhere not in the 'drafts' folder, should just be 'Distortn' anywhere it needs an
>   in-device label.
> - srr in katran added alongside ringmod/fm
> - bipolar tone control for spatialize in drum instead of unipolar low pass
> - wavefold (may be simpler for Colloid to accomodate stereo if necessary), phaser, nice
>   comb filter, guitar octave/harmonics doubler in alkaline/colloid advanced. see
>   `DRAFT_COLLOID_ALKALINE_ADVANCED_FX.md`
> - drum options: amount for mod env to filter, there should be a separate fm non-envelope
>   level. Add the filter env amount to the second page of "filter", the 'amt' on the 'fm'
>   page should be the constant, non-envelope controlled depth of fm (this is the minimum fm
>   amount, so zero for this maintains the current operation), then the first 'mod' page
>   should read 'dec' 'slp' 'pit' 'fm', the 3rd is just a relabel: 'amt' to 'pit' to
>   distinguish it from 'fm' amount (or whatever the modulator is, just label it 'fm').
>   leave the rows the same so patches don't change. The sound should be the same when the
>   2 new params (the minimum fm depth and mod env -> filter amount) are zero.
> - I think for the arp, better to have interval (1, 1d, 2, 2d, 2t, etc. that one)
>   automatable and velocity pattern non-automatable.
> - I'd like more comb type stuff in katran's delay line feedback and in the drum
>   spatializers if possible. I get it a bit in tetrakt's spatializer, but not as much in
>   the other ones.
>
> be mindful of cpu and flash limits. Nothing may run over its CPU budget.

**Binding rules that apply** (`MEMORY.md`, `CPU_USE_DSP_AUDIT.md` §Binding Mandates):
- **constant CPU:** no work is skipped because a feature is off or at zero; a selector's
  slot is charged for its dearest value;
- **no per-sample cost may increase** without an equal or larger measured saving
  (S089 P2, item 64). Per-block work counts as (control + entry/exit) / 32 (S093);
- every engine stays inside its own budget (§1);
- new rows are appended, and a file without the new key loads 0, so every new row's 0 must
  be today's sound;
- no backward compatibility (no migration or converters);
- any new or enlarged RAM needs your sign-off (byte count, region, owner);
- ITCM growth counts as RAM; new ITCM code goes in a new `.itcm.s108…` subsection;
- `link_budget.py` warns below 16 KiB of flash headroom;
- every code change carries an adjacent comment block; comments never cite schedule IDs.

No step here edits `MEMORY.md` or `knowledge_files/`. §11 lists what goes out of date.

---

## 0. Summary

| # | Item | Engine | CPU (est., per sample) | Flash (est.) | RAM | Needs from you |
|---|---|---|---|---|---|---|
| K1 | Soft start after a Scene / per-track / Kit / Instrument apply while the transport runs | Katran | 0 | ~0 | 0 | D1 |
| K2 | Pitch slew row `slw` (Colloid's law) | Katran | +0.3 (per block) | ~0.6 KB | +5 B in the voice | D2 |
| K3 | "Torcido" → "Distortn" (label, identifiers, comments, tools) | Katran | 0 | ~0 | 0 | — |
| K4 | SRR as Ring/FM modes: Osc 2's wrap clocks a hold on the loop's delay read | Katran | ≈0 core A, +0.5 core B, +0.1 control | ~0.5 KB | +8 B in the voice | D3 |
| K5 | Comb: the fixed one-block dry tap leaves the loop (pure comb at `tim`); a feedback polarity row | Katran | **−4 to −6** (saving) | ~−0.05 KB | +1 B | D4 |
| D1 | Drum mod page `dec slp pit fm`; fm page `amt` = new constant depth; filter page screen 2 `env` | Drum | 0 | ~0.1 KB | — | D5 |
| D2 | Constant (non-envelope) FM depth | Drum | +0.15 (per block) | ~0.1 KB | +4 B | D5, D6 |
| D3 | Mod envelope → filter cutoff amount | Drum | +0.2 (per block) | ~0.1 KB | +8 B | D5, D6 |
| S1 | Bipolar tone in the Spc spatializer's feedback | Drum, Snare, Cymbal, HiHat | +1 | ~0.1 KB | 0 | D7 |
| S2 | Comb: the feedback takes the time tap only (spread only widens) | same | −1 | 0 | 0 | D7 |
| A1 | Arp: Step Multiple `mul` becomes a lane field (automatable); velocity pattern `vel` becomes the aux field | Generators | 0 | ~0 | 0 | D8 |
| F1 | Advanced FX types `fld` `phs` `cmb` `oct` after `chr` | Colloid / Alkaline Advanced | each type ≤ the chorus (charged as the dearest type) | ~6 KB | 0 (state in the claimed voice unit) | D9–D12 |

Net flash ≈ +7.4 KB (§8): headroom 18,024 → ≈ 10.6 KB, **below the 16 KiB warning** (D13).

---

## 1. Budgets in force (checked)

| Engine / path | Budget | Today | Source |
|---|---|---|---|
| Katran | 380 instructions a sample (gate) | **379.94** (loops 297.0 + 2,654 / 32); margin 0.06 | `KATRAN_MODULE_REFERENCE.md` §11 |
| Drum (all chains) | no increase over today's dearest | ≈ 261 a sample (frozen S093 P3, 3 VDIV) | `MEMORY.md` DSP; S089 P2 item 64 |
| Spc spatializer (Drum family) | the Spc chain's ceiling 18.6k cycles a block (the Tetrakt as built) | loop 48 (one input), 54 (Snare mix) | S101 P3, `101_SESSION_HANDOFF_LOG.md` §7 |
| Advanced FX slot | every FX type ≤ the chorus, so the Advanced worst case does not move | chorus: Colloid 47.0, Alkaline 47.8 a sample | `COLLOID_MODULE_REFERENCE.md` (clx 447.7), `ALKALINE_MODULE_REFERENCE.md` §7 |
| Advanced share | 21,803 cycles a block | — | S094 P2 §21 |
| Flash | 753,664 B | **735,640 B**, headroom **18,024 B** | `S107_P3_IMPLEMENTATION.md` final DEV figure |
| ITCM | 16,384 B | 15,424 B (960 B free) | same |
| Voice structs (slot reserve 1,264 B) | Katran ≤ 1,200 B (`InstrumentManager.c:484`) | Drum 712, Katran 1,116, Colloid 1,248, Alkaline 636 B | `sizeof` from a compile probe of `6c1f6b6e` headers with the firmware flags (2026-12-02) |

The Advanced rule follows `InstrumentManager.h:328–340` ("more effects may follow: each
takes the next value and gives the three rows its own meaning"). The slot is charged for
its dearest FX type (`DRAFT_COLLOID_ALKALINE_ADVANCED_FX.md` §2.3). A new type that costs
no more than `chr` leaves the Advanced worst case where it is. A dearer type would raise it,
and needs a saving first.

---

## 2. Katran

### 2.1 K1 — soft start after an apply while the transport runs

**What the code does today:**
- **Init:** `Katran_initVoice()` sets `wasRunning = seq_isRunning()` and `armed = 0`
  (`KatranVoice.c:1658–1659`).
- **Start edge:** `kat_runControl()` (`:616`) arms only on a transport *start edge*
  (`running && !wasRunning`, `:621`).
- **Result:** a Katran re-initialised while the transport runs sees no edge. It stays
  silent until a kick.
- **Where the re-init happens:** every runtime re-init goes through
  `instrumentManager_resetRuntimeSlotFromScene()`, which calls `Katran_initVoice()`
  (`InstrumentManager.c:2759`). That covers a Scene change on a changed track, a per-track
  Scene assignment, and Kit or Instrument loads, from
  `preset_resetAndApplyKitVoiceImage()` (`presetManager.c:1872`).
- **Identical tracks:** a track identical in both Scenes is not re-initialised (S098 P1),
  so it already keeps sounding.

**Change:** `Katran_initVoice()` sets `wasRunning = 0`.
- **Transport running:** the first block sees a start edge, exactly as a transport start
  does. It arms, clears `stopDecay`, and gr rises at `KAT_RUN_RISE` (~20 ms) when `run` is
  127.
- **Transport stopped, or at boot:** no edge, so it stays silent until a start or a kick.
- **The fade:** the pending-apply fade (Q9, `InstrumentManager.c:2469–2485`) still takes
  the old voice to 0 first, so the switch is fade-out then soft start.
- **Cost:** none (a constant moves).

**Same as a transport start, so also:** with `run` 0..126 a start edge arms but gr stays at
0 (`newGr = gr × katRunK[run]`, `:642`). Such a patch still needs a kick, after a switch as
after a start (D1).

### 2.2 K2 — pitch slew `slw`

**What:**
- **Law:** the Colloid's slew law (`ColloidVoice.c:191–192`, `:1502–1504`). `slw` 0 is
  instant; 1..127 is a constant rate in log pitch, from 1 octave per ms to 1 octave per 10 s.
- **Where it acts:** on the note's pitch `base` (`KatranVoice.c:795`), once per block in
  `kat_oscControl()`, so both oscillators glide and Osc 2 keeps its offset.
- **Not affected:** `dtk` follows Osc 2's offset only (`:1005`), so the delay time does
  not glide.
- **Glide start:** the first note after an init lands. Every later note glides from where
  the pitch is (a drone never restarts).

**Row:**
- index 58 (free), key `kat_slew`, `Voice / Slew / slw` (`SHORT_SLW` exists), 0B127;
- 0 = instant = today's pitch, bit-identical;
- placed on the osc page, screen 3, cell 8 (D2).

**Cost:** a 128-entry step table (512 B flash; saves an `alk_exp2f()` per block). Then a
subtract, a clamp and an add per block. That is ≈ 8–10 instructions a block, **+0.3 a
sample**.

**RAM:** a float for the slewed pitch, plus the row byte: +5 B (1,116 → ≤ 1,121 with
padding).

### 2.3 K3 — "Torcido" becomes "Distortn"

**Found** (`git grep -i torcido`, outside `knowledge_files/drafts/`):

| Where | What | Change |
|---|---|---|
| `Core/Menu/MenuLabels.c:142` | `catNames` entry `"Torcido"` (the only on-device text) | `"Distortn"` (8 characters fits `catNames[][9]`) |
| `Core/Menu/menu.h:241` (+ comments `:229`, `:232`, `:321`) | `CAT_TORCIDO` | `CAT_DISTORTN`; comments say "Distortn" / "the loop distortion" |
| `KatranParameters.c:219–221, 290, 311` | `CAT_TORCIDO` on `kat_drive`, `kat_wet`; comments | the new name |
| `KatranVoice.h` (6), `KatranVoice.c` (3), `KatranTables.h:14` | comments (`TORCIDO ch1/ch2`, `/* TORCIDO, this block */`) | "Distortion ch 1 / ch 2" |
| `tools/katran/make_block_diagram.py` (8), `make_block_diagram_p2.py` (6), `gen_kat_tables.py:100` | box labels, the source-patch title, a docstring | "Distortion" (the source-patch credit line is reworded without the name) |
| `tools/dsp_test/modules/katran.c:1411`, `tools/dsp_test/Makefile:2176` | comments | reworded |
| `tools/dsp_test/build/gen/*`, `build/break_kat_*` | generated copies (tracked) | regenerated by the host build; nothing edited by hand |
| `build/LXRV2_lxr02.img`, `SD_CARD_WT/LXRV2_lxr02.img` | the string in the image | gone at the next `make img` (the card copy is yours to refresh) |

**Not touched by the schedule:**
- the struct members `tGain`, `tGain2`, `tTube`, `tWet` (the `t` prefix is not the name);
- `MEMORY.md` and `knowledge_files/` (§11 lists them for you).

### 2.4 K4 — SRR beside ring and FM

**What:** new values on `r/f` (`kat_ring_mode`): `srA`, `srB`, `sAB` after `fAB` (D3).
- **What it does:** a core in SRR holds its loop's delay read between Osc 2's wraps.
  Osc 2's pitch is the sample rate (`coa` / `fin` / `pos` as now), so the hold is pitched
  and tracks the note.
- **Where it acts:** inside the loop, where FM acts (`kat_delayBody()`, `:1090`). The
  aliasing then builds up with feedback.
- **How:** the Q16 read position is held. While it is held, the read returns the same ring
  sample, so the timed tap is a sample-and-hold. The dry tap is gone once K5 is in.
- **The clock:** Osc 2's wrap bit is already the LSB of every `blkB` sample in all four
  forms (`KatranOsc.c:142, 182, 216, 254`).
- **Core B:** reads the OR of `blkB[2n]` and `blkB[2n + 1]`, as the hard sync does
  (`KatranOsc.c:332`).
- **Ring and depth:** an SRR core still rings by `dpt` (its `b` is kept), so `dpt` 0 is
  pure SRR (D3).

**Constant CPU:** SRR gets its own delay-read wrappers (`kat_delayReadAS`, `…BS`), chosen
per core per block like the drive wrappers.
- **Core A:** the hold (a load, a bit test, a select) takes the place of FM's displacement
  (a load, a multiply, a shifted subtract). Its loop is no dearer than the FM read: **≈ 0**.
- **Core B:** pays the extra load and OR, **+0.5 a sample**.
- **Control:** the wrapper choice costs **+0.1** (control).
- **Bound:** `katran_cpu.py` charges each core its dearer wrapper.
- **Fallback:** if core A's SRR read measures dearer than the FM read, the gate fails and
  the step stops.

**Note:** a hold longer than about one ring (2,048 − T samples, Osc 2 below ~20 Hz at the
longest `tim`) sees its held sample overwritten. That is a jump, not a fault. The schedule
decides whether Osc 2 is floored in SRR modes.

**RAM:** the held read position per core, +8 B. **Menu:** `katRingModeNames` gains three
names. `KAT_RM_COUNT` 4 → 7. The `& 3u` mask at `KatranVoice.c:954` becomes a clamp.

### 2.5 K5 — more comb in the loop

**Why the comb is weak today:**
- **The read:** every delay read is `D = (timed + dry) / 2` (`KatranVoice.c:1132`). The
  dry tap is fixed one block back (32 samples, `KAT_TAP_DRY`; core B 16 half-rate
  samples = the same 0.73 ms).
- **The feedback:** `fb × D` (`:1277`). So half of every repeat is a fixed 1,378 Hz comb
  laid over the `tim` comb.
- **The effect:** their peaks don't line up, so the loop's resonance at `tim`'s pitch is
  at most half the feedback's.
- **The Tetrakt's:** it feeds back two close taps (spread ≤ 15 %, `TKT_SDT_SPAN`), which is
  why you hear more comb there (§3.3).

**K5a, recommended (D4):** remove the dry tap: `D = timed`.
- **Sound:** the loop becomes a single comb at `tim`, which `dtk` tracks to Osc 2.
- **What is lost:** the dry tap was K-D5's "oscillator starting transient" colour. Every
  Katran patch changes (an audible change, class S4).
- **Saving:** a load, its index and an add/shift per sample on each core: **≈ −4 core A,
  −2 core B, −4 to −6 a sample** (est.). This pays for K2 and K4 with margin.
- **Staged-read rule:** unchanged (T ≥ one block still holds for the timed tap).

**K5b:** feedback polarity, row index 59 (the last free), `Delay / Polarity / pol`
(`SHORT_POL` exists), a selector `+` / `−`.
- **What `−` does:** inverts `fb` in the control (`:1900`). That gives the hollow
  odd-harmonic comb an octave down.
- **Cost:** 0 a sample (a sign per block).
- **Default:** 0 = `+` = today.

**K5c, optional (D4):** `dtk` also tracks the played note.
- **What:** the comb follows the keyboard (Karplus-like): `toff` adds the note's offset
  from the default note.
- **Cost:** 0 a sample.
- **Sound:** changes patches that play notes with `dtk` > 0.

**Without K5a,** K2 + K4 (≈ +0.9) do not fit the 0.06 margin. Then another Katran saving
of that size is needed first, and none is identified.

### 2.6 Katran total

| | Per sample (est.) |
|---|---|
| Today | 379.94 |
| K5a | −4 … −6 |
| K2 | +0.3 |
| K4 | +0.6 |
| K5b, K5c, K1, K3 | 0 |
| **After** | **≈ 375–377** (gate 380) |

Struct 1,116 → ≈ 1,130 B (gate 1,200). Descriptors 58 → 60; 60–63 stay reserved for the
insert effect.

---

## 3. Drum

### 3.1 D1 — rows, pages and labels

**Rows:** two rows are appended. Every existing index, key, automation ID, token, NRPN ID
and Learn row is unchanged ("leave the rows the same").

| Idx | Key | Cell | Category / Long / Short | Law | 0 = |
|---|---|---|---|---|---|
| 43 | `osc2_mod_base` | fm 0 (in `osc2_mod_amount`'s place) | FM / Amount / `amt` | constant (non-envelope) modulation depth | today |
| 44 | `filter_env_amount` | filter 4 (screen 2) | Filter / EnvAmnt / `env` | mod envelope → cutoff, unipolar | today |

**Pages:**
- mod page screen 1 becomes `dec slp pit fm`:
  - `pitch_envelope_amount` is relabelled `amt` → `pit`;
  - `osc2_mod_amount` moves from the fm page into cell 3 (today `INSTRUMENT_MENU_SKIP`,
    `DrumParameters.c:425`), relabelled `fm`;
- fm page becomes `amt frq wav mod`, with `amt` = row 43 (`:426`);
- filter page gains screen 2 with `env` (`:429`).

**Labels:**
- new short labels `pit` and `fm` (neither exists in `shortNames[]`);
- `DRUM_PARAM_DESCRIPTOR_COUNT` 43 → 45 (`DrumParameters.h`).

Both new rows are 0B127, so a file without the key loads 0 = today. A PM63 row would load
−63 and change old patches.

### 3.2 D2 — the constant FM depth

**Today** (`DrumVoice.c:509`, `:593`, `:687`, `:765`):
- **The modulator:** renders at gain `amt` (`fmModAmount`).
- **fm:** the carrier's depth is `osc.fmMod = amt × env`, so the FM index is `amt² × env`.
- **snc / rng:** use `amt × fmMod = amt² × env` (`Drum_modEnvDepth()`).
- **mix:** a static `amt` / (1 − `amt`) crossfade with no envelope.

**New law, with c = row 43 / 127:**

| Mode | c = 0 | c > 0 |
|---|---|---|
| fm | modulator gain `amt`, depth `amt × env` (today, exactly) | modulator gain 1, depth `amt² × env + c²`, so the index is `amt² env + c²` |
| snc, rng | `amt² × env` (today) | `amt² × env + c²`, clamped by the existing `osc_syncDepthQ30()` / `osc_ringDepthQ15()` |
| mix | `amt` (today) | `min(1, amt + c)` (the constant raises the floor of the mix) |

- **"Minimum":** the depth never falls below c² as the envelope decays. At c = 0 every mode
  makes exactly today's calls with today's arguments, so the output is **bit-identical**
  (host law DR-ZERO).
- **Why per block:** an LFO or velocity on `osc2_mod_amount` writes the float directly
  through its pointer (`modNode_updateValuePolarity()`, `modulationNode.c:1058–1061`). It
  skips any special writer, so the derived gain and depth must be formed in
  `Drum_calcVoiceAsync()`, every block.
- **Constant cost:** a select on c, the same work at every value.
- **Cost:** ≈ 5 instructions a block, **+0.15 a sample**. RAM: one float (+4 B).

### 3.3 D3 — mod envelope → filter

**Where:** the Drum's filter coefficient is already recomputed every block (one `fastTan()`
per slot, `instrumentManager_recalcSlotFilter()` `InstrumentManager.c:3068`, called from
`mixer.c:1453`).

**Change:** the Drum case computes the coefficient from
`fe = min(f + a × 0.45 × env, 0.4498)` in place of `f`.
- **Inputs:** `a` = row 44 / 127 and `env` = the mod envelope's last value (stored by
  `Drum_calcVoiceAsync()`; the recalc runs before the async, so one block, 0.73 ms, late).
- **Unchanged:** `filter.f` itself (the stability rule in `SVF_calcBlockZDF()` and the
  writers keep reading it).
- **At `a` = 0:** `f + 0 × …` is `f` exactly, so the output is **bit-identical**.
- **Stability:** the clamp stays under 0.4499, so the existing stability rule holds.
- **Cost:** two loads, a multiply-add and a clamp, ≈ 6 a block, **+0.2 a sample**.
- **RAM:** the amount and the stored envelope (+8 B).
- **Placement:** in a small Drum function the recalc calls, so `mixer.c`'s inlined code
  does not change shape.

### 3.4 Drum total and its funding

D2 + D3 ≈ **+0.35 a sample** of control on every Drum path, against a "no increase" rule.
No equal saving in the Drum's control path is identified yet (D6):
- **(a) recommended:** the schedule's deep dive measures the Drum's control
  (`tools/alkaline/control_cost.py`) and looks for ≥ 0.35 in it. If none is found, the step
  stops and comes back to you.
- **(b):** fund it from K5a's Katran saving. That only holds under a system-wide budget
  rule, not the per-engine one in force.
- **(c):** accept a Drum budget equal to its Basic share (19,620 cycles a block). The
  dearest Drum is far below it, but that rule is not in force today.

---

## 4. Spc spatializer (Drum, Snare, Cymbal, HiHat)

`voiceSpace.c` is one loop shared by all four engines (`voiceSpace_process()`,
`voiceSpace_processMix()`), so both changes reach all four (D7).

### 4.1 S1 — bipolar tone

**Today:**
- **The tone:** a one-pole low-pass on the two taps' mean, in the feedback only:
  `lp += fbK (mean − lp)`, `ring = x + fb lp` (`voiceSpace.c:270–271`, `:328–329`).
- **The law:** `fbK = tktFbLpK[spt]` (`:158`). `spt` is the `instrument_decimation` byte
  (0..127, init 127 = open).

**New:** `spt` bipolar, displayed PM63 under Spc only (the row stays 0B127 under T+D and
WFd, where it is `srt`).
- **63:** flat (the taps unfiltered).
- **Below 63:** low-pass closing, using the existing table at twice the distance from 63.
- **Above 63:** high-pass opening (`mean − lp`).

**One loop for both sides:**
- **The form:** the feedback becomes `fb (α m + β lp)` with α, β per block: LP α = 0, β = 1;
  HP α = 1, β = −1.
- **Packing:** `fb` folds into α and β, packed as the Q15 pair the loop already uses.
- **Cost:** one more `SMLAWB` a sample: **+1**.

**Patches:** an Spc patch saved at today's default `spt` 127 becomes full high-pass. No
migration. The reset / init value becomes 63, so a new patch starts flat (D7).

### 4.2 S2 — more comb

- **The cause:** the feedback takes the mean of the time tap and the spread tap, which sit
  up to 50 % apart (`vs_block()`, `:135`). Two combs whose peaks don't line up blur each
  other.
- **Why the Tetrakt combs more:** its taps sit within 15 % (`TKT_SDT_SPAN`), so its mean
  still combs.
- **Change:** the feedback takes the time tap alone (`tl << 15` in place of
  `(tl + tr) << 14`).
  - **Sound:** the loop is one comb at `tim` at every spread. Spread only widens the
    stereo output (its R tap still reads the same ring).
  - **Saving:** the add, **−1 a sample**.
- **Net with S1:** 0. The loop stays at 48 / 54, inside the Spc ceiling. **Gate:** the
  linked loop counts are no higher than 48 / 54.
- **Patches:** Spc patches with spread > 0 ring more (D7).

---

## 5. Arp — Step Multiple automatable, velocity pattern not

**Today** (`ARPEGGIATOR_GENERATOR.md` §2.4, §3; `GeneratorArp.c`):
- **`vel`:** a lane field (lane 4, bits 0..3, 16 values; `ARP_F_VEL`, `:129`), automatable
  and Morphed.
- **`mul`:** the type's aux field (`gen_arpAux`, `:112`: `GEN_LANE_AUX`, 4 bits, 7 values).
  It is not a lane, so it is never automated or Morphed (S106 P9 Q18 (a)).
- **Readers:**
  - `gen_arpBuild()` reads `velPat` from the lane (`:463`) and `m6` from `ctx->aux` (`:465`);
  - `gen_arpLiveNote()` reads `vel` from the lane (`:724`) and `mul` through `gen_auxGet()`
    (`:728`);
  - the live arp's repeat reads `seq_liveArpMul6[]` (`sequencer.c:7714`).

**Change (A1):** the two trade places. Both are 4-bit fields, so the layout holds.
- **`mul`:** lane 4 bits 0..3, flag `GEN_FIELD_ORDERED` (Morph steps through the lengths
  in order).
- **`vel`:** the aux field (16 values fit its 4 bits).
- **The readers:** the build and live-note readers swap sources. `ctx->aux` gives `vel`,
  the lane gives `mul`. The live arp's `mul6` then comes from the effective lanes, so lane
  automation and Morph reach it.
- **Rebuilds:** a `mul` change on the lane rebuilds the arp through the existing
  effective-lane comparison (`gen_service()`), like `oct` and `dir` today.
- **Cost:** no RAM, no DSP, no TIM3 cost change.
- **Reverses:** S106 P9 Q18 (a).

**Consequences (D8):**
- **Stored bytes:** an arp saved before this change reads its old `vel` index as `mul`
  (clamped to 0..6) and its old `mul` as `vel`. No migration (standing rule). Arp tracks
  saved since S106 need their two values re-set.
- **Generator page:** each knob's cell moves. `mul` takes `vel`'s lane cell, and `vel`
  takes the aux cell (`DTYPE_TAG_GEN_AUX`, `menu.c:3619`), because the page order is the
  field order. Keeping each knob in its old place would need a page-order exception;
  not recommended.

---

## 6. Advanced Colloid / Alkaline FX

### 6.1 The frame (unchanged)

The Advanced effect screen stays `fx dpt rte mix` on both types (`InstrumentManager.h:328–340`).
- **Type ids:** the new types take the next values: 0 `off`, 1 `chr`, **2 `fld`, 3 `phs`,
  4 `cmb`, 5 `oct`**. `ADV_FX_COUNT` 2 → 6; `fxTypeNames` gains four names.
- **Rows:** the three common rows get each type's meaning. No row is added. The Colloid
  has one free descriptor index (63) and 16 B of slot reserve, so nothing can live in its
  voice struct.
- **State:** every type claims the slot's voice unit, as `chr` does
  (`instrumentManager_unitsWanted()`). Its state lives in the unit (the BBD keeps
  `BbdChorusState` in the unit's tail). `fld` and `phs` need no ring but use the unit for
  their state.
- **Type changes:** a type change is a fixed-selector write in the foreground. It clears
  the unit, as the FxBuffer contract requires. **RAM:** 0 new bytes.
- **Display:** the `dpt` cell shows the Juno names for 0..2 under every type today
  (`menu.c:3627`). It becomes type-aware: names only under `chr`, each new type its own
  display.
- **Quiet test:** generalised from `bbdChorus_tailDone()`. `cmb` at high feedback rings for
  seconds, so its tail is bounded by an output-level test, not a fixed block count.

**The CPU gate for every type:** loops + control / 32, on the same host tool and ELF, is
no higher than `chr`'s on that engine (Colloid 47.0, Alkaline 47.8; re-measured at step 0).
The code goes to flash (no ITCM: 960 B left). The draft's caution stands: flash-resident
code may run nearer 2.0 cycles an instruction than the Colloid's 1.4. The device run of the
two-Advanced Scenes is the final gate (§9).

### 6.2 The four types

| Type | What | `dpt` | `rte` | `mix` | Colloid form | Est. Alkaline / Colloid |
|---|---|---|---|---|---|---|
| `fld` wavefold | post-chain fold. The fold law is the cheapest that passes the gate: the `voiceFold` triangle fold, or a sine fold from the 1,024 sine table | drive into the fold (×1..×8) | symmetry (bias: even harmonics off centre) | dry / wet | the same fold on each side (stereo kept), with the cheaper law if two folds don't fit | ≈ 15 / ≈ 28 |
| `phs` phaser | 6 first-order allpasses with feedback; the coefficient once per block from a triangle LFO | sweep depth; above 64 adds feedback to 0.7 | LFO rate | dry / wet | the draft's form C: one chain on the mid, wet + to L and − to R (draft §3.4) | ≈ 34 / ≈ 38 |
| `cmb` comb | a tuned feedback comb that follows the played note (Karplus-like): interpolated read, one-pole damping in the loop | feedback, bipolar (63 = 0; below: inverted, odd harmonics) | tuning against the note, ±24 semitones (64 = unison) | dry / wet | two rings (≈ 1,100 samples each: lowest pitch ≈ 40 Hz) or the mid (D11) | ≈ 20 / ≈ 36 |
| `oct` octave / harmonics doubler | two crossfaded taps on one ring (the CrumpBit `pit` method at 16 bits), on the mono signal or the mid | interval stops: −24 −12 −5 +7 +12 +19 +24 (the "harmonics") | doubler detune (± cents) | shifted level | one shifter on the mid, added to both sides | ≈ 40 / ≈ 45 (**tight** against 47.0) |

- **Wavefold:** this is your "simpler for Colloid" note. If two folds don't fit under the
  chorus, the Colloid uses the cheaper law on both sides rather than giving up stereo.
- **Octave:** `oct` is the tightest. Its alternative is the analog-pedal octaver (D12): a
  flip-flop sub-octave plus a full-wave octave-up. That is ≈ 15 / ≈ 20, with the guitar
  pedal's glitchy character, and it mistracks on Colloid chords (paraphonic).
- **Phaser:** the Colloid phaser is form C only. Form A (≈ 66) and form B (≈ 50) exceed the
  chorus.

### 6.3 Shared work

- **Control:** one control function per type, dispatched by `fxType`. The Alkaline is mono
  in, stereo out (as `bbdChorus_renderAlkaline()`), the Colloid stereo.
- **Row meanings and labels:** reached through the existing inactive-cell predicates
  (`AlkalineParameters.c:440–449` and the Colloid's twin). Each type's cells carry its own
  label (as CrumpBit's labels hook).
- **Host module:** `tools/dsp_test/modules/advfx.c` covers:
  - `mix` 0 gives the dry exactly;
  - the allpass chain is unit-magnitude;
  - the comb is in tune within 3 cents across the note range;
  - the fold is bounded;
  - the shifter's interval is exact at steady state;
  - every type is constant-cost (one loop per engine form);
  - plus break builds.

---

## 7. RAM

| Owner | Region | Bytes | Inside an existing reserve? |
|---|---|---|---|
| `KatranVoice` (slew pitch + row byte, SRR hold ×2, polarity byte) | runtime slot (SRAM1) | ≈ +14 (1,116 → ≈ 1,130) | yes: the 1,200 B gate, 1,264 B slot reserve |
| `DrumVoice` (constant depth, filter env amount, stored envelope) | runtime slot | +12 (712 → 724) | yes |
| Advanced FX state | the claimed FxBuffer voice unit (DTCM) | 0 new | yes: the unit `chr` already claims |
| Generators, Spc | — | 0 | — |

No new RAM outside the existing reserves. The struct growths still need your sign-off under
the RAM rule (D14).

---

## 8. Flash

| Item | Est. |
|---|---|
| K2 slew table + code | +0.6 KB |
| K4 two delay-read wrappers + names | +0.5 KB |
| K5 (dry tap out, polarity) | ≈ 0 |
| D1–D3 (two rows, labels, code) | +0.3 KB |
| S1, S2 | +0.1 KB |
| A1 | ≈ 0 |
| F1: `fld` (glue to `voiceFold`), `phs`, `cmb`, `oct` × two engine forms, controls, labels, type-aware `dpt` | +5.9 KB |
| **Total** | **≈ +7.4 KB** |

735,640 → ≈ 743,000 B. Headroom 18,024 → ≈ 10.6 KB, **under the 16 KiB warning**
(`link_budget.py`), with 0 left to spare there (D13).
- **(a)** accept a headroom of ~10 KB;
- **(b)** stage F1 (e.g. `fld` and `cmb` first, ≈ 3 KB) and keep ≥ 16 KiB;
- **(c)** find flash savings first (a separate investigation; none is proposed here).

---

## 9. Order of work and gates

| Step | Work | Gate |
|---|---|---|
| 0 | Baselines, no source change. `katran_cpu.py` (379.94), the Drum's dearest path (`elf_looppath.py` + `control_cost.py`), the Spc loops (48 / 54), both choruses (47.0 / 47.8), `link_budget.py`. Recorded in `tools/dsp_test/baselines/s108/` | the figures reproduce §1 |
| 1 | K3 rename, K1 soft start | `make all`; host law KA-SOFT (init with the transport running arms on the first block; at boot it does not) |
| 2 | K5a, then K2, K4, K5b (K5c if adopted) | `katran_cpu.py` ≤ 380 after each; KA-COMB (D is the timed tap), KA-SLEW (`slw` 0 bit-identical; the rate law), KA-SRR (the hold equals a reference S&H clocked by the wrap bits); KA-DLY / KA-FOLD re-baselined for K5a; `sizeof` ≤ 1,200 |
| 3 | D1, D2, D3 and their funding (D6) | DR-ZERO (both new rows 0: bit-identical blocks in fm / mix / snc / rng × T+D / WFd / Spc against the step-0 build); the Drum's dearest ≤ step 0 |
| 4 | S1, S2 | linked loops ≤ 48 / 54; SP-TONE (63 = the taps; LP side = the old law at the mapped byte); SP-RING unchanged |
| 5 | A1 | the generator host tests, adapted; GEN-SWAP (lane automation of `mul` changes the build; `vel` in aux) |
| 6 | F1, one type at a time (order D10) | each type ≤ `chr` on its engine; the `advfx` laws; `link_budget.py` |
| 7 | Whole suite, release build, flash | `make -k -C tools/dsp_test all` (no failure beyond the known `voice_control` 14 and `alkaline` AL-OD0); `elf_s099_check`; the mixer's hot loops and inlined set unchanged |
| 8 | Device | a Katran over a Scene change while running (soft start); the two-Advanced Scenes at 99 % (S101) with each new FX type: ≤ 144k cycles |

Each DSP step is also checked against `P4_OSC_SYMS` (no other engine's loop moves). The
Katran, `voiceSpace.c` and `BbdChorus.c` objects compile `-Ofast -fno-lto`, so they cannot
move LTO's partition. The Drum's changes are in the LTO unit, so step 3 also diffs the
inlined set.

---

## 10. Decisions

| # | Question | Recommendation |
|---|---|---|
| D1 | K1 applies to every runtime re-init (Scene change, per-track Scene, Kit / Instrument load) while the transport runs; a `run` 0..126 patch still needs a kick, as after a transport start | yes, as stated |
| D2 | K2: `slw` at index 58, osc page screen 3 cell 8, category Voice; first note after an init lands, every later note glides | yes |
| D3 | K4: three modes `srA srB sAB` (per core, like FM) or one `srr` (both); an SRR core keeps ringing by `dpt` (0 = pure SRR) | three modes; keep the ring |
| D4 | K5a removes the fixed dry tap from the loop (every Katran patch changes; funds K2 + K4); K5b polarity row at 59; K5c `dtk` follows the note | K5a and K5b yes; K5c your call |
| D5 | D1 page layout, the keys `osc2_mod_base` / `filter_env_amount`, and the D2 law (sum, `amt² env + c²`; mix floor `min(1, amt + c)`) | yes |
| D6 | Drum funding (§3.4): (a) find ≥ 0.35 in the Drum's control or stop; (b) fund from K5a; (c) Basic-share budget for the Drum | (a) |
| D7 | S1 + S2 on all four Spc engines (one shared loop); Spc patches saved with `spt` 127 become full high-pass; the init `spt` becomes 63 | yes |
| D8 | A1 as described: the cells swap places; saved arp bytes reinterpret (no migration); reverses S106 P9 Q18 (a) | yes |
| D9 | F1 set and type order `fld phs cmb oct` after `chr` | yes |
| D10 | F1 build order | `fld`, `cmb`, `phs`, `oct` (cheapest first; `oct` last because it is tightest) |
| D11 | `cmb` on the Colloid: two rings (true stereo, lowest pitch ≈ 40 Hz) or one comb on the mid (≈ 20 Hz, cheaper) | two rings if it passes the gate, the mid if not |
| D12 | `oct`: granular two-tap shifter (clean, any source, tight) or the analog octaver (cheap, pedal character, mistracks on chords) | the shifter; the octaver is the fallback if it fails the gate |
| D13 | Flash (§8): (a) accept ~10 KB headroom, (b) stage F1, (c) savings first | (b) unless you accept (a) |
| D14 | RAM (§7): Katran +≈14 B, Drum +12 B, inside their slot reserves | approve |

---

## 11. Statements this work makes out of date (for you)

**Under the S093 edit rule, no step edits these. The rename alone ("ANY 'torcido'
reference … not in drafts") reaches the following:**
- `MEMORY.md` (the Katran bullet: "TORCIDO shaper");
- `KATRAN_MODULE_REFERENCE.md` (7), `KATRAN_MODELLING_REFERENCE.md` (7);
- `MENU_UI_SPEC.md` (1);
- `log_archive/103_…`, `105_…` (5 each), `000_SESSION_INDEX.md` (3);
- `volatile/S103_WORKING_NOTES.md`, `S105_WORKING_NOTES.md`, `OPEN_TESTS.md`.

**Other statements:**
- `MEMORY.md` Katran bullet: CPU 379.94, `1,116 B`, 58 descriptors, "free 58–59", the
  ring/FM mode list, "TORCIDO shaper in feedback loop".
- `KATRAN_MODULE_REFERENCE.md` §4.1 (delay read with the dry tap), §8 (pages, index map,
  row budget, `r/f` values), §11 (cost); `KATRAN_MODELLING_REFERENCE.md` "Dry tap" (l. 68),
  B comb (l. 322).
- `ARPEGGIATOR_GENERATOR.md` §2.4, §2.6, §3 (aux = `mul`, not automatable);
  `PATTERN_GENERATORS.md` §2.3 aux row (the arp's aux example).
- `MEMORY.md` Advanced effect page bullet and `InstrumentManager.h:328–340`'s own
  description (types beyond `chr`); `COLLOID_MODULE_REFERENCE.md` /
  `ALKALINE_MODULE_REFERENCE.md` Advanced sections.
- `MEMORY.md` Voice chain bullet (Spc: "LP1 TPT SVF output" covers Cymbal/HiHat; the Spc
  tone is now bipolar; feedback from the time tap); `101_SESSION_HANDOFF_LOG.md` §7.3 is
  history, not to be edited.
- `INSTRUMENTS_DSP_REFERENCE.md` / `MENU_UI_SPEC.md` where they list the Drum mod / fm /
  filter pages.
- `knowledge_files/drafts/DRAFT_COLLOID_ALKALINE_ADVANCED_FX.md`: superseded by §6 once
  adopted (yours to move to `drafts/done/`).

---

## 12. Notes for the deep dive

- **Katran:**
  - `katran_cpu.py` must count the new SRR wrappers by name and charge each core its dearer
    wrapper. The drive wrappers set the precedent.
  - KA-DLY's reference includes the dry tap, so it changes with K5a. Fix the reference, not
    the code.
- **Drum:**
  - D2 touches `Drum_calcVoiceAsync()` and the fm / mix / snc / rng branches in
    `Drum_calcVoiceSyncBlock()`. The mix branch passes `fmModAmount` to two renders
    (`:687`, `:691–693`); with c > 0 they take the floored value.
  - Keep no derived value live across a render call (`MEMORY.md` failed approach: "a local
    variable live across a voice render"). Store it in the voice.
- **Spc:**
  - the PM63 display under Spc only needs a `menu_spaceRole()`-style override for the
    `instrument_decimation` cell (the row's dtype stays 0B127 for `srt`).
- **Generators:**
  - the aux descriptor's count becomes 16 and its names the velocity names;
  - `gen_setType()`'s defaults (§2.7 of the arp spec) write `mul` 0 into lane 4 and `vel` 0
    into aux;
  - `seq_liveArpMul6[]` is set where `gen_arpLiveNote()` returns `mul6`; check that the
    effective lane (with overlays) is what it reads.
- **Advanced FX:**
  - `instrumentManager_writeFxType()` clamps to `ADV_FX_COUNT − 1`; the menu asserts the
    names' count against `ADV_FX_COUNT` (`MenuText.h:416`);
  - the Basic Colloid / Alkaline seed tables (`colloid_fx_seed[]`, `alkaline_fx_seed[]`,
    S107 P2) keep `fx_type` `off`.
