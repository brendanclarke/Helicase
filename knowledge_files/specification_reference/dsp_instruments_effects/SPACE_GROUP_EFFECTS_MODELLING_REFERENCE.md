# Space Group Effects Modelling Reference

Design rationale and DSP equations for the Space group effects: Delay,
Reverb, and Echo. These are three effect types sharing a common DSP kit
(`SpaceKit`) and operating within the LXR-02's DTCM arena (126,656 B).
This document covers the arena architecture, shared primitives, per-type
signal paths, the feed-through handover mechanism, drain-into-OFF, and
elastic seating. For the firmware implementation, see
`SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md`; for the effects bus architecture,
see `EFFECTS_MODULES_DSP_REFERENCE.md`.

- **Sessions:** S095 P1 (implementation), S095 P4 (bus tweaks), S100 P2
  (Delay/Echo rewrite: loop band-pass, side allpass, stereo taps, hold
  crossfade, `deg` without hiss).
- **Design origin:** `S095_P1_FX_DELAY_RVB_ECHO.md` (the original plan,
  deleted after logging) and its decisions D1–D22 plus implementation
  decisions SD1–SD10. S100 P2: `S100_P2_DELAY_FIXES.md` revision 3 plus
  step 6 listening changes.

---

## 1. Architecture Overview

### 1.1 Arena layout

The DTCM `.dtcm_fxbuf` section provides **126,656 B** of fast SRAM,
shared between the active Effect type and voice-unit delay lines. The
arena is divided into a fixed prefix and a variable elastic region:

```
Offset 0                    512               126,655
  ┌──────────────────────┬───────────────────────────────────┐
  │   Prefix (512 B)     │   Usable ring memory              │
  │ ┌─────────┬────────┐ │   (divided by elastic seating)    │
  │ │ctl (64) │hdr(448)│ │                                   │
  │ └─────────┴────────┘ │                                   │
  └──────────────────────┴───────────────────────────────────┘
```

- **Control block** (`sk_ctl_t`, 64 B): magic|owner, span boundaries,
  feed state, dry ramp, slot-lock flag.
- **Type state header** (448 B): type-specific runtime variables (filter
  states, LFO phases, write pointers, ring masks, etc.). The Delay/Echo
  header (`space_hdr_t`) is 424 B after S100 P2 (was 392).
- **Ring memory** (126,144 B): 16-bit sample ring(s) for the active type.

The prefix is at a fixed address (`SK_PREFIX_BYTES` = 512). No ring data
is stored in the prefix. This simplifies span arithmetic: the usable
region is always `[SK_PREFIX_BYTES, share->bytes)`.

### 1.2 100% wet send bus

After S095 P4 (T1), Space effects operate as a **100% wet send bus**:
- The `mix` parameter was removed.
- The dry path is kept internally only for the feed-through handover.
- `vol` (output volume) stays at 127.
- The dry signal is passed through separately by the EffectsManager.

### 1.3 Effect type enumeration

After S095 P4 renumbering: OFF 0, CrumpBit 1, Delay 2, Reverb 3, Echo 4,
count 5. StereoFilter was removed.

---

## 2. Shared Primitives (SpaceKit)

All Space effects share a set of DSP building blocks, implemented as
`static inline` functions or small `.c` bodies in `SpaceKit.h/.c`.

### 2.1 Ring buffer operations

**Ring index** (`sk_ringIdx`):
```
idx = (write_ptr - offset) & mask
```
Power-of-two ring addressing (FV-1 style). The write pointer counts
**upward** (decision SD7), and every read is `offset` samples behind.

**Linear reads** (S100 P2):
- `space_lane()`: one lane of the Delay's stereo tape (L lane 0, R
  lane 1). `t[2i + lane] + f·(t[2i + 2 + lane] − t[2i + lane])`.
- `space_mono()`: the Echo's mono tape at position x.
- `space_lin2()`: the Delay's stereo frames for the reverse head's
  windows (both lanes from one 32-bit load).

Hermite interpolation (`sk_readHerm`, 4-point) is used by the Reverb's
plate reads. The Delay's main heads use linear reads (S100 P2: Hermite
was measured at +35–39 instructions/frame, over the cap; §4.9 of the
plan).

### 2.2 Filters

**One-pole** (`sk_onePole`):
```
z += c · (x − z)
```
Used for damping in feedback loops, tone controls, and smoothing. 3
instructions per sample.

**Two-band shelf** (`sk_shelf2`):
Low and high shelf in one operation. Used for the Reverb's
frequency-dependent damping. ~6 instructions.

**TPT SVF band-pass** (S100 P2, in `space_loop()`):
Division-free trapezoidal SVF. Band output `v1`; the drive carries its
peak normalisation `kb`, so the peak gain is 1 at every `wid`. It has
no gain at DC, so the loop never latches onto DC. Per-frame cost is
about 10 instructions. See §3.3 for the full law.

**TPT SVF tone** (`sk_svfTone`):
Division-free trapezoidal SVF (low-pass output only). Used where
resonance is needed. ~8 instructions.

### 2.3 Waveshaping

**Soft clip** (`space_clip1`):
```
y = x − c3·x³     for |x| ≤ 1    (c3 = 1/3 normally; 0 under hld)
y = ±2/3           for |x| > 1
```
Cubic soft clipper for feedback-loop saturation. Slope 1 at 0 (§S18:
the 1.5x − 0.5x³ clip had a small-signal gain of 1.5, so `fbk` unity
and `hld` grew), 2/3 at the clip.

Under `hld` the cubic is disabled (c3 = 0): the clip stage becomes
linear to full scale. See §3.6.

### 2.4 Modulation

**Wow/flutter/drift** (S100 P2):
Depth as pitch: swing = p·fs/(8f) samples, so it no longer depends on
`tim`. Two components: wow (0.5–2.5 Hz, 0–2 % peak pitch) and flutter
(6–12 Hz, 0–0.3 %). A random walk drives the drift at about the wow
depth. The swing is added after the 150 ms glide
(`SpaceRuntime.dr[2]`), which had been filtering it.

**Envelope follower** (`sk_envFollow`):
```
e += (|x| > e ? ka : kr) · (|x| − e)
```
Asymmetric attack/release envelope detector. Used for ducking. Attack
2 ms, release 200 ms. 3 instructions.

### 2.5 Sample conversion

**Float ↔ int16** (`space_q15` / from float):
Saturating conversion for ring buffer storage.

**Bit reduction** (S100 P2, `deg`): the record is scaled by `bsc` =
2^−bsh before its int16 conversion (which rounds toward zero: magnitude
truncation, so the loop cannot hold a limit cycle) and shifted back by
`bsh`. From 16 bits at `deg` row 63 to 8 bits at row 127. At 16 bits
it is bit-identical to the unscaled write.

### 2.6 Fast math

**Fast 2^x for x ≤ 0** (`sk_exp2Neg`):
Integer part goes into the IEEE754 exponent, cubic polynomial covers the
fraction. |rel err| < 1e-4. Used for RT60 decay laws, gain curves.

**`space_exp2()`** (S100 P2): 2^x without libm (alk_exp2f's form and
coefficients) for the cold hold law. It runs in `space_tapeBegin()`'s
`tim`/tempo branch, where this file allows no libm.

### 2.7 Halfband filter

11-tap Kaiser design (β = 4.1), implemented as decimator and
interpolator for the Reverb's half-rate operation:

**Decimator** (`sk_hbDownPush2`): 2 × 44.1 kHz in → 1 × 22.05 kHz out.
**Interpolator** (`sk_hbUpPush`): 1 × 22.05 kHz in → 2 × 44.1 kHz out.

Response: ≤ 0.1 dB ripple to 5.5 kHz, −1 dB at 7.6 kHz, −3 dB at
9.5 kHz, aliasing images below −47 dB above 17.06 kHz.

### 2.8 Pitch shifter

Two-head rotating pitch shifter (`sk_shifter_t`) with triangle
crossfade. Used by the Reverb (shimmer) and the Delay (`rev` mode).
~24 instructions per frame.

---

## 3. Delay (Stereo 16-bit Tape) — S100 P2 rewrite

### 3.1 Topology

```
Input L/R
  │
  ├──► Output: in × dry + wg × (cm·Lhead + cx·Rhead + cn·tapA + cf·tapB)
  │    R mirrored. str sets cm/cx/cn/cf.
  │
  └──► Loop input:
         mid = (L + R) × kc, as is
         side = (L − R) × kc, through the xfb allpass
         L loop = mid + side'
         R loop = mid − side'
           │
           ├──► Playback LP (tape speed, O8, spr darkening; 1 under hld)
           ├──► Band-pass (ton, wid; peak gain 1; no gain below 10 Hz)
           ├──► Drive × kb → x − c3·x³ → × makeup  (deg; linear under hld)
           ├──► Record LP:  rec = in·ing + fbk·y  (hld: ing 0, fbk = hold gain)
           └──► int16 record: × 2^−b, truncate, << b  (deg bit reduction)

Heads: L lane at dL, R lane at dR (linear reads)
Taps (str > 0): A on L's lane at dL + (dR−dL)/3, B on R's lane at dR − (dR−dL)/3

hld on/off: 50 ms crossfade of input, loop gain, shaper, playback LP, read delays
```

The band-pass and the shaper are only in the loop. The heads and taps
are clean reads (no processing on the output path).

### 3.2 Key parameters (S100 P2)

| Parameter | Range | Law |
|-----------|-------|-----|
| `tim` | 0..127 | CrumpBit's delay-time curve (non-linear) |
| `fbk` | 0..127 | 0 = none; 100 = unity; 127 = 1.20× |
| `ton` | PM63 (bipolar) | Loop band-pass centre: 80 Hz (−63) – 458 Hz (0) – 12 kHz (+63) |
| `wid` | 0..127 | Band-pass width: 0.18 oct (Q 8) – 11.04 oct (the room) |
| `xfb` | 0..127 | Side allpass turnover: none (0) – 5 Hz (127, true ping-pong) |
| `spr` | PM63 | Spread: L's time relative to `tim` |
| `str` | PM63 (bipolar) | −63 mono, 0 one head a side, +64 taps in the field |
| `wow` | 0..127 | Depth as pitch: 0–2 % wow, 0–0.3 % flutter |
| `deg` | 0..127 | Drive ×1..×6, bandwidth, bit reduction 16→8 bit, no noise |
| `dck` | 0..127 | Ducking: 2 × row/127, shared across all Space types |
| `hld` | 0/1 | Hold: input stops, loop linear, fbk-driven gain, 50 ms crossfade |
| `rev` | 0/1 | Reverse: two backwards-reading windows |

### 3.3 Loop band-pass (`ton`/`wid`) — S100 P2

A TPT state-variable band-pass, one per loop channel (two on the Delay,
one on the Echo). It replaced the old `ton` one-pole LP/HP, which had no
low cut below `ton` 0 (causing DC latch-up) and whose high-pass state
froze at `ton` ≤ 0.

**Room:** 10 Hz – 21 kHz, 11.04 octaves centred on 458 Hz.

**`ton`** (`DTYPE_PM63`, default 0 = stored 63):
- t = (row − 63)/63.
- Centre = 458 Hz × 2^(4.71 t) above 0 (12 kHz at +63).
- Centre = 458 Hz × 2^(2.52 t) below 0 (80 Hz at −63).
- At 0 with `wid` 127 the band is the whole room: nothing is cut.
- Raising `ton` moves the low edge up (cuts lows: 100 Hz −8.8 dB at +63).
- Lowering `ton` moves the top edge down (cuts highs: 8 kHz −8.2 dB at −63).
- With a narrow `wid`, `ton` places the peak (80 Hz – 12 kHz).

**`wid`:** width N = 0.18 × 61.3^(1 − (1 − w)²) octaves, w = row/127.
Slope 0 at the top (the step 6 change):

| `wid` | 127 | 117 | 111 | 64 | 32 | 0 |
|---|---|---|---|---|---|---|
| Width (octaves) | 11.04 | 10.8 | 10.3 | 4.0 | 1.1 | 0.18 (Q 8) |

**Edges:** centre·2^(∓N/2), held inside the room.

**Coefficients:** both edges warped exactly (W = tan(πf/fs) via
`sinf`/`cosf`), g = √(W1·W2), 2R = (W2 − W1)/g. The drive carries
the band's peak normalisation `kb`, so the peak gain is 1 at every
width and `fbk` reaches unity at row 100.

**Per-frame implementation** (in `space_loop()`):
```c
v3 = play − s2;
v1 = a1 · s1 + a2 · v3;    // band output
v2 = s2 + a2 · s1 + a3 · v3;
s1 = 2·v1 − s1;
s2 = 2·v2 − s2;
y  = clip1(v1 · drive);     // drive = deg's drive × kb
```

**Key properties:**
- No gain at DC or sub-audio: the loop never latches.
- Q 8 at `wid` 0 (narrower than the comb's tooth spacing at short
  `tim` kills the loop).
- The filter states are `space_chan_t.s1` and `.s2`.

### 3.4 Side allpass cross-feed (`xfb`) — S100 P2

**Problem.** Any fixed mix that swaps L and R without a polarity flip
loses level in a mono fold: a rotation reaches a swap only with one
side inverted. The old rotation had an audible polarity change on each
L→R crossing, and a mono fold kept only cos(angle) of each repeat.

**Solution.** Mid = (L + R)/2 always passes untouched. Side = (L − R)/2
passes through a first-order allpass with gain exactly 1 at every
frequency. Its phase is 0° below a turnover and 180° above it. `xfb`
sets the turnover:

| `xfb` | Turnover | Effect |
|---|---|---|
| 0 | none (coefficient exactly 1) | two independent loops |
| 32 | ~2.7 kHz | highs ping-pong, rest stays |
| 64 | ~320 Hz | everything above ~320 Hz ping-pongs |
| 127 | 5 Hz | true ping-pong, same polarity |

**Per-frame implementation:**
```c
mid = kc · (yl + yr);        // kc = gate / 2
sd  = kc · (yl − yr);
sp  = kx · sd + xs;          // kx = allpass coefficient; xs = state
xs  = sd − kx · sp;
// L loop input = mid + sp, R loop input = mid − sp
```

**Properties:**
- **Mono keeps its level.** Mid is never touched, so a mono fold (`str`
  −63) keeps its level at every `xfb` (measured: +0.00 dB).
- **The loop's gain is exactly `fbk`** at every frequency: no stall
  where `spr` sets the heads apart (measured: −5.39/−5.65 dB at `xfb`
  32/64, against −5.68 at 0; a side scaled instead of allpassed lost
  −12.7/−9.9).
- **State:** `space_hdr_t.xs` (1 float, 4 B).

### 3.5 Stereo output (`str`) — S100 P2

Replaces the old `hed` parameter (which set A/B/C head combinations;
`hed A` repeated at `tim`/3 and no setting gave ping-pong).

`str` is bipolar (`DTYPE_PM63`, 0 = stored 63, the default):

| `str` page | Delay | Echo |
|---|---|---|
| −63 | mono: L = R = (L head + R head)/2 | the same |
| 0 | one head a side | the same |
| +64 | two taps fade in (constant power): A at dL + (dR−dL)/3 panned to −⅓, B at dR − (dR−dL)/3 panned to +⅓ | wider: M/S, side ×2 |

The taps move with `spr` (they fall on the heads at `spr` 0). They are
silent under `rev`.

**Output per frame:**
```c
l = xl · dry + wg · (cm · yl + cx · yr + cn · ta + cf · tb);
r = xr · dry + wg · (cm · yr + cx · yl + cn · tb + cf · ta);
```
Where `cm`/`cx`/`cn`/`cf` are the `str` gains and `ta`/`tb` are the
tap reads.

### 3.6 Hold (`hld`) — S100 P2

**When `hld` is on:**
- Input stops (ing = 0).
- The loop runs **linear**: no cubic (c3 = 0), no `deg` drive, no bit
  reduction. The playback LP is open (bw = 1). The read delay settles
  on a whole frame and `wow` fades out, so reads are exact.
- **Hold gain** (from `fbk` row r): 1 for r ≤ 30. Above that, growth
  of 6 dB/s × ((r − 30)/97)², times the narrow band's worst comb-tooth
  loss √(1 + (Q·fs/(fc·D))²). The comb-tooth compensation means the
  level still grows even at `wid` 0.

**Crossfade** (S100 P2 step 6, `SPACE_HOLD_XF` = 69 blocks = 50 ms):
Engaging and releasing `hld` glides smoothly over 50 ms. Counter
`SpaceRuntime.hx` (the former padding byte, so no RAM). `x0`/`x1` are
its value at the block start and end (0..1):
- Input and loop gain: per-frame ramps (`ps->ding`, `ps->dfbk`).
- Shaper, drive, makeup, playback LP: blend once a block by x1.
- Bit reduction: switches at the crossfade's middle.
- Each read delay: blends from glide + swing to the nearest whole
  frame, ramped across the block, so it never jumps.

**Why the crossfade:** the first build switched everything in one block.
The held loop kept the splice between the last input and material one
pass earlier, clicking on every pass. The read rounding also stepped by
whole frames.

### 3.7 Degradation (`deg`) — S100 P2

Replaces the S095 P1 D5 degradation (which injected an additive hiss
that played forever from an empty tape).

**Drive:** ×1 to ×6 (`k.dg = 1 + 5g`) into the cubic clip, with an
equal-amplitude makeup at −12 dBFS. The drive carries the band-pass
normalisation: `ps->drv = k.dg × k.kb`.

**Bandwidth loss:** playback LP × (1 − comp·|play|). Comp 0.25..1.25
(S100 P2: was 0.75), bandwidth 16 kHz down **4 octaves** (to 1 kHz;
S095 was 2 octaves). Floor `SPACE_COMP_FLOOR` 0.125.

**Bit reduction:** `bsc = 2^−bsh`, `bsh` from 0 (16 bits, row ≤ 63) to
8 (8 bits, row 127). Record scaled by `bsc`, truncated toward zero (no
limit cycle), shifted back by `bsh`. At 16 bits (row ≤ 63) it is
bit-identical.

**No noise.** The hiss is removed entirely. With no input, the Delay
and Echo output exact zero.

**Known consequences (accepted):**
- `deg` still raises the small-signal loop gain by up to ×2 via the
  makeup `1/(1 + 2g)` (D2, which would have fixed this, was withdrawn
  because it stopped high feedback building).
- At `deg` 127 the loop reaches unity for quiet signals at `fbk` 56.
- The self-oscillation ceiling is 10.5 dB lower than at `deg` 0.

### 3.8 `spr` darkening — S100 P2

The Delay loop that runs ahead of `tim` (the shorter `spr` channel)
gets its playback LP coefficient × (1 − 0.3 × spread × wid/127). This
makes the channel that runs ahead slightly darker, as a real tape with
different head positions would.

Measured: high-frequency share of L's repeats against R's is 0.404 at
`spr` +63 / `wid` 127, and 1.000 at `spr` 0.

**The Echo is not darkened.** The Echo's loop is its head at `tim`, so
nothing runs ahead. (Step 6 fixed a bug where the Echo's loop was being
darkened by `spr`.)

### 3.9 Ducking (`dck`) — S100 P2

The wet gain is `max(1 − duck × dck, 0)`, where duck follows the
input's block peak (|L| + |R|, held at 1; 2 ms attack, 200 ms release).
`dck` = 2 × row/127 (S100 P2: was row/127; a −12 dBFS send only ducked
about 6 dB). The law is shared across Delay, Echo and Reverb.

Measured: −6.1 dB at `dck` 64, −65.3 dB at 127 (fully ducked).

### 3.10 Feedback gain law

`fbk` parameter 100 = unity. The gain law `space_fbkGain()` maps
0..127 to 0.0..1.20. Values above 100 provide runaway feedback
(self-oscillating at high settings).

### 3.11 Reverse (`rev`)

Two heads reading backwards through L's last D in triangular crossfaded
windows, both lanes from each frame load (O4). The taps are silent under
`rev`.

---

## 4. Reverb (Half-Rate Dattorro Plate)

### 4.1 Topology

```
Input L/R → halfband decimator (44.1 → 22.05 kHz)
                     ↓
              input diffusion (4 allpass stages)
                     ↓
              figure-8 plate:
                ┌─ delay line A → AP → damping → ×decay ─┐
                │                                          │
                └─ delay line B → AP → damping → ×decay ─┘
                            (cross-coupled)
                     ↓
              shimmer: 2 pitch shifters (oct up, oct+5th)
                     ↓ (mixed by shm)
              output taps (stereo from decorrelated positions)
                     ↓
              halfband interpolator (22.05 → 44.1 kHz)
                     ↓
              Output L/R (100% wet)
```

### 4.2 Half-rate operation

The Reverb runs at **22,050 Hz** using the 11-tap halfband filter pair.
This doubles effective delay times within the 64 KB ring budget (0.74 s
at 44.1 kHz → 1.48 s at 22.05 kHz).

Decision SD5: the Reverb ring is always 64 KB (no 32 KB option).

### 4.3 Key parameters

| Parameter | Range | Mapping |
|-----------|-------|---------|
| `siz` | 0..127 | Room size (scales all delay-line tap lengths) |
| `dcy` | 0..127 | Decay time (feedback coefficient) |
| `dmp` | 0..127 | Damping (one-pole LP in feedback, `sk_onePole`) |
| `shm` | 0..127 | Shimmer amount (pitch-shifter mix) |
| `frz` | 0..2 | Freeze mode: off / hold / hold+shimmer |
| `ton` | PM63 | Tone (pre-filter); shared with Delay/Echo |
| `wid` | 0..127 | Width; shared with Delay/Echo |
| `dck` | 0..127 | Ducking (2 × row/127, S100 P2) |
| `vol` | 0..127 | Output volume |

### 4.4 Dattorro figure-8

Classic Dattorro plate: two delay lines cross-coupled through allpass
stages and damping filters. All allpass delay times derived from `siz`
using prime-number-based ratios.

### 4.5 Shimmer

Two pitch shifters in the feedback loop (octave up, octave+fifth).
`shm` crossfades between unshifted and shifted feedback.

### 4.6 Synchronous plate clearing

Decision SD6: plate rings cleared synchronously at init (~0.1 ms for
64 KB memset).

---

## 5. Echo (Mono Tape + Plate) — S100 P2 rewrite

### 5.1 Topology

```
Input (summed to mono)
  │
  ├──► Output: cm · head@tim + cx · head@spr_time (str)
  │
  └──► Loop: head at tim
         → playback LP (tape speed, O8; no spr darkening)
         → band-pass (ton, wid)
         → drive × kb → clip → makeup (deg; linear under hld)
         → record LP
         → int16 record with bit reduction
         ↓
       → simplified plate reverb (e>r mix, dcy, bln, lsh/hsh)
         ↓
       Output (stereo from plate taps)
```

### 5.2 Key parameters (S100 P2)

| Parameter | Range | Law |
|-----------|-------|-----|
| `tim` | 0..127 | Tape delay time |
| `fbk` | 0..127 | Tape feedback (unity at 100) |
| `ton` | PM63 | Band-pass centre (shared index with Delay) |
| `wid` | 0..127 | Band-pass width (shared index with Delay) |
| `spr` | PM63 | Spread: the second head's time relative to `tim` (S100 P2: added to Echo) |
| `str` | PM63 | −63 mono, 0 one head a side, +64 wider M/S |
| `wow` | 0..127 | Depth as pitch (shared law with Delay) |
| `deg` | 0..127 | Drive, bandwidth, bit reduction (shared law, different index) |
| `dck` | 0..127 | Ducking (2 × row/127) |
| `e>r` | 0..127 | Echo-to-reverb mix |
| `bln` | 0..127 | Plate blend |
| `dcy` | 0..127 | Plate decay |
| `lsh` | 0..127 | Low shelf |
| `hsh` | 0..127 | High shelf |
| `rtg` | 0..2 | Routing |

### 5.3 Echo heads and `str` (S100 P2)

The Echo has two heads reading the mono tape at the Delay's `spr` law
(the longer at `tim`). The loop recirculates the head at `tim`. `str`
sets the stereo output: −63 mono, 0 one head a side, +64 wider (M/S,
side ×2, constant power).

### 5.4 `spr` darkening not applied

The Echo's loop is its head at `tim`. Nothing runs ahead, so the `spr`
darkening is not applied (step 6 bug fix).

---

## 6. Feed-Through Handover

### 6.1 Problem

When the effect type changes (e.g., Delay → Reverb), the old effect's
residual ring content would normally be lost. The feed-through mechanism
preserves this audio.

### 6.2 Handoff record

The `fxbuf_handoff_t` record (196 B, in SRAM1) captures the outgoing
effect's ring state at the moment of type change.

### 6.3 Feed begin (`sk_feedBegin`)

Called at the new effect's `init`:
1. Collect segments from the handoff record.
2. Fold sides to the incoming type's shape.
3. Clamp each segment to the 6 s ceiling.
4. Pack if needed (`SK_FEED_PACK_MAX`).
5. Compute span (outside the feed window, ≥ `seat_min`).
6. Fill control block; set slot lock.

### 6.4 Feed read (`sk_feedRead`)

Four compiled loop variants (8/16 bit × 1/2 sides). Linear
interpolation with gain and end-fade ramp per sample. When all sides
reach `left = 0`, the feed ends and slot lock clears.

### 6.5 Feed cut (`sk_feedCut`)

If a share change removes coverage, the feed ends immediately.

---

## 7. Drain Into OFF

When the effect type changes to OFF:
1. Logical type → OFF; physical type keeps the old effect.
2. The old effect renders with muted input (dry = 0).
3. EffectsManager monitors output via envelope follower.
4. Drain ends at: output ≤ −80 dBFS, or 6 s elapsed.
5. At drain end: physical type → OFF, arena released.

---

## 8. Elastic Seating

The 126,656 B arena is divided between the Effect's ring(s) and voice
unit delay lines. The boundary adjusts when the Effect type changes or
voice units are added/removed.

Decision SD9: a ring's length changes only when its write head crosses
the old end boundary.

---

## 9. Slot Lock

One interpolation slot (shared with wavetable frame blending) is locked
during a feed-through. Set by `effects_setFeedSlotLock(1)` during
`sk_feedBegin`; cleared when the feed ends or on feed cut. Its cost is
charged to the Advanced budget.

---

## 10. CPU Budget

| Component | Measured (S100 P2) | Cap |
|---|---|---|
| Delay | 234.5 instr/frame | 252.0 |
| Echo | 205.5 instr/frame | 210.5 |
| Reverb | 189.5 instr/frame | 191.8 |
| Effect share (total) | — | 16,634 cycles/block |

The Delay's effective cap is about 250.2 (one more row than the original
adds ~1.8/frame of manager service). As built, it sits about 16 below.
The Echo's effective cap is about 206.8 (two more rows); it sits about
1.3 below.

The feed-through adds about 12–20 instructions/frame for one or two
sides, running only during the feed period.
