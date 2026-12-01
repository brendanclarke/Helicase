# S102 Inter-Session Volatile Notes

## Open items carried forward from S102

- **Fix 1 device test:** the full test matrix (§11.2 of
  `102_SESSION_HANDOFF_LOG.md`). Colloid hold, paraphonic intervals, octave-
  change release, roll/flam types, exit cleanup, running Pattern pulse,
  live record, PERF overlay coexistence, muted track.
- **Fix 1 is uncommitted.** Image `build/LXRV2_lxr02.img`, 674,520 B.
  First build committed as `ef3d3802`.
- **9 control-rate loop regressions in `audio_check_and_render`:**
  LTO data layout change from `bh_chromaNotes` (18 B `.bss`). The code did
  not change; moving the struct did not help. Open — these are control-rate
  only (automation drain / special writer loops), not DSP per-sample loops.

## Flash budget after S102

- **674,520 B** (headroom **79,144 B**)
- ITCM: **15,424** / 16,384 B (960 B free)
- S102 delta: +944 B flash, +41 B SRAM1 (approved 2026-11-24).

## Carried from S101

- **P3 Spc device CPU test:** gate every slot ≤ 18.6k.
- **Colloid final drive/tone decision:** draft in
  `DRAFT_COLLOID_DRIVE_SAVINGS.md`.
- **CL1 two-loop form** (−0.3 to −0.5k/voice).
- **CH1** if the guard can be redesigned (~−0.3k per Advanced Colloid).
- **B3 (Tetrakt space half-rate):** ~−0.6k/Tetrakt.

## Colloid CO-PWG intermittent (carried from S100)

Same status as S101: intermittent, pre-existing, not introduced by S102.
