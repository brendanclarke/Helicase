# S103 Inter-Session Volatile Notes

## Open items carried forward from S103

- **Katran device test (KA-BOOT through KA-LABEL, OPEN_TESTS.md):** full
  hardware matrix for the new instrument type. Boot, audio, all oscillator
  forms, TORCIDO, filters, chaos envelopes, FxBuffer units, stereo rotation,
  CPU, save/load, labels.
- **Colloid mono route device test (CO-MONO1–4):** `spr` A/B balance, `mot`
  serial↔parallel, mid/side unchanged, +28 B voice struct no overflow.
- **Paraphonic release hold device test (NM-HOLD1–4):** 50 ms deferred
  automation write, clean release, non-paraphonic tracks unaffected.
- **Short-label merge verification (LABEL-MERGE):** tiers A–D rename on
  Tetrakt, Space, CrumpBit; 223/256 cap; no display collisions.
- **Katran compiled `-Ofast -fno-lto`:** outside the LTO unit. If a future
  session adds or changes mixer-inlined DSP, verify the Katran exclusion
  still prevents the mixer loop regression that motivated it.
- **Arena read contract (S103):** `fxbuf_arenaView()` lets an Instrument read
  arena bytes it does not own. Currently only Katran's arena oscillator form
  uses it. If a second user appears, review whether a guard or ownership
  token is needed.
- **CPU headroom narrow:** Katran measured 366.6 instr/sample against a 380
  gate. 13.4 margin. Any Katran DSP addition must re-measure.

## Flash budget after S103

- **697,176 B** (headroom **56,488 B**)
- ITCM: **15,424** / 16,384 B (960 B free)
- S103 delta: +22,656 B flash, +24 B SRAM1 (MidiNoteModes release hold).
- Colloid voice struct: 1,248 B (was 1,224).
- Katran voice struct: 1,100 B (new).

## Statements made out of date by S103

- Any document stating 9 instrument types — now 10 (Katran is the 10th).
- Any document stating Colloid voice struct ≤ 1,224 B — now 1,248 B.
- Any document stating flash ≤ 674,520 B — now 697,176 B.
- Any document stating short label count 224 or 249 — now 223 of 256.
- Any document stating MidiNoteModes ~2,380 B — now ~2,404 B.
