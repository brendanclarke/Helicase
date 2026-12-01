# S106 Working Notes

Inter-session volatile notes from Session 106 (2026-11-29/30).

## Uncommitted state

- The P9 image is in the working directory but uncommitted (branch
  `dev-ph7-alkaline`). The build in `build/LXRV2_lxr02.img` reflects
  the final P9 state: flash 731,780 B, .bss 428,040 B.
- All knowledge_files/ and MEMORY.md edits from the documentation
  session are also uncommitted.

## Carried items

- **Device test needed:** the full S106 test matrix is in
  `OPEN_TESTS.md` (the "S106 Pattern generators" entry). No device
  test has been performed for any S106 work.
- **Host test known failures:** voice_control 14 (pre-existing),
  alkaline AL-OD0 (pre-existing). 149 breaks caught by the new
  generator and arp tests (GA-1..GA-22, LA-1..LA-12, GE-*, GF-*).
- **HardFault capture (E3):** DEV-only; not tested on device. Needs
  a deliberately triggered HardFault to verify the capsule survives
  a warm reset and writes to `/bootlog.bin`.
- **Live arp stopped clock:** works at BPM-derived intervals when
  transport is stopped, but the precise tick derivation should be
  confirmed on device (rounding at extreme BPM values).
- **Step Multiple device test results:** from P9 implementation notes,
  S106_P9_IMPLEMENTATION.md records the device test outcomes. These
  details are preserved in `106_SESSION_HANDOFF_LOG.md` §19.

## Guard notes from failed implementations

S106 P1 had two failed runs before the successful P7 build. The 18
reuse lessons (L1–L18) are recorded in `106_SESSION_HANDOFF_LOG.md`
§16. Key guards:

- L3: copying step-fire logic per type quadrupled the flash estimate.
  Never duplicate sequencer dispatch per generator type.
- L5: a type that writes to the Pattern is wrong. The generator reads
  the Pattern and writes only to the store.
- L7: never use TIM3 state from the foreground. The store is published
  byte by byte; the masks are written under PRIMASK.
- L13: host tests must `#include` the production `.c` under
  `GEN_HOST_TEST`. A test-only reimplementation drifts.

## Flash budget

731,780 / 753,664 B. Headroom 21,884 B. Any new feature must fit
within this budget or be accompanied by a measured saving.
