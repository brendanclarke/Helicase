# S101 Inter-Session Volatile Notes

## Open items carried forward from S101

- **P3 Spc device CPU test:** flash image, dearest T+D Cymbal/HiHat
  (Step 0), Spc on all four (Step 3). Gate: every slot ≤ 18.6k. Set
  `MIXER_PROBE_MAX 1`.
- **Confirm P2 revert savings:** ~−1.5k from E5+A5+E2 out, E2
  conversion loop back, A3 −0.1k back.
- **Colloid final drive/tone decision:** draft in
  `DRAFT_COLLOID_DRIVE_SAVINGS.md` (−1.8 to −2.6k per voice, feature
  change).
- **§A.9 worst-case Scene run** with strict patches (the proven worst).
- **CL1 two-loop form** (remaining Colloid lever, −0.3 to −0.5k/voice).
- **CH1** if the guard can be redesigned (~−0.3k per Advanced Colloid).
- **B3 (Tetrakt space half-rate):** still an option at ~−0.6k/Tetrakt.

## Flash budget after S101

- **673,576 B** (headroom **80,088 B**)
- ITCM: **15,424** / 16,384 B (960 B free)
- Breakdown: F1 `FS_OS=1` (−36,896 B), F3 stock tables merged
  (−4,096 B), F4 transients to card (−26,460 B), P2 CPU reductions
  (+1,832 B), P3 Spc spatializer (+5,044 B). Net from S100: −58,960 B.

## Colloid CO-PWG intermittent (carried from S100)

"CO-PWG full-slew width clicks" failed once (0.00549 against its limit),
passed four further runs. The Colloid code is untouched by S101 (except
CL5 filter stagger). Worth a look in its own session.

## S101 reverted items

Five items built then reverted during P2. All code removed; savings
forfeited for audio quality or complexity:

| Item | What | Why reverted |
|---|---|---|
| E5 | Mixer SRR barrel → tone_srrDecimate split | +1 LTO instruction |
| A3 | Alkaline render slot skip | Complexity; tiny saving |
| A5+E2 | Colloid/Alkaline conversion removal + mixer float→Q15 | Softened tone at high filter settings |
| CL1 | Colloid two-loop form | Register pressure too high; deferred |
| CL3 | Colloid amp-filter stagger | Broke CO-RTE law |

## ELF identity gates

- `elf_s099_check` gates still apply (retained from S099)

## S094 §21 budget note

The S094 §21 formula does not close on device measurements — it omits
LTO-sensitive shared work. S101 reconciled by device measurement: every
Scene ≤ 144k on device. The 144k cap (91.9 %) is the enforced ceiling
going forward.
