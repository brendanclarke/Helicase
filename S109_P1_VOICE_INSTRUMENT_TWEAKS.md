# S109 P1 — Voice and instrument tweaks: plan

**Date:** 2026-12-02 (revision 3: 2026-12-05). **Branch:** `dev-ph8-generators`. **Base:**
HEAD `6c1f6b6e` ("S107 p3 post implement checkin"), clean tree, for revisions 1 and 2; see
revision 3 for the current base. Line numbers below are for that commit unless revision 3
says otherwise. **Status:** plan, **adopted** (your answers, 2026-12-05: every decision and
question as recommended; see §R3). No source is changed by this document. **Next:** the
implementation schedule, `S109_P1_IMPLEMENTATION.md`.

This plan was written as "S108 P1". S108 P1 became the AutoSave fix
(`S108_P1_MORPH_MIDI_BURST_AUTOSAVE_FIX.md`, `S108_P1_IMPLEMENTATION.md`), so this work is
S109 P1. Older text below that says "S108" for this plan's own files (the baseline folder,
the ITCM section, the grep gate) is replaced by §R3.1.

**Revision 2 (2026-12-03): verification pass.**
- **Base:** HEAD is now `bf362cf8` ("s108 planning"). It adds three Markdown files only, so
  every source line cited still holds.
- **What was checked:** each claim, row, line, tool and gate against the tree. Flash was
  measured on the current `build/lxr02.elf` (§1).
- **Markers:** additions are marked **[R2]**. Corrections to revision 1 are marked
  **[R2 fix]**.
- **Most important corrections:**
  - the S1 default (§4.1): `spt` is the `srt` byte, and 210 library Drums store 127;
  - the D3 clamp breaks bit-identity at cutoff 127 (§3.3);
  - K5b needs a second sign (§2.5);
  - the `cmb` ring sizes do not fit a voice unit (§6.1);
  - D13 (b) cannot keep 16 KiB (§8);
  - the three S108 plans together exceed the flash (§13 Q1).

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

## R3. Revision 3 (2026-12-05): S108, your answers, and the code dive

Revision 3 brings the plan in line with the S108 work now in the tree, records your answers,
and folds in what the code dive for the schedule found. Where a section below conflicts with
this one, this one holds. Inline **[R3]** markers point here.

### R3.1 Base, names and records

- **Base:** HEAD `f77b2e83` plus the uncommitted S108 P0 (`UI_OS`, the TIM3 probe) and S108 P1
  (AutoSave quiet window, burst yield) edits. Between `6c1f6b6e` and this tree, 11 files changed
  (`git diff --stat 6c1f6b6e`). Of the files this plan cites, only `mixer.c` and `filesystem.c`
  changed. Two citations moved:

  | Was | Now |
  |---|---|
  | `mixer.c:1453` (`instrumentManager_recalcSlotFilter(slot)`) | `mixer.c:1461` |
  | `filesystem.c:33579` (`instrumentManager_resetSlot(destination, type)`) | `filesystem.c:33661` |

  Every other cited line still holds.
- **Names:** this is S109 P1. The schedule is `S109_P1_IMPLEMENTATION.md`; the records go in
  `tools/dsp_test/baselines/s109/`; any ITCM section would be `.itcm.s109` (none is planned).
- **Dependency on S108:** the image this plan builds on is S108 P1's R2
  (`tools/dsp_test/baselines/s108p1/R2_lxr02.elf`; the current `build/lxr02.elf` matches it).
  Two S108 device checks are still open: P0's step 3 (the `UI_OS` A/B) and P1's §8.5 re-check.
  The non-F1 work does not depend on them (§R3.2). F1 does: if `UI_OS` were rolled back,
  flash returns to the revision 2 position (§8) and F1 waits.

### R3.2 Flash (replaces §8's conclusion; closes D13, Q1, Q2)

- **Now:** `link_budget.py arm-none-eabi-nm build/lxr02.elf`: **694,172 / 753,664 B, headroom
  59,492 B** (S108 P0 saved 41.8 KB; S108 P1 added 272 B and 24 B). ITCM 15,424 B. FXBUF
  margin 3,776 B.
- **This plan:** ≈ +8.6 KB (the §8 items, the K2 table back in, the Spc tone rows and seed
  table, the phaser law table). Headroom after it ≈ 50.9 KB.
- **All three S108-era plans together:** this one (≈ 8.6), `DRAFT_GENERATORS_EXPANSION.md`
  (≈ 10–11) and `DRAFT_POLYPHONIC_MODE.md` (5–8): ≈ 24–28 KB, leaving ≈ 31–35 KB, above the
  16 KiB warning.
- **So:** D13 is closed (nothing to stage), Q1 is closed (no allocation needed), and Q2's rule
  never triggers while headroom is above 16 KiB. The Katran's CPU gate is the tighter limit,
  so **K2 goes back to the 512 B table** (D2 as revision 1 had it).

### R3.3 Your answers (2026-12-05)

"As recommended", for every item:

| Item | Answer as built into the schedule |
|---|---|
| D1 | K1 on every runtime re-init; `run` 0..126 still needs a kick |
| D2 | `slw` at index 58, osc page cell 8, category Voice; the first note after an init lands; **the 512 B step table** (§R3.2) |
| D3 | three modes `srA srB sAB`; an SRR core keeps ringing by `dpt` |
| D4 | K5a and K5b yes. K5c was "your call", which is not an adoption: **K5c is not scheduled** (Q12 is then moot). Say if you want it. |
| D5 | the Drum page layout, keys and the FM law as written |
| D6 | (a): find the saving in the Drum's own control path or stop (§R3.5 names the candidate) |
| D7 | S2 on all four Spc engines; S1 through Q5 (b) |
| D8 | A1 as described (cells swap places; saved arp bytes reinterpret) |
| D9–D12 | `fld phs cmb oct`; build order `fld cmb phs oct`; Colloid `cmb` two rings (half rate, §R3.7), the mid if that fails; `oct` the granular shifter, the octaver the fallback |
| D13 | closed (§R3.2) |
| D14 | approved; the revised byte counts are in §R3.8 |
| Q1, Q2 | closed (§R3.2) |
| Q3 | (a): K2 and K5b take rows 58 and 59; Part B's reservation is retired |
| Q4 | (b): the S109 documents from the schedule on say "the old name" |
| Q5 | (b): a new `spc_tone` row per Spc engine, seeded 63 |
| Q6 | (a): `pol` automatable; the sign change ramps (see §R3.4 for how) |
| Q7 | (a): build `tools/dsp_test/modules/drum.c` |
| Q8 | (b): a per-type seed mask as type data; the arp masks `mul` |
| Q9 | (a): accept the cut on an Instrument load |
| Q10 | yes to the type table, `units` 0 allowed, half rate allowed per type, the root note |
| Q11 | (b): a per-row reset value table, introduced with Q5 |
| Q12 | moot (K5c not scheduled) |

### R3.4 Katran: what the code dive changed

- **K4 cost [R3 fix].** The FM displacement in `kat_delayReadA` is 3 instructions (`ldrh`,
  `smulbb`, `sub …, asr #8`; `baselines/s108p0/ui_os/loops.txt`). A branchless hold is 4 (load,
  test, IT, move). So core A is ≈ **+1** a sample, not ≈ 0. Core B reads both wrap bits with
  one 32-bit load: `blkB` is at offset **452** in `KatranVoice` (compile probe with the
  firmware flags), so 4-byte aligned; the schedule pins that with a `_Static_assert`. Core B
  is then +1 per half-rate sample, **+0.5** a sample.
- **K4 entry.** A core that enters SRR starts its hold at this block's read position, so its
  first block reads the timed tap until the first wrap. No Osc 2 floor: a hold longer than
  2,048 − T samples reads what the ring has since written there, a jump that is part of the
  sound (decided in the schedule).
- **K4 form.** The SRR read is the same `kat_delayBody()` with a compile-time `srr` flag (as
  the drive wrappers pass `drive` to `kat_coreBody()`), so the two break builds that edit its
  lines (`katran_break_dly`, `katran_break_ramp`) reach both forms.
- **K5a measured.** The dry tap in `kat_delayReadA` is 5 instructions (`ubfx`, the index
  `add`, `ldrsh`, `add`, `asrs`). In `kat_delayReadB` it is 4 (its index is the loop counter).
  So K5a saves 5 + 4 / 2 = **7** a sample.
- **K5b [R3 fix]: the sign goes on the ring-write gain, not on `fb` and `mk`.** Every ring
  write is `gr × (sL + xfb·Do + fb·D)`. Negating the run gain `gr` negates the direct return
  `fb·D` and the band return `sL` together (the R2 requirement). It also negates the
  cross-feed term. Each core is then a negative loop, and an A → B → A round trip stays
  positive, as it would with the R2 form. `gr` already ramps per sample, so the switch ramps
  from +g to −g over one block with no new per-sample work: the async forms a signed start
  `grQ` and step `grQStep` once a block, and `kat_coreBody()` reads those instead of
  `gr`/`grStep`.
  - At `pol` + the two are exactly today's values (× 1.0 and + 0.0, and `rs` is a power of 2).
  - The magnitude `gr` and its run law are untouched, so `Katran_isQuiet()`, the fade and the
    stop decay are unchanged.
  - This answers Q6 (a) at 0 a sample: R2's "ramp `mk` through 0" would have needed a
    per-sample ramp.
- **Totals.** K5a −7; K2 (table) +0.3; K4 core A +1, core B +0.5, control +0.1; K5b ≈ +0.2 (the
  signed gain, per block); K1, K3 0. From 379.94: **≈ 375** (gate 380).
- **Rows.** `kat_slew` 58 (osc page cell 8), `kat_polarity` 59 (click page cell 7, the empty
  cell after `spr`). The descriptor count is 60, equal to `KATRAN_PARAM_FX_FIRST`; the assert
  `KAT_PARAM_COUNT <= KATRAN_PARAM_FX_FIRST` still holds. `pol` takes a new on/off tag, 11
  (`katPolarityNames`: ` + ` / ` - `), the first free one.

### R3.5 Drum: the funding candidate (D6 (a))

`Drum_calcVoiceSyncBlock()`'s fm branch divides by `(float)(size - 1u)` once a block on both
carrier paths (`DrumVoice.c:840` typed, `:861` stock). That is one VDIV a block (≈ 14 cycles)
on every fm block, the dearest path included. `size` is always `OUTPUT_DMA_SIZE` (`mixer.c:1555`
is the only render call). So `× (1.0f / (OUTPUT_DMA_SIZE − 1))` gives the same value
whenever the ramp is idle (the numerator is exactly 0), and differs by at most one rounding
when a fre/itp retrigger arms it.

- **What it pays for:** D2 (≈ 10 instructions a block) and D3 (≈ 12 with its call). Against
  them: one VDIV fewer, plus its `vcvt`.
- **The gate:** the schedule's Drum step measures both sides with `elf_blockpath.py` and
  `control_cost.py`, VDIV counted separately (S093 rule). If the saving is not at least the
  cost, the step stops and comes back to you, as D6 (a) says.

**D3's form.** The Drum case of `instrumentManager_recalcSlotFilter()` calls a new
`Drum_recalcFilter()` (flash, `DrumVoice.c`). It forms `fe` and computes `g` with the same
expression `SVF_recalcFreq()` uses (`fastTan(M_PI * fe)`, the ITCM `fastTan()`). At amount 0,
`fe == f` exactly, so `g` is the same bits. No ITCM attribute is edited.

**DR-ZERO host module.** `modules/drum.c` (Q7 (a)) is its own step, before D2 / D3.

### R3.6 Spc: the bipolar tone (Q5 (b), Q11 (b))

- **Rows.** A new row `spc_tone` (`Space / Tone / ton`, `DTYPE_PM63`, `MOD_PM63`, bound to the
  engine's `space.tone` byte) in each of Drum (index 45), Snare (42), Cymbal (43) and HiHat (43).
- **The seed.** It is seeded **63** by a new per-row reset table, `instrumentManager_rowSeeds[]`,
  applied in `instrumentManager_resetSlot()`. Every Scene, Kit, Instrument and Bank load stages
  through that reset (the six call sites in `filesystem.c` were checked), so a file without
  the key loads flat. The S107 P2 family seed stays as it is; rows already shipped keep 0.
- **The `srt` byte.** It is `srt` again in every chain. Its writer no longer stores
  `space.tone`.
- **The law.** 63 is flat: the feedback takes the time tap unfiltered. Below 63 it is a
  low-pass, `tktFbLpK[1 + 2t]` (≈ 615 Hz .. 15.7 kHz). Above 63 it is a high-pass, `m − lp`,
  from a new 64-entry table `vspaceHpK[]`: 30 Hz .. 3 kHz, log, by ear. One loop serves all
  three: the feedback is `fb (α m + β lp)` with (α, β) = (0, 1) LP, (1, 0) flat, (1, −1) HP.
  It is packed as `ab = αfb | βfb << 16` and `kslv = fbK | slv << 16`, so the loop holds two
  pair registers, as today. It costs one `SMLAWT` (+1); S2 removes the `(tl + tr)` add (−1).
- **Register pressure.** `voiceSpace_process`'s loop already reloads 7 values from the stack
  in its 48 instructions. If the linked loops come out above 48 / 54, the fallback is S2 alone
  (−1) with the tone left as today's LP on the new row (Q5 (c) behaviour), and the step
  reports to you.
- **Menu.**
  - Under Spc the new row takes the `spt` label (`menu_spaceRole()` now maps `spc_tone`, not
    `instrument_decimation`).
  - Under T+D / WFd it shows "---" (`instrumentManager_cellInactive()`).
  - The `srt` cell shows "---" under Spc (the mixer runs no SRR there, as today).
  - The row sits on the mix page's screen 2, cell 4. **Consequence:** under Spc the mix page
    reads `vol pan --- spc | spt`, not S101 P3's `vol pan spt spc`. Say if you want `spt`
    elsewhere; the transient page's screen 2 is the alternative.

### R3.7 Arp and Advanced FX

- **A1 seed (Q8 (b)).** `gen_type_desc_t` gains `seed_ignore[GEN_LANES]`: the lane bits each
  type's seed ignores (0 by default, so `gen_typeOff` and any later type hash every bit, as
  today). One engine function, `gen_buildSeed()`, forms the seed for the build
  (`GeneratorEngine.c:655`) and the live arp (`GeneratorArp.c:712`), so both mask alike. The
  arp masks lane 4's bits 0..3 (`mul`).
- **F1 units (Q10).** The table allows `units` 0, but **every new type claims one unit**:
  - `phs`, `cmb` and `oct` need state or rings;
  - `fld` keeps its ramped gains and a DC trim in the unit's tail. It has no ring, but the
    Colloid's 16 B of slot reserve cannot hold its state.
  - Because chr, fld, phs, cmb and oct all hold one unit, a type change between two "on"
    types never releases and reclaims, so the bus Effect is not reseated. Only off ↔ on
    reseats it, as today.
- **F1 half rate.** The Colloid's `cmb` runs at half rate on two 1,024-sample rings (lowest
  note ≈ 21.5 Hz). `phs` and `oct` start at full rate; either may take the half-rate form if
  it misses its gate.
- **F1 pitch.** `cmb` follows the note through one engine-agnostic helper:
  `(osc.midiFreq >> 8) + note − MIDI_DEFAULT_TRIGGER_NOTE`, plus the fine detune, the formula
  the Katran and the Alkaline use. On a paraphonic Colloid that is the root (`note`).
- **F1 tails.**
  - `cmb`'s tail is counted from its own feedback and loop length: T60 blocks from `|fb|` and
    T, a per-block log.
  - `phs` keeps 64 blocks; `oct` 64 blocks (two ring lengths); `fld` 1 block.
  - The quiet test calls the type's own `tailDone()`.

### R3.8 RAM (replaces §7's figures; D14 approved)

| Owner | Region | Bytes | In a reserve? |
|---|---|---|---|
| `KatranVoice`: `pitchCur` 4, `slew` 1, `pitchJump` 1, `polarity` 1, `srrMask` 1, `srrQ[2]` 8, `grQ` 4, `grQStep` 4, `polNow` 4 | runtime slot (SRAM1) | +28 → **1,144 B** (gate 1,200, reserve 1,264) | yes |
| `DrumVoice`: `fmModBase` 4, `fmModGain` 4, `fmC2` 4, `fltEnvAmount` 4, `modEnv` 4 | runtime slot | +20 → **732 B** | yes |
| `VoiceSpace` | — | 0 (the tone byte stays; only its writer changes) | — |
| Advanced FX state | the claimed FxBuffer voice unit (DTCM) | 0 new | yes |
| `instrumentManager_rowSeeds[]`, `vspaceHpK[]`, `katSlewStep[]`, the phaser law table | flash | — | — |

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

**[R2] Changes to the rows above:**
- **K2:** computing the step per block (the Colloid's form) instead of a table saves the
  512 B table for ≈ +0.5 a sample (§2.2).
- **K4 core B:** can be ≈ 0 with one 32-bit read of the two wrap bits (§2.4).
- **K5:** the saving is −6 … −7.5 a sample by the s105 per-iteration counts (§2.5).
- **K5b:** needs the band input gain `mk` negated as well as `fb`. Still 0 a sample (§2.5).
- **D3:** the clamp must act on the addition only, or cutoff 127 changes at amount 0
  (+1 a block, §3.3).
- **S1:** blocked on the default byte (§4.1, §13 Q5).
- **F1 `cmb`:** two 1,024-sample rings, not two of ≈ 1,100 (§6.1).
- **D2 / D3:** need a new host module to prove DR-ZERO (§3.4).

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

**[R2] Re-checked in the tree:**
- **Flash, ITCM, FxBuffer:** `python3 tools/diagnostic_tools/link_budget.py arm-none-eabi-nm
  build/lxr02.elf` (ELF of 2026-12-03 07:22) gives:
  - flash 735,640 / 753,664 B, headroom 18,024 B;
  - ITCM 15,424 B;
  - FXBUF 126,656 B, margin 3,776 B over the 122,880 B minimum.
- **Before the flash warning:** the 16 KiB warning trips at 16,384 B, so only **1,640 B** of
  growth is left before it.
- **Katran breakdown:** `tools/dsp_test/baselines/s105/katran_cpu_s4b.txt` gives:
  - loops 297.0 + 2,654 / 32 = 379.94;
  - per iteration: delay A / B 21 / 21, core A / B 82 / 88, out 35.

  Core B iterates 16 times a block, so its figures count half a sample each.
- **Spc loops:** no Spc loop baseline file exists in `tools/dsp_test/baselines/`. The 48 / 54
  are the S101 handoff log's figures. Step 0 records them (§9).
- **Gate tools:** each one exists at the path below.

  | Tool | Path |
  |---|---|
  | `katran_cpu.py`, `elf_looppath.py`, `elf_blockpath.py`, `elf_loopdump.py`, `elf_hotloops.py`, `check_special_tags.py` | `tools/dsp_test/` |
  | `control_cost.py` | `tools/alkaline/` |
  | `link_budget.py` | `tools/diagnostic_tools/` (arguments: the `nm` executable, the ELF) |
  | `elf_s099_snapshot` / `elf_s099_check` | `tools/dsp_test/Makefile` targets |
- **LTO:**
  - outside it (`-fno-lto`): `KatranVoice.c`, `KatranOsc.c`, `voiceSpace.c`, `BbdChorus.c`
    and the Colloid objects;
  - inside it: `DrumVoice.c`, `AlkalineVoice.c` and `InstrumentManager.c`.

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

**[R2] Every path that reaches `Katran_initVoice()`:**

| Caller | Path | Q9 fade first? | With K1 |
|---|---|---|---|
| `presetManager.c:1872` → `instrumentManager_resetRuntimeSlotFromScene()` | PERF Scene change (SEQ), per-track Scene (VOICE + SEQ), queued change, chain step, MIDI program change, Kit load | yes: the deferred Scene / Kit apply workers poll `instrumentManager_slotQuiet()` (`presetManager.c:2218`, `:2380`) | fade out, then soft start |
| `presetManager.c:2811` → `instrumentManager_resetRuntimeSlot()` | Instrument load into the active Scene | **no**: nothing polls the quiet test on this path | cut, then soft start (today: cut, then silence) |
| `InstrumentManager.c:2417` | boot | — | no change (the transport is stopped at boot) |

- **Mute:** a mute does not touch the Katran's run state (no reference in `KatranVoice.c`), so
  a mute and unmute is out of scope.
- **Host law KA-SOFT:** the Katran host module stubs `seq_isRunning()`. The law sets it to 1,
  calls `Katran_initVoice()`, renders one block and checks `armed == 1`.

### 2.2 K2 — pitch slew `slw`

**[R3]** Built with the 512 B step table (`katSlewStep[]`), §R3.2.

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

**[R2] Detail:**
- **Where the slew acts:** in `kat_oscControl()` (`:751`, noinline). `base` (`:795`) feeds
  both `fA = alk_exp2f(base)` and `log2B = base + offset`. Slewing `base` into a stored
  `pitchCur` therefore moves both oscillators, and Osc 2 keeps its offset.
  `kat_delayControl()`'s `toff` reads only `bCoarse` / `bFine` (`:1009–1011`), as stated.
- **The first note lands:** a one-byte flag, cleared by `Katran_initVoice()`, as the Colloid's
  `pitchJump` (`ColloidVoice.c:1539`). That makes RAM +6 B before padding.
- **[R2 fix] Table or per-block computation.** The Colloid computes the step per block:
  `COL_SLEW_STEP_MAX × alk_exp2f(−COL_SLEW_OCT × (slw − 1) / 126)` (`:1502`).
  - The cost is one `alk_exp2f()` (the Katran already calls it 17 times), ≈ +0.5 a sample.
  - Flash is now the binding limit (§8), so the recommendation is the per-block form (0 B
    of table), paid from K5a's saving.
  - The 512 B table only if you prefer to keep the CPU (§13 Q2).
- **Rows:**
  - `KAT_PARAM_SLEW` is appended after `KAT_PARAM_B_WAVE`;
  - `KATRAN_PARAM_DESCRIPTOR_COUNT` 58 → 59 (60 with K5b);
  - the assert `KAT_PARAM_COUNT <= KATRAN_PARAM_FX_FIRST` (60, `KatranParameters.c:170`)
    still holds at exactly 60.
- **Part B's rows:** `KatranParameters.c:95–103` and `KatranParameters.h` reserve 58..59
  for **Part B's two rows** (per-core coupling, not built). K2 + K5b use both (§13 Q3).
- **`init.kat`:** `make_init_kat.py --check` (run by `make -C tools/dsp_test special_tags`,
  `Makefile:1423`) fails unless every table key has an `INIT` value and the committed
  `SD_CARD/Instrument/Katran/init.kat` matches. So K2 and K5b each:
  - add their key to `INIT` (0);
  - regenerate `init.kat`, which you then copy to `SD_CARD_WT`.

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

**[R2] Every line, from `git grep -n -i torc` outside `knowledge_files/drafts/`:**

| File | Lines |
|---|---|
| `KatranParameters.c` | 219, 220, 221, 290, 311 |
| `KatranVoice.c` | 142, 150, 1787 |
| `KatranVoice.h` | 5, 6, 14, 167, 176, 329 |
| `KatranTables.h` | 14 |
| `MenuLabels.c` | 140 (comment), 142 (the label) |
| `menu.h` | 229, 232, 241, 321 |
| `tools/katran/make_block_diagram.py` | 195, 202, 379, 387, 410, 411, 416, 465 |
| `tools/katran/make_block_diagram_p2.py` | 5, 146, 148, 152, 154, 345 |
| `tools/katran/gen_kat_tables.py` | 100 |
| `tools/dsp_test/modules/katran.c` | 1411 |
| `tools/dsp_test/Makefile` | 2176 |

- **Label width:** `"Distortn"` is 8 characters plus the terminator, so it fits `catNames[][9]`.
- **Credit line:** `make_block_diagram.py:379` names the source patch ("AIRA Modular,
  TORCIDO_Noise_Synth"). Your "ANY reference" covers it, so the credit names the maker and
  "noise synth patch" only.
- **The diagrams:** the scripts write `katran_block_diagram*.svg` to the repository root. The
  committed copies are in `knowledge_files/drafts/done/drone_notes/` (inside drafts: exempt).
- **These documents:** this plan and the coming schedule are not in `drafts/` either, and
  they name the old word. The grep gate (§9 step 1) excludes `S108_P1_*.md`, or you say
  otherwise (§13 Q4).

### 2.4 K4 — SRR beside ring and FM

**[R3]** Core A ≈ +1, core B +0.5 (32-bit wrap read, `blkB` at offset 452); hold starts
at the block's read position on entry; no Osc 2 floor (§R3.4).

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

**[R2] Detail:**
- **The wrap bit:** confirmed: `out[n] = (s & ~1) | wrap` at `KatranOsc.c:142, 182, 216, 254`.
  The guard already masks it off for Osc 2 (`kat_guardUpdate()`, `c == 2`).
- **Core B at ≈ 0:** core B reads `blkB[2n]` and `blkB[2n + 1]`, two adjacent `int16_t`.
  - One aligned 32-bit load and a test against `0x00010001` gives their OR in the same
    count as the FM read's one load.
  - This needs `blkB` 4-byte aligned; the schedule checks the member's offset.
  - Then core B is ≈ 0 too (+0.5 remains the bound if not).
- **`kat_ringControl()` (`:947`):** the SRR cases set `pmQ[c] = 0` and keep `bOut[c] = b` (the
  ring kept, D3).
  - `kat_delayControl()` moves the time clamp by `pmQ` only (`:1013–1014`, `:1030`), so an
    SRR core keeps the full time range with no change there.
- **Wrapper choice:** next to the drive wrapper choice (`KatranVoice.c:2016–2018`): per core,
  `kat_delayReadA` / `kat_delayReadAS` and `…B` / `…BS`.
- **Names:**
  - `katRingModeNames[0]` (the count) `{4}` → `{7}` (`MenuText.h:462`);
  - the assert message at `menu.c:14012–14013`;
  - the tag comment at `MenuText.h:443`.
- **Held reads:** a held read ages by one sample a sample. It is overwritten once T + hold
  > 2,048. Core B's ring is 2,048 half-rate samples, so its limit is twice as long in time.

### 2.5 K5 — more comb in the loop

**[R3]** K5a measures −7. K5b is built as a signed ring-write gain (`grQ`), not as signs on
`fb` and `mk`; K5c is not scheduled (§R3.4).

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

**[R2] The loop as built:** two returns into the ring, not one.
- **The ring write** (`kat_coreBody()`, `:1277`): `ring[w] = gr (sL + xfbS·Do + fb·D)`, where:
  - `sL` is the band's output of `xin = t1 + t2`, with `xb = mk·xin + r·sL` (`:1271`);
  - `t1 = tw1·tube(D) + tw0·D` (Distortion ch 1, `:1268`);
  - `t2` is the exciter.
- **So D returns twice:** directly (`fb·D`) and through the shaper and the band (`sL`, at
  unity into the ring).
- **The output:** `o = t1 (o0 + o1 B)` is also made from D.

**[R2] K5a detail:**
- **What changes:** `kat_delayBody()` drops `dryBase`, the `dr` load and `(y + dr) >> 1`
  (`:1118`, `:1130`, `:1132`). `out[n] = y` (an interpolation of two `int16_t`, so in range).
  `KAT_TAP_DRY` / `KAT_TAP_DRY_H` (`KatranVoice.h:55`, `:74`) go.
- **Cost:** of the 21 instructions per delay iteration, the dry tap is ≈ 4–5 (index add,
  mask, `ldrsh`, add, shift).
  - core A −4 … −5 a sample;
  - core B −2 … −2.5;
  - **−6 … −7.5 in all** (rev. 1's −4 … −6 was conservative).
- **Level:**
  - D was the mean of two taps 0.73 ms apart. Content correlated over that span (the lows)
    keeps its level; uncorrelated highs rise up to +3 dB in D, in both returns and in the
    output.
  - At the `tim` comb's peaks, the direct return is now fully coherent (fb, not two
    half-weight taps out of step).
  - Re-measure with the s105 level check (`baselines/s105/level.txt`) and record it.

**[R2 fix] K5b needs two signs.**
- **Why:** inverting `fb` alone inverts only the direct return. The band return `sL` keeps
  its sign, so the two partly cancel instead of forming the odd-harmonic comb.
- **For a whole negative loop:** negate both `fb` and the band's input gain `mk`
  (`bd->mk`, set once a block in `kat_bandControl()`, `:247`, `:262`).
  - The band is linear in `xb`, so `sL` changes sign with it.
  - The exciter `t2` shares `mk`; its polarity is inaudible.
  - The cross-feedback keeps its sign: with both cores inverted, an A → B → A round trip is
    positive either way.
- **Cost:** two signs a block, 0 a sample.
- **Clamps:** `fbT`'s clamps (≥ 0, ≤ `KAT_FB_CLAMP` 0.95, `fbT + xfb ≤ 1.1`, `:1900–1906`)
  act on the magnitude before the sign.
- **At the switch:**
  - `fb` ramps through 0 over one block;
  - `mk` steps at once, so a change while sounding is a block-edge step. That is acceptable
    for a selector; §13 Q6 asks whether `pol` is automatable.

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

**[R2] Totals with the revised figures:**
- **Recommended (K2 per block):** K5a −6 … −7.5, K2 +0.5, K4 core A ≈ 0, core B 0 … +0.5,
  control +0.1. That gives **≈ 372.5 – 375.5**.
- **With the K2 table:** 0.2 lower.
- **Either way:** about 5 a sample stays free under the 380 gate, which §13 Q3's Part B could
  later use.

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

**[R2] Detail:**
- **Today's mod page** (`DrumParameters.c:425`) is `dec slp amt SKIP | dst amt vel --`. The fm
  page (`:426`) is `amt frq wav mod`.
- **Short labels:** `pitch_envelope_amount` (`:273`), `osc2_mod_amount` (`:256`) and
  `velo_mod_amount` (`:305`) all use `SHORT_FM_AMNT` ("amt").
  - The relabel gives the first two new short ids, `SHORT_PIT` and `SHORT_FM`.
  - They are appended to the `menu.h` short enum and to `shortNames[]`, index-aligned
    (`MenuLabels.c:8`).
  - `velo_mod_amount` keeps "amt".
- **Long labels:**
  - row 44 reuses `LONG_ENV_MOD` ("Env Mod", `MenuLabels.c:193`), so no new long label is
    needed ("EnvAmnt" would be one);
  - row 43 uses `LONG_AMOUNT` and `CAT_FM`;
  - `osc2_mod_amount` keeps `CAT_FM` / `LONG_AMOUNT`, so on the mod page its
    single-parameter view reads "FM Amount".
- **Tags:** neither key matches a `check_special_tags.py` rule. `osc2_` only tags
  pitch / type / run keys; `filter_env_amount` is not in the `simple` map. Both are plain
  `ROW` with `TYPE_FLT`, like `osc2_mod_amount`: no special-writer tag.
- **Library files:** the Drum has no generated init file. The library `.drm` files lack both
  keys and load 0.
- **Modulation targets:** both rows are LFO / velocity targets (`FLAGS_IMAGE`). The target
  lists show the new short names (`fm`, `pit`, `amt`, `env`).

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

**[R2] How bit-identity is kept:**
- **snc / rng:**
  - Today: `Drum_modEnvDepth() = amt × osc.fmMod = amt × (amt × env)` (`:595` over `:509`).
  - New: `amt × osc.fmMod + c²`, with c² formed once a block.
  - Adding `+0.0f` to a non-negative float is exact, so these two modes need **no select**.
- **Association:** keep the product's association (`amt × (amt × env)`). `(amt × amt) × env`
  rounds differently and would break DR-ZERO.
- **fm** (`:765`, `:812–860`):
  - the select picks the modulator gain (`amt`, or 1 when c > 0) and the carrier depth
    (`amt × env`, or `amt × (amt × env) + c²`);
  - the depth ramp's `lastFmDepth` stores the depth actually used, so a change of c across
    blocks ramps from the depth last applied;
  - the stock carrier's ratio `lastFmDepth / newDepth` and its `> 0.0001` test keep working
    (with c > 0 the depth is never 0).
- **mix** (`:687`, `:691`, `:693`): the modulator gain and `1 − gain` both take
  `min(1, amt + c)`. Two uses, one stored value; nothing stays live across the renders.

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

**[R2 fix] The clamp as written is not bit-identical at cutoff 127.**
- **Why:**
  - `filter.f` reaches 0.45: `SVF_directSetFilterValue()` / `SVF_setFrequencyTarget()` store
    `val × 0.45` with `val` up to 1 (`ResonantFilter.c:176`, `:193`);
  - so at `filter_freq` 127 and `a` = 0, `min(f, 0.4498)` gives 0.4498, not 0.45. `g`
    changes and so does the sound.
- **Fix:** clamp the addition only.

  `fe = f + min(a × 0.45 × env, max(0, 0.4498 − f))`

  - At `a` = 0, or with f ≥ 0.4498, the addition is `+0.0f`: exact.
  - Cost: +1 a block (a subtract and a max), still ≈ +0.2 a sample.
- **Stability:** the ZDF's rule reads `filter->f`, the knob (`R = 1` at f ≥ 0.4499,
  `ResonantFilter.c:307`). Keeping `fe` below 0.4499 keeps `R = q` inside the range the rule
  already allows. That is the reason for the clamp.
- **[R2] The coefficient call:**
  - `SVF_recalcFreq()` and `SVF_recalcFreqSlew()` are ITCM (`INITCM_EFFECT`, `:108`, `:135`)
    and read `filter->f`.
  - The Drum case calls a new flash function that takes `fe` and runs the same two forms
    (`fastTan`, and the 0.28 slew in `fre` / `itp`).
  - The existing ITCM attributes are not edited (binding).
  - One call a block per Drum slot: the flash fetch is a per-block cost.
  - `USE_SHAPER_NONLINEARITY` is 0 (`ResonantFilter.h:57`), so there is no shaper refresh to
    copy.
- **[R2] fre / itp:** there the envelope's sweep passes through the 0.28-a-block slew
  (≈ 3.5-block time constant, ≈ 2.5 ms). A very short mod decay is softened; `rst` follows
  per block.

### 3.4 Drum total and its funding

**[R3]** The candidate saving is the fm branch's per-block VDIV (§R3.5).

D2 + D3 ≈ **+0.35 a sample** of control on every Drum path, against a "no increase" rule.
No equal saving in the Drum's control path is identified yet (D6):
- **(a) recommended:** the schedule's deep dive measures the Drum's control
  (`tools/alkaline/control_cost.py`) and looks for ≥ 0.35 in it. If none is found, the step
  stops and comes back to you.
- **(b):** fund it from K5a's Katran saving. That only holds under a system-wide budget
  rule, not the per-engine one in force.
- **(c):** accept a Drum budget equal to its Basic share (19,620 cycles a block). The
  dearest Drum is far below it, but that rule is not in force today.

**[R2] Proving DR-ZERO needs a new host module.**
- **What exists:** no host module renders `DrumVoice.c`. `modules/im_trigger.c` stubs
  `DrumVoice` as `{ int unused; }`; `modules/oscillator.c` covers only the typed FM ramp it
  calls.
- **What is needed:** a `tools/dsp_test/modules/drum.c` that extracts `DrumVoice.c` the way
  the other modules extract their engines. It also needs its dependencies:
  - oscillator, `DecayEg` / `SnapEg`, `ResonantFilter`;
  - `voiceFold`, `voiceSpace` and the transient.
- **Size:** a new harness, not a law in an existing one. The schedule sizes it, or the proof
  moves to an on-device A/B capture (§13 Q7).
- **LTO:** `DrumVoice.c` and `InstrumentManager.c` are in the LTO unit, so step 3 diffs the
  inlined set as well as the loop lengths.

---

## 4. Spc spatializer (Drum, Snare, Cymbal, HiHat)

`voiceSpace.c` is one loop shared by all four engines (`voiceSpace_process()`,
`voiceSpace_processMix()`), so both changes reach all four (D7).

### 4.1 S1 — bipolar tone

**[R3]** Built through Q5 (b): a new `spc_tone` row per engine, seeded 63, with a 30 Hz ..
3 kHz high-pass table (§R3.6). The `srt` byte is `srt` again in every chain.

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

**[R2 fix] The default cannot become 63.**
- **Why:** `spt` has no byte of its own. It is the `instrument_decimation` cell
  (`INSTRUMENT_BIND_SLOT_DECIMATION`, `InstrumentManager.c:6392–6404`). One write sets both
  `mixer_decimation_rate[slot]` (`srt` under T+D / WFd) and `sp->tone`.
- **What the stored value means:** 127 = no rate reduction. **210** of the library's Drum
  files store `instrument_decimation=127`, and a handful store other values. The reset value
  (`instrumentManager_resetSlot()`, the `-init-` Instrument) is 0.
- **`voiceSpace_init()`'s 127** (`voiceSpace.c:210`) is overwritten by the bound byte, so it
  sets nothing.
- **Two consequences:**
  - a reset value of 63 would make every new T+D / WFd voice reduce its sample rate;
  - under the revision-1 law, any library Drum switched to Spc starts at **full high-pass**.

  This is a design question, not a detail (§13 Q5). S1 stays blocked until it is answered.

**[R2] Detail:**
- **Display:** the override exists. `menu_formatSpaceValue3()` (`menu.c`, beside
  `menu_spaceRole()` `:13646`) already rewrites `spr` and `fbk`. S1 adds a
  `MENU_SPC_TONE` case printing `value − 63`. The clamp and automation maximum stay 0..127.
- **Registers:** today the loop holds `fbslv` (`fb | slv`) and `fbK`. S1 needs `α·fb` and
  `β·fb` together, plus `slv`. Packing `(α·fb | β·fb)` and `(fbK | slv)` keeps two pair
  registers, as today. The outputs then read `slv` with `SMULWT` from the second pair.
- **Feedback polarity:** the Spc feedback is already bipolar (`fbk` PM63, ±0.97, `vs_block()`).
  The negative (odd-harmonic) comb exists today; S2 makes both polarities cleaner.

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
- **[R2] With S1:** the HP side needs the unfiltered input `m` in the loop. After S2, `m` is
  `tl` alone. The `tl << 1` operand already formed for the L output can feed the extra
  `SMLAWB`, so the S1 + S2 net 0 is plausible. The step-4 gate measures it.

---

## 5. Arp — Step Multiple automatable, velocity pattern not

**[R3]** With Q8 (b): `seed_ignore[]` in the type row and one `gen_buildSeed()` (§R3.7).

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

**[R2] Detail:**
- **The seed:**
  - The live arp's seed hashes the whole lane-4 byte (`gen_arpLiveNote()`:
    `lane[4] << 20`). The build's `ctx->seed` is the engine's form over the lanes.
  - After the swap, `mul` is part of the seed: changing it, or automating it, reorders `rnd`
    and `shf`.
  - `vel` leaves the seed: changing it no longer reorders them.
  - Neither is wrong, but it is audible. §13 Q8 asks whether `mul` should be masked out of
    the seed.
- **Live arp:** `MidiNoteModes.c` republishes the mailbox on every main-loop pass while an arp
  is held (`:960–990`) through `seq_liveArpSet()` (`sequencer.c:7944`). That already applies
  a changed multiple "from the next note", and the step event clamps a leftover phase. Lane
  automation of `mul` therefore reaches the live arp within one pass, with no new mechanism.
- **Pattern arp:**
  - A per-step automated `mul` changes the effective lane each step. `gen_service()`
    (`GeneratorEngine.c:840`) requests a rebuild, one track per 500 Hz pass, inside the
    300 µs budget, at the same rate as `oct` / `dir` automation.
  - A rebuild re-lays every window from its input step with the new multiple, so a window
    that is playing can drop or repeat a note at the change (§13 Q8).
- **Field width:** the aux field is 4 bits (`GEN_AUX_MASK` `0x78`). `vel` has exactly 16
  values, so it fits with no spare value for a later pattern.
- **Morph:** `mul` gets `GEN_FIELD_ORDERED`. `vel` in aux is never Morphed (it switched at
  50 % before).
- **Host tests:** GA-21 and GA-22 (`ARPEGGIATOR_GENERATOR.md` §10) change with the readers.

---

## 6. Advanced Colloid / Alkaline FX

### 6.1 The frame (unchanged)

**[R3]** Every new type claims one unit; the Colloid `cmb` is half rate; tails per type
(§R3.7).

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

**[R2] Detail:**
- **The voice unit** is `FXBUF_VOICE_UNIT_SAMPLES` 2,208 samples (4,416 B,
  `FxBuffer.h:106`). The chorus lays it out as:
  - ring L 1,024 (+1 mirror) at 0;
  - ring R at `BBD_RING_R_OFS` 1,032;
  - state at `BBD_STATE_OFS` 2,064 (288 B).
- **The type change does not clear the unit today.** `instrumentManager_chorusBind()`
  (`InstrumentManager.c:5558`) calls `bbdChorus_init()` only when the unit pointer changes
  (`u != *unit`): off → on, or a new claim.
  - A change between two "on" types (`chr` → `fld`) keeps the unit and its stale state.
  - The writer (`instrumentManager_writeFxType()`, `:5599`) must run the incoming type's
    init on every type change, dispatched by `fx`.
- **Not automatable:** `fx_type` is `ROW_SELECT_FIXED_SPECIAL` on both types
  (`ColloidParameters.c:417`, `AlkalineParameters.c:325`), so a type change is always a
  foreground write.
- **Placement:** the new loops go in a new `-fno-lto` object beside `BbdChorus.c`. That keeps
  them out of the LTO partition.
- **The Alkaline is in the LTO unit:** `AlkalineVoice.c` has no `-fno-lto` rule. Its dispatch
  change gets the inlined-set diff at step 6, as the Drum's at step 3.
- **The assert:** `fxTypeNames` is asserted against `ADV_FX_COUNT` at `menu.c:14015`
  (rev. 1 said `MenuText.h:416`).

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
- **[R2 fix] `cmb` rings:** two rings of ≈ 1,100 samples (2,200) plus the comb's state do
  not fit the 2,208-sample unit. Use the chorus's layout instead: two 1,024-sample rings
  (power of two, the one-AND wrap), state at 2,064. The lowest note follows:

  | Form | Lowest note |
  |---|---|
  | stereo at full rate | ≈ 43 Hz (1,024 samples) |
  | stereo at half rate, as the chorus's wet (`BBD_COL_HALF_RATE`) | ≈ 21.5 Hz, about half the loop cost; the damping removes most of what is above the half rate's 11 kHz anyway |
  | the mid form (one 2,048 ring) | ≈ 21.5 Hz at full rate |

  §13 Q10 asks about half rate.
- **[R2] Half rate generally:** the chorus already runs its wet at half rate on both engines.
  `phs` and `oct` can do the same for the same saving if a type misses its gate.
- **[R2] Pitch source:** `cmb` (and `oct`'s tracking, if any) needs the note. The Alkaline
  plays one. The Colloid may play paraphonic intervals (`MidiNoteModes.c`, its own channel),
  so its comb needs a defined note: the root `base`, before the intervals (§13 Q10).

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

**[R3]** The figures are replaced by §R3.8 (Katran +28 B, Drum +20 B).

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

**[R3]** Superseded by §R3.2: headroom is 59,492 B after S108 P0, so D13, Q1 and Q2 are
closed and K2 keeps its table.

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

**[R2 fix] (b) cannot keep 16 KiB.**
- **The numbers:**
  - headroom is 18,024 B, so the warning trips after **1,640 B** of growth;
  - K2–K5, D1–D3, S1–S2 and A1 alone are ≈ 1.5 KB, or ≈ 1.0 KB with K2 per block (§2.2);
  - any single F1 type (≥ 1 KB with its glue and labels) then crosses the warning;
  - `fld` + `cmb` ≈ 3 KB leaves ≈ 13.5 KB.
- **The real choices for F1:** (a) accept a headroom under 16 KiB, or (c) savings first.
- **The rest of S108:** this is not the only S108 plan spending the same headroom (§13 Q1).

  | Draft (repository root) | Its flash estimate | Headroom it quotes |
  |---|---|---|
  | `DRAFT_GENERATORS_EXPANSION.md` | ≈ 10–11 KB | 21,884 B (S106) |
  | `DRAFT_POLYPHONIC_MODE.md` | 5–8 KB | 21,884 B (S106) |
  | this plan | ≈ 7.4 KB | — |

  With this plan the total is ≈ 22–26 KB. That is past the 753,664 B application region
  itself, not just under the warning.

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

**[R2] Additions to the gates:**

| Step | Added gate or work |
|---|---|
| 0 | The Spc loops have no baseline file. Record `voiceSpace_process` / `voiceSpace_processMix` with `elf_loopdump.py` (and `elf_looppath.py`). Record the Katran level (`baselines/s105/level.txt` method) for the K5a comparison. Record `link_budget.py` (arguments: `arm-none-eabi-nm build/lxr02.elf`). |
| 1 | K3: `git grep -n -i torc -- ':!knowledge_files' ':!*.img' ':!S108_P1_*.md'` is empty after the host build regenerates `tools/dsp_test/build/` (and `make img` rebuilds `build/LXRV2_lxr02.img`). The card copy `SD_CARD_WT/LXRV2_lxr02.img` is yours. |
| 2 | `make -C tools/dsp_test special_tags` passes (`make_init_kat.py --check`, with `kat_slew` / `kat_polarity` in `INIT` and `init.kat` regenerated). KA-POL: from a fresh init (band states 0), with one impulse placed in the ring, the exciter off and `xfb` 0 (`spr` ≥ 63), the first block written to the ring under `pol` − is exactly the negation of the block under `pol` +. That shows both returns are flipped (§2.5). KA-SRR also checks core B's 32-bit wrap read against the two 16-bit reads. |
| 3 | DR-ZERO runs in the new `modules/drum.c` (§3.4), or the step stops for §13 Q7. DR-CLAMP: `filter_freq` 127 with `filter_env_amount` 0 gives the step-0 `g` exactly (§3.3). The inlined-set diff for `DrumVoice.c` / `InstrumentManager.c`. |
| 4 | Blocked until §13 Q5 is answered. |
| 5 | GEN-SEED: the documented seed behaviour (§13 Q8). |
| 6 | ADV-SWITCH: `chr` → each new type → `chr` with a signal running leaves no state from the previous type (§6.1). Each type's flash measured on its own against the §13 Q1 allocation. The inlined-set diff for `AlkalineVoice.c`. |
| 8 | An Instrument load of a Katran over a running Katran: cut, then soft start (§2.1). Whether that is acceptable is §13 Q9. |

---

## 10. Decisions

**[R3] Answered 2026-12-05: every decision as recommended.** §R3.3 records how each is
built, with the changes revision 3 made (D2 table, D4 K5b form and K5c not scheduled, D7 via
Q5 (b), D13 closed).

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

**[R2] Decisions the corrections change:**

| # | Change | Revised recommendation |
|---|---|---|
| D2 | K2's step: the 512 B table or `alk_exp2f()` per block (≈ +0.5 a sample) | per block (flash is the tighter limit) |
| D4 | K5b negates `fb` **and** the band's `mk` (§2.5), not `fb` alone | yes, with both signs |
| D7 | "the init `spt` becomes 63" cannot be done: the byte is `srt`'s (§4.1) | S2 yes; S1 waits for §13 Q5 |
| D11 | the `cmb` rings are 2 × 1,024 (≈ 43 Hz full rate, ≈ 21.5 Hz half rate), not ≈ 1,100 | as §6.2 R2 |
| D13 | (b) cannot keep ≥ 16 KiB (§8) | (a) or (c), after §13 Q1 |
| D14 | Katran ≈ +15 B with K2's landing flag | approve |

---

## 11. Statements this work makes out of date (for you)

**[R3]** The full, revised list is `S109_P1_IMPLEMENTATION.md` §9. Added by revision 3:
the Spc tone's own row and seed (the `srt` byte is `srt` only), the mix page under Spc, the
per-row reset table, the Katran `pol` row's form, `gen_type_desc_t.seed_ignore`, and the
Advanced FX type table.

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
- **[R2]** `KATRAN_MODULE_REFERENCE.md` §8: "58..59 free (Part B's two rows)" (also stated
  in `KatranParameters.c` / `.h`, which the schedule edits);
  `ARPEGGIATOR_GENERATOR.md` §9 (Morph: "the aux field is never Morphed"; `mul` now is),
  §10 (GA-21, GA-22); `MEMORY.md` Flash headroom bullet (S106 figure; S107 already moved
  it to 18,024 B).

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
    names' count against `ADV_FX_COUNT` (**[R2 fix]** `menu.c:14015`; the table itself is
    `MenuText.h:428`);
  - the Basic Colloid / Alkaline seed tables (`colloid_fx_seed[]`, `alkaline_fx_seed[]`,
    S107 P2) keep `fx_type` `off`.

---

## 13. Follow-up architectural questions [R2]

**[R3] Answered 2026-12-05: every question as recommended** (§R3.3). Q1, Q2 closed by
S108's flash (§R3.2); Q12 moot.

These questions came out of the verification pass. Each one changes a structure, a standing
rule or a shared resource, not just a value. Each lists the options, a recommendation, and
which step it blocks.

### Q1. Flash across the three S108 plans (blocks step 6 and the schedule's order)

- **The problem:** three S108 plans spend the same 18,024 B of flash headroom:
  - this plan ≈ 7.4 KB (F1 ≈ 5.9 of it);
  - `DRAFT_GENERATORS_EXPANSION.md` ≈ 10–11 KB;
  - `DRAFT_POLYPHONIC_MODE.md` 5–8 KB.

  Both drafts still quote the S106 figure (21,884 B). Together they need ≈ 22–26 KB, which is
  more than the application region holds. The 16 KiB warning leaves 1,640 B today.
- **Options:**
  - **(a)** a flash-savings package first, in the manner of S101 F1–F4 (cards, merged tables,
    cold code at `-Os`), sized to the S108 total;
  - **(b)** an S108 flash allocation: each plan gets a budget, and the rest waits;
  - **(c)** formally lower the warning floor (e.g. 8 KiB) for the rest of the project.
- **Recommendation:** (b) now, with this plan's non-F1 items (≈ 1.0 KB with K2 per block)
  first. F1 waits for (a).
- **Blocks:** F1 and the order of the S108 schedules.

### Q2. A standing rule for flash against CPU (blocks K2's form)

- **The problem:** K2 can spend 512 B of flash (a table) or ≈ 0.5 a sample (an `alk_exp2f()` a
  block). Both limits now bind, so the same trade will come up again in this plan and the
  others.
- **Options:**
  - **(a)** decide case by case;
  - **(b)** a rule: while flash headroom is under 16 KiB, a per-block computation of ≤ 1 a
    sample is preferred to a table of ≥ 256 B, if the engine's CPU gate still holds.
- **Recommendation:** (b).

### Q3. Katran rows 58–59 were reserved for Part B (blocks K2 / K5b's indices)

- **The problem:** `KatranParameters.c` / `.h` reserve 58..59 for Part B's two rows (per-core
  coupling, not built because the CPU was spent). 60..63 are reserved for the insert effect.
  K2 (`slw`) and K5b (`pol`) take 58 and 59, so the 64-row image is then full.
- **Options:**
  - **(a)** take 58–59, and retire Part B as it was designed. A later coupling feature would
    use the insert-effect rows, or replace rows;
  - **(b)** fold `pol` into an existing row: e.g. `r/f`'s values carry the sign. That doubles
    7 → 14 values, mixes two ideas in one selector, and is not recommended;
  - **(c)** decide now that the Katran never gets the insert effect, which frees 60–63.
- **Recommendation:** (a).
  - K5a frees ≈ 5 a sample, which Part B lacked.
  - If coupling returns, its rows come from (c) at that time.

### Q4. Scope of "no 'torcido' anywhere" (blocks step 1's grep gate)

- **The problem:** the word stays in `knowledge_files/` (yours, §11), in this plan, in the coming
  schedule and in the S108 session log. None of those is in `drafts/`.
- **Options:**
  - **(a)** the gate covers source, tools and generated files only;
  - **(b)** the S108 documents also avoid the word (they write "the old name").
- **Recommendation:** (b) from the schedule on. This plan keeps its history.

### Q5. Where the Spc bipolar tone lives (blocks S1)

- **The problem:**
  - `spt` is the `instrument_decimation` byte (`srt` under T+D / WFd), whose library value is
    127 (210 Drum files) and whose reset value is 0;
  - a centred bipolar knob needs its flat point at 63, and neither existing default is 63;
  - file loads stage through `instrumentManager_resetSlot()` (`filesystem.c:33579`), so a
    missing key takes the row's reset value. That is 0, except the S107 P2 family seed
    (`instrumentManager_seedFamilyRows()`).
- **Options:**
  - **(a)** keep the shared byte with flat at 63. Every library Drum switched to Spc starts at
    the HP end, and a reset Drum (byte 0) at the LP end. Soften both ends so neither is
    unusable (HP end ≈ 300 Hz, LP end ≈ 1 kHz).
  - **(b)** a new `spc_tone` row in each Spc engine (Drum, Snare, Cymbal, HiHat), PM63,
    **seeded 63** by generalising the S107 P2 seed into a per-row reset value.
    - A missing key then loads 63 = flat. The mix-page cell shows it under Spc and hides it
      under T+D / WFd (cell-inactive).
    - Cost: four table rows, a small seed table per engine (flash), one `resetSlot()`
      change.
  - **(c)** keep `spt` unipolar (today's LP) and do S2 only.
- **Recommendation:** (b).
  - It answers the request without changing old patches.
  - The per-row seed is also the general answer to "every new row's 0 must be today's
    sound", which constrains every future bipolar row (see Q11).
- **Blocks:** S1, and D7's patch statement.

### Q6. Is K5b's `pol` automatable? (blocks K5b's row macro)

- **The problem:** a sign change steps `mk` at the block edge (§2.5). Automated per step, that
  is a click generator; as a fixed selector it is a patch choice.
- **Options:**
  - **(a)** `ROW_SELECT_ONOFF` (automatable, like `r/f`);
  - **(b)** a fixed selector (like `fx_type`, `chn`).
- **Recommendation:** (a), with `mk` ramped through 0 over one block like `fb`. That costs
  one more per-block ramp value in `kat_bandControl()`, 0 a sample.

### Q7. A Drum host harness (blocks DR-ZERO, step 3)

- **The problem:** no host module renders `DrumVoice.c`, so the "sound is the same at 0"
  requirement has no host proof.
- **Options:**
  - **(a)** build `tools/dsp_test/modules/drum.c` (extracted engine plus its dependencies). It
    is reusable for every later Drum change;
  - **(b)** an on-device A/B capture (both builds, the same Scene, compare recordings): weaker,
    and it does not catch rounding.
- **Recommendation:** (a), sized in the schedule as its own step before D2 / D3.

### Q8. The generator seed and a mid-window Step Multiple change (blocks A1's laws)

- **The problem:**
  - the build and live seeds hash whole lane bytes. Moving `mul` into lane 4 makes a `mul`
    change reshuffle `rnd` / `shf`, and `vel` stops doing so;
  - a rebuild with a new `mul` re-lays every window, so a window in progress can drop or
    repeat a note.
- **Options:**
  - **(a)** accept both;
  - **(b)** a per-type seed mask as type data: a `gen_type_desc_t` field naming the lane bits
    the seed ignores, applied by the engine without a type branch (the S106 rule). The arp
    masks `mul`. Keep the window re-lay.
  - **(c)** (b), plus the build keeps the multiple of a window already started (more
    engine state).
- **Recommendation:** (b). (c) only if the device test shows audible drops.

### Q9. Instrument loads and the Katran fade (step 8)

- **The problem:** an Instrument load commits without the Q9 fade, so a running Katran is
  cut. With K1 it then soft starts.
- **Options:**
  - **(a)** accept the cut;
  - **(b)** route Instrument loads into the active Scene through the same quiet-poll the
    deferred Scene / Kit workers use.

  (b) is a change to the Instrument commit path (`presetManager.c:2811`), outside the
  Katran.
- **Recommendation:** (a) for this plan, and (b) only if you hear the cut as a problem.

### Q10. The Advanced FX as a type table (blocks F1's structure)

- **The problem:** with six FX types, a `switch (fxType)` would be repeated in:
  - the writer and the unit claim (`unitsWanted`);
  - both engines' control and render;
  - the quiet test;
  - the `dpt` display and the labels.
- **Proposed structure:** the generators' pattern (S106: "a type is data"). One
  `adv_fx_type_t` row per type:

  | Field | What it holds |
  |---|---|
  | `init` | the type's state set-up |
  | `units` | 0 or 1 |
  | `control` | the per-block control |
  | `renderMono` | Alkaline |
  | `renderStereo` | Colloid |
  | `tailDone` | the quiet test |
  | the three cells' labels | and their value text |

  It lives in a new `-fno-lto` object. Callers index the table by `fxType`, so a later type
  is one row and its functions.
- **Sub-questions:**
  - **units per type:** a claimed unit is taken from the bus Effect's share
    (`FxBuffer.h:47–51`). A memoryless `fld` should claim none. `phs` needs ≈ 60 B of state
    and the Colloid has 16 B of reserve, so it claims one. OK to let `units` be 0?
  - **half rate:** may any type run its wet at half rate, as the chorus does, to pass its
    gate? (`cmb` reaches ≈ 21.5 Hz in stereo that way.)
  - **the comb's note on a paraphonic Colloid:** the root `base` before the intervals?
- **Recommendation:** yes to the table, `units` 0 allowed, half rate allowed per type, and
  the root note.

### Q11. Make "0 = today's sound" a per-row seed rule (general; relates to Q5)

- **The problem:**
  - every new row must reproduce today at 0, which forces unipolar laws and awkward
    centres (Q5);
  - S107 P2 already broke the rule once, for the effect rows, with a family seed.
- **Options:**
  - **(a)** keep the rule, with the S107 seed as a one-off;
  - **(b)** generalise it: a descriptor may name a reset value (stored sparsely, flash only),
    applied by `instrumentManager_resetSlot()`, so "a missing key = the seed = today's
    sound".
- **Recommendation:** (b), introduced with Q5 (b). Rows already shipped keep 0. No migration:
  a seed only affects files that lack the key, which is the case it is for.

### Q12. K5c with K2: which pitch does the comb follow? (only if K5c is adopted)

- **The problem:** K5c adds the note's offset to `dtk`'s tracking. With K2, the oscillators
  glide but a raw-note comb would jump.
- **Options:**
  - **(a)** the raw note;
  - **(b)** the slewed pitch (`pitchCur`, available per block, 0 a sample).
- **Recommendation:** (b), so the comb glides with the oscillators.
