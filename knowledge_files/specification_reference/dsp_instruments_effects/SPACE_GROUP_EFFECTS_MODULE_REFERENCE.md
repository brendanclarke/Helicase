# Space Group Effects Module Reference

How the Space group effects (Delay, Reverb, Echo) work as firmware on the
LXR-02. This document covers the module layout, arena management,
registration, parameter tables, drain logic, slot lock, and build
integration. For the DSP design rationale and equations, see
`SPACE_GROUP_EFFECTS_MODELLING_REFERENCE.md`; for the effects bus
architecture, see `EFFECTS_MODULES_DSP_REFERENCE.md`.

- **Sessions:** S095 P1 (implementation), S095 P4 (bus tweaks), S100 P2
  (Delay/Echo rewrite: new rows, pages, laws, break builds).
- **Types:** `EFFECT_TYPE_DELAY` (2), `EFFECT_TYPE_REVERB` (3),
  `EFFECT_TYPE_ECHO` (4), all in the Space group.

---

## 1. Files

| File | Role |
|---|---|
| `Core/DSP/Effects/Space/SpaceKit.h` | Shared DSP primitives (inline), control block struct, seating/feed API declarations, constants |
| `Core/DSP/Effects/Space/SpaceKit.c` | Seating (`sk_seat`, `sk_feedBegin`, `sk_feedRead`, `sk_feedCut`), span computation, segment packing |
| `Core/DSP/Effects/Space/SpaceEffect.c` | Per-type init/process entry points: `space_initDelay`, `space_initReverb`, `space_initEcho`, `space_processDelay`, `space_processReverb`, `space_processEcho`; signal path functions (`space_lane`, `space_mono`, `space_lin2`, `space_loop`, `space_delayRun`, `space_echoTapeRun`, `space_tapeBegin`, `space_tapeEnd`, `space_bandLaw`, `space_degRms`) |
| `Core/DSP/Effects/Space/SpaceEffect.h` | Type state structs: `space_hdr_t` (424 B), `space_tapeK_t` (coefficients), `space_chan_t` (per-channel filter states incl. band-pass `s1`/`s2`, allpass `xs`), `space_pass_t` (per-block pass: delays, gains, ramps) |
| `Core/DSP/Effects/Space/SpaceParameters.c` | Shared parameter descriptor table, labels, format helpers (`space_formatValue`, `space_step`), cell-active predicates |
| `Core/DSP/Effects/Space/SpaceParameters.h` | Row enums (`SPACE_DLY_*`, `SPACE_ECH_*`, `SPACE_RVB_*`), `SPACE_ROWS_MAX`, shared index assertions |
| `Core/DSP/Effects/Space/SpaceTables.c` | `const` flash tables: delay-time curve, halfband coefficients (`SPACE_HB_C1`/`C3`/`C5`), pitch-shifter window sizes |
| `Core/DSP/Effects/EffectsManager.c/.h` | Drain logic, logical/physical type management, slot-lock API, type-change orchestration |
| `Core/DSP/Effects/FxBuffer.h/.c` | Arena share struct (`fx_share_t`), handoff record (`fxbuf_handoff_t`, 196 B), `SK_PREFIX_BYTES` constant |
| `tools/gen_space_tables.py` | Generates halfband coefficients and delay-time curve |
| `tools/dsp_test/modules/space.c` | Host-side test: laws SP8–SP20, break builds |
| `tools/dsp_test/Makefile` | Break build targets for Space |

Build: `SpaceKit.c` and `SpaceEffect.c` in `DSP_SRCS` with `-Ofast`;
`SpaceParameters.c` and `SpaceTables.c` in normal sources (`-O2`).

---

## 2. Registry

The three Space types share a single parameter descriptor and are
registered individually in the effect type table:

| Field | Delay | Reverb | Echo |
|---|---|---|---|
| Enum | `EFFECT_TYPE_DELAY` | `EFFECT_TYPE_REVERB` | `EFFECT_TYPE_ECHO` |
| ID | 2 | 3 | 4 |
| Display label | `Delay   ` | `Reverb  ` | `Echo    ` |
| Init function | `space_initDelay` | `space_initReverb` | `space_initEcho` |
| Process function | `space_processDelay` | `space_processReverb` | `space_processEcho` |
| File extension (effect save) | `.fx` | `.fx` | `.fx` |

All three types use the same parameter descriptor table in
`SpaceParameters.c`. Parameter visibility and formatting vary by type
through predicates and format helpers.

---

## 3. Arena Management

### 3.1 Arena prefix

The first 512 B of the DTCM arena (`SK_PREFIX_BYTES`) are reserved:
- Bytes 0–63: `sk_ctl_t` control block
- Bytes 64–511: type state header

The prefix is NEVER part of the ring memory. All ring addressing starts
at offset `SK_PREFIX_BYTES`.

### 3.2 Control block (`sk_ctl_t`, 64 B)

```c
typedef struct {
    uint32_t magic_owner;       // identifies the owning type
    uint32_t span_off;          // ring span start offset from share base
    uint32_t span_len;          // ring span length in bytes
    // Feed state:
    uint8_t  feeding;           // 1 while a feed is active
    uint8_t  slot_locked;       // 1 while an interpolation slot is locked
    uint8_t  feed_sides;        // number of feed sides (1 or 2)
    uint8_t  feed_bits;         // sample width: 8 or 16
    struct {
        uint32_t start, end;    // byte offsets of segment in old ring
        uint8_t  side, lane;    // which side and lane the segment serves
    } seg[4];                   // up to 4 segments
    float    gain[2];           // per-side gain (includes shift compensation)
    uint32_t pos[2];            // per-side read position (integer part)
    float    frac[2];           // per-side fractional accumulator
    int32_t  left[2];           // per-side samples remaining
    uint32_t stride;            // bytes per sample in source ring
    uint32_t wrap_off;          // wrap origin offset
    uint32_t wrap_bytes;        // wrap region length
    float    end_fade[2];       // per-side end-fade ramp (block start, end)
    uint16_t dry_uq15;          // initial dry ramp from effect_dry_uq15
} sk_ctl_t;
```

### 3.3 Type state header (424 B, Delay/Echo; S100 P2: was 392)

The remaining 448 B of the prefix hold type-specific runtime variables.
Each type casts this region to its own struct:

**Delay/Echo state** (`space_hdr_t`, 424 B after S100 P2):
- Write pointer, ring mask, L/R read fractional positions
- Per-channel filter states (`space_chan_t`): `play` (playback LP),
  `s1`/`s2` (band-pass SVF), `rec` (record LP)
- `xs` (side allpass state, replaces `rnd`)
- Tape coefficients (`space_tapeK_t`): band-pass `a1`/`a2`/`a3`/`kb`,
  `dg`/`makeup`, `bw`/`comp`, `bsc`/`bsh` (bit reduction),
  `xa` (allpass), `spr`, `dck`, wow/flutter rates and depths, `hq`
  (hold comb-tooth compensation)
- Ducking envelope, LFO phase, pitch shifter state
- The 32 B growth (392 → 424) comes from the new band-pass states and
  allpass coefficient replacing the old tone/hiss fields

**Reverb state** includes: write pointer, ring mask, 4 input allpass
states, 2 delay-line states, 2 in-loop allpass states, 2 damping filter
states, 2 pitch shifter states, halfband decimator/interpolator states
(per channel), LFO phase.

**Echo state** includes: tape write pointer, tape ring mask, tape read
fractional position (now two: d[0] long head, d[1] short head), tape
feedback filter state (one `space_chan_t`), plate write pointer, plate
allpass states, damping filter state.

### 3.4 Elastic seating

`sk_seat()` divides the arena between the Effect and voice units:
1. The Effect declares its `seat_min` (minimum ring bytes).
2. Voice units (CrumpBit sub-types) declare their minimums.
3. Remaining space is allocated to the highest-priority consumer.
4. Each consumer receives a contiguous region starting at an aligned
   boundary.

**Growth at the wrap** (SD9): ring length changes only when the write
head crosses the old end. This means existing ring content is always
valid for reads.

### 3.5 SpaceRuntime (96 B; S100 P2: was 88)

`SpaceRuntime` lives outside the arena prefix. It holds the rows
(`rows[]`), the tag, the flags, the tempo cache, the delay targets
(`d[2]`), the delay reads (`dr[2]`, S100 P2), the hold crossfade
counter (`hx`, the former padding byte — no RAM added), and the
effect share pointer. The 8 B growth (88 → 96) comes from `dr[2]`
(the per-channel delay values the reads used last block, for the `hld`
crossfade's read-delay blend).

---

## 4. EffectsManager Integration

### 4.1 Type change flow

When the user selects a new effect type:

1. EffectsManager records the outgoing type's handoff
   (`fxbuf_handoff_t`, 196 B)
2. If new type is OFF: enter drain mode (§4.2)
3. If new type is non-OFF: call `sk_feedBegin` to set up feed-through,
   then call the new type's init function
4. The init function reads the control block (populated by
   `sk_feedBegin`) to know its span and whether a feed is active

### 4.2 Drain into OFF

EffectsManager maintains two type variables:
- `logical_type`: what the user selected (OFF)
- `physical_type`: what is actually running (the old effect)

During drain:
- The old effect renders with muted input (dry ramp → 0)
- EffectsManager monitors the output via an envelope follower
- Drain ends at: output ≤ −80 dBFS, or 6 s elapsed
- At drain end: physical type → OFF, arena released

### 4.3 Slot lock

The EffectsManager exposes:
- `effects_setFeedSlotLock(1)` — lock one interpolation slot during feed
- `effects_setFeedSlotLock(0)` — release the slot when feed ends

The locked slot prevents wavetable frame blending from claiming it. Its
cost is charged to the Advanced instrument budget.

### 4.4 `effects_service()`

Runs every render block. Rescans all effect descriptors (no dirty
notifications). Processing order: Morph base → interpolate → FX lock →
Pattern overlay → LFO → clamps → `write_param` on change. This is
unchanged from the S072 architecture.

---

## 5. Parameter Table

### 5.1 Shared parameter set

All three Space types share one descriptor table in `SpaceParameters.c`.
Visibility and formatting differ by type through predicates.

### 5.2 Per-type parameter map (S100 P2)

**Delay** (12 rows, was 11):

| Index | Row | Dtype | Page | Law | Notes |
|---|---|---|---|---|---|
| 3 | `tim` | 0B127 | SEL 2 | `SPACE_LAW_TIME` | Shared index with Echo |
| 4 | `fbk` | 0B127 | SEL 2 | `SPACE_LAW_FBK` | Unity at 100; shared with Echo |
| 5 | `ton` | PM63 | SEL 2 | `SPACE_LAW_BAND` | Band-pass centre, bipolar (default stored 63); shared with Echo |
| 6 | `wid` | 0B127 | SEL 2 | `SPACE_LAW_BAND` | Band-pass width (default 127); shared with Echo |
| 7 | `xfb` | 0B127 | SEL 3 | `SPACE_LAW_XFB` | Side allpass turnover |
| 8 | `spr` | PM63 | SEL 3 | `SPACE_LAW_SPR` | Spread: shorter channel's time; shared index with Echo |
| 9 | `str` | PM63 | SEL 3 | `SPACE_LAW_NONE` | Stereo output (read per block, no law); default stored 63 |
| 10 | `wow` | 0B127 | SEL 3 | `SPACE_LAW_WOW` | Depth as pitch |
| 11 | `deg` | 0B127 | SEL 4 | `SPACE_LAW_DEG` | Drive + bandwidth + bit reduction, no noise |
| 12 | `dck` | 0B127 | SEL 4 | `SPACE_LAW_DCK` | Ducking (2 × row/127) |
| 13 | `hld` | STEPPED | SEL 4 | `SPACE_LAW_HOLD` | Hold (0/1), 50 ms crossfade |
| 14 | `rev` | STEPPED | SEL 4 | `SPACE_LAW_REV` | Reverse (0/1) |

**Reverb** (17 rows, unchanged by S100 P2):

| Index | Row | Dtype | Law | Notes |
|---|---|---|---|---|
| 3 | `pre` | 0B127 | `SPACE_LAW_PRE` | Pre-delay |
| 4 | `siz` | 0B127 | `SPACE_LAW_SIZ` | Room size |
| 5 | `dec` | 0B127 | `SPACE_LAW_DCY` | Decay time (S103 tier C: `dcy`→`dec`) |
| 6 | `dif` | 0B127 | `SPACE_LAW_DIF` | Input diffusion |
| 7 | `lsh` | 0B127 | `SPACE_LAW_LSH` | Low shelf gain |
| 8 | `lsf` | 0B127 | `SPACE_LAW_LSF` | Low shelf frequency |
| 9 | `hsh` | 0B127 | `SPACE_LAW_HSH` | High shelf gain |
| 10 | `hsf` | 0B127 | `SPACE_LAW_HSF` | High shelf frequency |
| 11 | `mod` | 0B127 | `SPACE_LAW_MOD` | Modulation depth |
| 12 | `wid` | 0B127 | `SPACE_LAW_WID` | Output width (M/S) |
| 13 | `frz` | STEPPED | `SPACE_LAW_FRZ` | Freeze 0/1/2 |
| 14 | `shm` | 0B127 | `SPACE_LAW_SHM` | Shimmer |
| 15 | `int` | 0B127 | `SPACE_LAW_INT` | Interval |
| 16 | `dtn` | 0B127 | `SPACE_LAW_INT` | Detune |
| 17 | `env` | 0B127 | `SPACE_LAW_ENV` | Envelope |
| 18 | `dck` | 0B127 | `SPACE_LAW_DCK` | Ducking (2 × row/127, S100 P2) |
| 19 | `ton` | 0B127 | `SPACE_LAW_RTONE` | Pre-filter tone |

**Echo** (15 rows, was 13):

| Index | Row | Dtype | Page | Law | Notes |
|---|---|---|---|---|---|
| 3 | `tim` | 0B127 | SEL 2 | `SPACE_LAW_TIME` | Shared index with Delay |
| 4 | `fbk` | 0B127 | SEL 2 | `SPACE_LAW_FBK` | Unity at 100; shared with Delay |
| 5 | `ton` | PM63 | SEL 2 | `SPACE_LAW_BAND` | Band-pass centre, bipolar (default stored 63); shared with Delay |
| 6 | `wid` | 0B127 | SEL 2 | `SPACE_LAW_BAND` | Band-pass width (default 127); shared with Delay |
| 7 | `spr` | PM63 | SEL 3 | `SPACE_LAW_SPR` | Spread: second head's time; shared index with Delay |
| 8 | `str` | PM63 | SEL 3 | `SPACE_LAW_NONE` | Stereo output (read per block); default stored 63 |
| 9 | `wow` | 0B127 | SEL 3 | `SPACE_LAW_WOW` | Depth as pitch |
| 10 | `deg` | 0B127 | SEL 3 | `SPACE_LAW_DEG` | Drive + bandwidth + bit reduction, no noise |
| 11 | `dck` | 0B127 | SEL 4 | `SPACE_LAW_DCK` | Ducking (2 × row/127) |
| 12 | `e>r` | 0B127 | SEL 4 | `SPACE_LAW_E2R` | Echo-to-reverb mix |
| 13 | `bln` | 0B127 | SEL 4 | `SPACE_LAW_BLN` | Plate blend |
| 14 | `dec` | 0B127 | SEL 4 | `SPACE_LAW_DCY` | Plate decay (S103 tier C: `dcy`→`dec`) |
| 15 | `lsh` | 0B127 | SEL 5 | `SPACE_LAW_LSH` | Low shelf |
| 16 | `hsh` | 0B127 | SEL 5 | `SPACE_LAW_HSH` | High shelf |
| 17 | `rtg` | STEPPED | SEL 5 | `SPACE_LAW_RTG` | Routing 0/1/2 |

### 5.3 Shared indices and assertions

`tim`, `fbk`, `ton`, `wid`, and `spr` share the same row index (3–7)
on the Delay and Echo, enforced by `_Static_assert`. `spr` is at index 8
on the Delay (after `xfb`) and 7 on the Echo (which has no `xfb`), so
*the assert includes `spr` only where both indices match*. `str` and
`deg` differ between the types and are read by `rt->tag`.

### 5.4 New and removed keys (S100 P2)

**New keys:** `dly_width`, `dly_stereo`, `ech_width`, `ech_spread`,
`ech_stereo`.

**Removed:** `hed` (Delay head mode), replaced by `str` (stereo).
Labels renamed: `SHORT_HED` → `SHORT_STR`, `LONG_HEADS` → `LONG_STEREO`
(`menu.h`, `MenuLabels.c`).

### 5.5 FX lanes (S100 P2)

- Delay: lane 1 → `wid`; lane 11 → `str`.
- Echo: lane 11 → `str`. Its `wid` and `spr` have no lane (all 16
  lanes are in use on the Echo).
- FX lane 11 data written for the old `hed` (values 0..6) now sets
  `str` stored 0..6 (page −63..−57, nearly mono).

### 5.6 P4 changes (S095)

- **Mix removed** (T1): parameter enum indices shifted down by one.
  `SpaceRuntime.mix` → `.wet`; dry starts at 0.
- **17 rows plain** (T2): no special formatting needed.
- **fbk unity at 100** (T2): `space_fbkGain()` law changed.
- **Stepped rows** (T2): `space_step()` replaces `space_stop()` zones.
  `hld` 0..1, `frz` 0..2, `rtg` 0..2.

---

## 6. Host Laws and Break Builds (S100 P2)

### 6.1 Host laws (`tools/dsp_test/modules/space.c`)

`make -C tools/dsp_test space` runs 51 law lines (was 41 before S100 P2
step 6). All must pass with zero failures.

| Law | What it verifies |
|---|---|
| SP8 | `hld` gain: `fbk` 20 → −0.63 dB (holds), `fbk` 64 → +1.83 dB (grows), `fbk` 120 / `wid` 0 → +14.12 dB (grows with comb-tooth compensation) |
| SP11 | `space_lane()` / `space_lin2()` linear interpolation accuracy |
| SP12 | Ping-pong pattern: L 0.598 at D, R 0.400 at 2D, L 0.342 at 3D, all same polarity |
| SP12b | `xfb` side energy: +8.2 dB at `xfb` 32, +8.3 dB at `xfb` 64 |
| SP12c | Mono level keeps: `xfb` 64 and 127 at +0.00 dB on `xfb` 0 (`str` 0) |
| SP12d | Loop energy: `xfb` 0 −5.68 dB, 32 −5.39 dB, 64 −5.65 dB (a side scaled loses −12.7/−9.9) |
| SP13 | Band-pass: DC mean 0.2497, `wid` 0 ring at 968 Hz (want 961), `wid` 127 flat |
| SP13b | Band-pass centre: `wid` 0 ring at 463 Hz (centre 458 Hz) |
| SP14 | `deg` 127: 0 non-zero from init; zero 1.36 s after a burst at `fbk` 40; RMS −0.21 dB on `deg` 0 |
| SP15 | `wow`: ±2.22 % at 127, ±0.006 % at 0 |
| SP16 | `str`: 0 → L = R sample-for-sample; 127 + `spr` 126 → heads + taps |
| SP17 | `spr` darkening: 0.404 at `wid` 127; `spr` 0 → L and R match (1.000) |
| SP18 | `hld` clicks: third-difference ≤ 0.003 (clean sine's level) for all `hld`/`wow`/`rev` combinations |
| SP19 | `ton`/`wid`: `ton` 0 `wid` 127 → 40 Hz at −0.42 dB; `ton` +63 → 100 Hz −8.82 dB; `ton` −63 → 8 kHz −8.19 dB; `wid` 0 ring at 463 Hz |
| SP20 | `dck`: −6.1 dB at 64, −65.3 dB at 127 (fully ducked) |

### 6.2 Break builds (12)

Break builds are built by `make -C tools/dsp_test` targets. Each
introduces a deliberate regression; the matching law must fail.

| Break build | Target | Law that fails |
|---|---|---|
| `space_break_lin2` | lin2 | SP11 |
| `space_break_xfb` | xfb | SP12 |
| `space_break_mono` | mono | SP12 |
| `space_break_band` | band | SP13 |
| `space_break_hold` | hold | SP8 |
| `space_break_deg` | deg | SP14 |
| `space_break_wow` | wow | SP15 |
| `space_break_str` | str | SP16 |
| `space_break_dark` | dark | SP17 |
| `space_break_holdxf` | holdxf | SP18 |
| `space_break_wid` | wid | SP19 |
| `space_break_dck` | dck | SP20 |

The last three (holdxf, wid, dck) were added in S100 P2 step 6.

---

## 7. Format and Display

### 7.1 Value formatting

`space_formatValue()` handles type-specific display:
- Stepped rows show their mode names (e.g., `hld`: `off` / `on`;
  `frz`: `off` / `hld` / `h+s`; `rtg`: `0` / `1` / `2`)
- `fbk` shows percentage with `100%` at value 100
- `ton` and `str` are bipolar (page 0 = stored 63, the default)
- Plain rows show 0..127

### 7.2 Labels

`SpaceParameters.c` provides 3-character short labels and up to
16-character long labels for each row, shared across all three types.
The long label string selection varies by active type. S100 P2 renamed
`hed` / "Heads" to `str` / "Stereo".

---

## 8. Stored Data

### 8.1 First boot after S100 P2

The rows moved (Delay) and new rows were added (both types), so AutoSave
bytes at their old indices produce wrong values. Re-set any Delay/Echo
Scenes, or start from a fresh scene.

### 8.2 Defaults

- `ton`: stored 63 (page 0, the bipolar centre)
- `wid`: 127 (the full room)
- `str`: stored 63 (page 0, one head a side)
- Echo `spr`: stored 63 (page 0)

### 8.3 Init values (`space_enter`)

Before the rows arrive via `write_param`, the header is zeroed and then
seeded:
- `k.dg = 1`, `k.makeup = 1`, `k.bsc = 1` (clean shaper and record)
- `k.xa = 1` (no side swap)
- `rnd = 0x5DE1A9` (the LFO seed)
- Echo plate: `dif = 0.7`, `wid = 1.0`

---

## 9. Build Integration

### 9.1 Makefile

```makefile
DSP_SRCS += Core/DSP/Effects/Space/SpaceKit.c
DSP_SRCS += Core/DSP/Effects/Space/SpaceEffect.c
SRCS     += Core/DSP/Effects/Space/SpaceParameters.c
SRCS     += Core/DSP/Effects/Space/SpaceTables.c
```

The DSP sources get the `-Ofast` compilation rule.

### 9.2 Linker

No new ITCM sections for Space effects (all primitives are inline or
small enough to stay in flash). The arena is in the existing
`.dtcm_fxbuf` NOLOAD section.

### 9.3 StereoFilter removal (P4 T3)

Four files deleted:
- `Core/DSP/Effects/StereoFilter/StereoFilter.c`
- `Core/DSP/Effects/StereoFilter/StereoFilter.h`
- `Core/DSP/Effects/StereoFilter/StereoFilterParameters.c`
- `Core/DSP/Effects/StereoFilter/StereoFilterParameters.h`

Makefile source/object paths updated. Effect type IDs renumbered: the
StereoFilter ID no longer exists. Savings: −3.7 KB flash.

---

## 10. Cost (S100 P2)

### 10.1 Budget

The Effect share is **16,634 cycles per block**. All three Space types
must fit within this budget.

### 10.2 Measured cost

| Type | Total (instr/frame) | Cap | With feed (cap) |
|---|---|---|---|
| Delay | 234.5 | 252.0 | 254.5 (272.0) |
| Echo | 205.5 | 210.5 | 225.4 (230.5) |
| Reverb | 189.5 | 191.8 | — |

The Delay's effective cap is about 250.2 (one more row than the original
adds ~1.8/frame of manager service). The Delay sits about 16 below.
The Echo's effective cap is about 206.8 (two more rows); it sits about
1.3 below.

The Delay's S100 P2 increase from step 4's 225.9 to step 6's 234.5 is
the two per-frame ramps for the `hld` crossfade (loop 205 → 211
instructions) and the longer per-block path (605 → 689). The Echo's
increase from 203.1 to 205.5 is the per-block path (917 → 992).

### 10.3 Flash

732,536 B / 753,664 B (headroom 21,128 B). ITCM 15,432 / 16,384 B.
DTCM statics 4,396 B. FXBUF 126,656 B (margin 3,776).

### 10.4 Feed-through cost

Feed-through reads add ~12–20 instructions per frame for one or two sides.
This runs only during the feed period (seconds at most) and is charged
to the Effect share.

---

## 11. Extension Guide

### Adding a new Space effect type

1. Add the type enum after `EFFECT_TYPE_ECHO` in the effect type
   enumeration. Update `EFFECT_TYPE_COUNT`.
2. Add init and process functions in `SpaceEffect.c` (or a new file).
3. Register the type in the EffectsManager type table with its init and
   process function pointers.
4. Add or reuse parameter rows in `SpaceParameters.c`. Update the
   cell-active predicate to show/hide rows by type.
5. Update `space_formatValue()` for any new display formatting.
6. Ensure the type's ring requirements fit within the elastic seating
   budget. Declare `seat_min` appropriately.
7. Run `make -C tools/dsp_test all` and device-test within the 16,634
   effect budget.

### Modifying the arena prefix

The prefix size (`SK_PREFIX_BYTES` = 512) must accommodate both the
control block (64 B) and the largest type state header. If a new type
needs more than 448 B of state:
1. Increase `SK_PREFIX_BYTES` (must remain a power of 2 or at least
   aligned to the ring sample size).
2. Update `sk_seat()`, `sk_feedBegin()`, and all init functions.
3. The usable ring shrinks by the same amount.

### Adding a feed-through variant

The four compiled feed-read loops (8/16 bit × 1/2 sides) cover all
current cases. If a new sample format is added (e.g., 24-bit or float):
1. Add the loop variant to `SpaceKit.c`.
2. Update `sk_feedRead()` dispatch.
3. Update the handoff record if new state is needed.

### Adding a host law

1. Write the law function in `space.c` (see `sp12_kicks()` for the
   pattern).
2. Add a break build: a Makefile target that injects a `-D` to break
   exactly the behaviour the law tests.
3. The break build must fail only the new law; run the full suite
   (`make -C tools/dsp_test space`) to check.
