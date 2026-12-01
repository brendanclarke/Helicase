# S100 Inter-Session Volatile Notes

## Open items carried forward from S100

- **S100 P2 not fully device-tested:** the first build (step 5) and
  listening changes (step 6) were tested by ear, but the following items
  still need a targeted listen:
  - Band-pass at narrow `wid` and `ton` extremes; ringing at `fbk` > 100
  - `xfb` turnover sweep; `str` taps and the Echo's widening
  - `wow` at its new maximum; flutter reaching the output
  - `deg` bit reduction and the makeup by ear
  - `hld` growth rates; the 50 ms crossfade; changing `tim` during `hld`
  - Step 6 by ear: `ton` bipolar, `wid` curve, `str` bipolar, `dck` at new depth
  - CPU: figures from the instruction model, not a device cycle probe

- **Colloid CO-PWG intermittent (S100 P2 §6.9):** "CO-PWG full-slew width
  clicks" failed once (0.00549 against its limit), passed four further runs.
  The Colloid code is untouched by S100 P2. Worth a look in its own session.

- **AutoSave stored values after S100 P2:** the rows moved (Delay) and
  new rows were added (both types). Re-set any Delay/Echo Scenes, or start
  from a fresh scene. FX lane 11 (old `hed` 0..6) now sets `str` stored
  0..6 (page −63..−57, nearly mono).

## Flash budget after S100

- **732,536 B** (headroom **21,128 B**)
- ITCM: **15,432** / 16,384 B (952 B free, unchanged)
- Space header: 424 B (was 392 B); SpaceRuntime: 96 B (was 88 B)
- No new SRAM1 or DTCM allocations (the hold crossfade counter `hx` is
  the former padding byte)

## ELF identity gates

- `elf_s099_check` gates still apply (retained from S099)

## S100 P1 (withdrawn)

The P1 investigation and implementation (fix A: remove hiss, fix D2:
makeup = 1/drive, fix H1: DC block) were rolled back entirely before P2.
D2 was withdrawn because it stopped high-feedback saturation from building
(the makeup divided the saturated ceiling). No code from P1 survives in P2.

## Out of scope (deferred from S100)

- `deg` raises small-signal loop gain by up to ×2 via the makeup
  `1/(1 + 2g)` (D2 withdrawn). At `deg` 127, unity for quiet signals at
  `fbk` 56. The self-oscillation ceiling is 10.5 dB lower than at `deg` 0.
  Both accepted.
- Hermite reads on the Delay's main heads: +35–39 instructions/frame, over
  the cap. Linear reads stay.
- 30 s `hld` decay was replaced by the `fbk`-driven growth law.

## Items carried from S099 (still open)

- S099 Fix 3 / §11 device test
- S099 P2 device matrices (R-S, REx, effect page, step edit, clx/alx)
- R-S low-frequency alias options E–H
- D-G5 at CPI > 1.4
- `#if DEV_MODE_LOGGING` audit
- ADV_2 boot 5 drain error
- Legato `leg` roll value
