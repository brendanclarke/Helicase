# S105 Inter-Session Volatile Notes

## Open items carried forward from S105

- **Katran step 5 (by ear):** all by-ear constants are at their plan starting
  values, not tuned. Specifically: chaos init values (chs 40, cyc 37, skw 63,
  imd 20), band filter init (cut 26, wid 127, ofs 63), ring depth 127, drv 0.
  Needs the device and `--level` beside it.
- **Katran step 8 (device p probe):** median ≤ 18.6k cycles per block. Test
  worst forms: Osc 1 pwm Rec + Osc 2 buf, FM on both cores, sdb 127, drv > 0.
- **R-3 (medium): hot dry clipping and drive make-up.** Hot dry patches
  (ringDepth 0, fbk 127, Torcido 127) clip 5.88% of output at ±32,767 with
  drv 0. The drive make-up (gain^−0.6) is too strong at drv 127 (≈7 dB quieter
  than drv 0). Options: lower KAT_OUT_NORM, move ×1.49 ahead of the drive,
  re-tune make-up exponent, or accept the clip on extreme settings.
- **Drive-or-Part-B decision:** the drive costs 13.5 instructions/sample and is
  the entire Part A overrun. Dropping it frees budget for Part B's +2.9 and
  5b's +1. This is a creative/sonic choice for the user.
- **Part B plan:** features G (per-core control field), 1 (cross-level), 4
  (cross-sync), 3 (kick ping-pong), 2 (anti-phase), 5a (ring→LFO level), 5b
  (audio-rate AM). Two indices (58–59) reserved. Plan in
  `S105_P1_KATRAN_FURTHER_TWEAKS.md` §B, schedule in
  `S105_P1_IMPLEMENTATION.md` step 6. If those documents are deleted, the
  essential details are preserved in `105_SESSION_HANDOFF_LOG.md` and the
  reference documents.
- **CPU headroom critical:** 379.94 instr/sample against a 380 gate. Margin
  0.06. Any Katran DSP addition must re-measure, and even a 1-instruction
  increase needs to find a saving elsewhere.

## Flash budget after S105

- **710,780 B** (headroom **42,884 B**)
- ITCM: **15,424** / 16,384 B (960 B free)
- S105 delta: +4,352 B flash, 0 B SRAM1. KatranVoice 1,100 → 1,116 B.

## Items resolved by S105

- **Katran chaos envelopes ineffective (F-1, F-2 from S103):** CE2 level was
  never read; init.kat had both envelopes off. Fixed: 4-row chaos law with
  slow envelope → band filter, init has chs 40.
- **Katran ring level cliff (F-3 from S103):** ring was a switch, not a
  crossfade. Fixed: rk = ringDepth/127.
- **Katran low output (F-4 from S103):** KAT_OUT_NORM 0.5 was ≈18 dB low.
  Fixed: 1.49.

## Katran device test matrix (extends S103's)

In addition to the S103 test items (boot, oscillators, TORCIDO, rotation,
save/load), the S105 rework needs:
- Band filter: cut sweep, wid narrow, ofs A vs B, resonance, tracking
- Chaos: chs depth curve, cyc fast/slow ratio, skw opposite, imd drift and rotation
- Step-synced rate: lock at stops, drift with slf, return, stopped = free-run
- Ring/FM: rng vs fmA/fmB/fAB, FM depth, staged-read clamp
- Sidebands: sdb sweep, scaling above 2 kHz
- Drive: drv 0 = no change, drv sweep, make-up, hot-patch clipping
- Per-oscillator types: Osc 1 and Osc 2 each wav/wtb/pwm/buf independently
- Output: ton after matrix, level match with Colloid
