# LXR-02 Firmware Port — Session Index

**Project**: STM32F765VIH6 port of LXR 0.37 drum machine firmware
**Repo**: `lxr02-037_port/` | **Log format**: `00x_SESSION_HANDOFF_LOG.md`

---

## Quick Reference — What's In Each Log

Keep entries concise — one line naming the general topic, not a comprehensive
list of changes. The Session Summaries section below provides the mid-level
detail; the individual log files (`NNN_SESSION_HANDOFF_LOG.md`) contain the
full implementation record. If a topic description exceeds roughly 30 words,
it belongs in the summary or the log, not here.

| # | Date | Source at end | Topic |
|---|------|----------------|-------|
| 001 | 2026-04-19 | `lxr02.tar.gz` | Hardware bring-up |
| 002 | 2026-04-21 | `lxr02_dannegger_enc.tar.gz` | LCD, quad encoders, menu stub, encoder direction |
| 003 | 2026-04-23 | `lxr02_enc_tim14_2khz.tar.gz` | Resource audit, 24-bit audio, encoder investigation |
| 004 | 2026-04-24 | `lxr02_enc_accel_v2.tar.gz` | TIM1 IC encoder (permanent), Dannegger algo, acceleration, rebound suppression |
| 005 | 2026-04-26 | `lxr02_reorganized.tar.gz` | Full menu port, preset load, display bugs, directory restructure |
| 006 | 2026-04-29 | `lxr02_knob_collapse.tar.gz` | Display race fix, encoder overflow bugs, endlessPots refactor, knob repaint collapse |
| 007 | 2026-04-30 | `lxr02_seq_dsp_prep.tar.gz` | Kit/globals save, DTCM linker, RNG port, compat shims, encoder asymmetry fix, memtest, screensaver, AudioCodecManager |
| 008 | 2026-05-04 | `lxr02_new_refactored.zip` | Audio buffer pipeline fix (SPSC queue), DSP voice bring-up (VLAs, RNG, LFO, FPU, -O2) |
| 009 | 2026-05-04 | `lxr02-037_port.tar.gz` | Refactor/consolidation: AudioCodecManager absorbed audioTest+sineBufferTest, lcd_diag functions, sdTest moved, stale files deleted |
| 010 | 2026-05-05 | `lxr02-037_port.tar.gz` (unchanged) | Architecture: SD blocking root cause, non-blocking SD ISR plan, ISR priority redesign |
| 011 | 2026-05-05 | `lxr02-037_port.tar.gz` (unchanged) | SD solution: asyncfatfs adoption, NB_FatFS rejected, FatFS fork rejected, full implementation plan |
| 012 | 2026-05-08 | `lxr02-037_port-02.tar.gz` | asyncfatfs implementation, preset_morph index 127 fix, HiHat VLA fix, sd_fsm EOF fix |
| 013 | 2026-05-08 | `lxr02-037_port-02.tar.gz` (unchanged) | DSP performance audit, I/D-cache+MPU enable, LFO kit load fix, kit save size fix (229B) |
| 014 | 2026-05-09 | `lxr02-037_port-02.tar.gz` (unchanged base) | Sequencer source import, button/menu + LED audit closure, frontPanelParser dispatcher wiring |
| 015 | 2026-05-09 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Sequencer/front-panel wiring fixes, seq_init, tempo math, PATGEN/Euklid LED+CLZ |
| 016 | 2026-05-10 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Parameter morph bring-up, morph final-pass scheduler, endless-pot deadzone/ghost fixes |
| 017 | 2026-05-11 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Full typed save/load, SD filesystem facade/reorg, canonical DSP/system timebase, CPU-use widget, UI/LED polish |
| 018 | 2026-05-12 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Sample flash loading, loop append loader, audio suspend/resume, filename display/sort |
| 019 | 2026-05-14 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Full MIDI/clock/jack implementation: USART3 interrupt-driven RX/TX, TIM2 timestamp counter, MidiRealtime ring, TIM3 sequencer timing owner, real CLK/RST jack backend, voice trigger pending ring, PAR_EXT_SYNC, CC1→MORPH, BAR1/BAR2 MIDI path, OUTPUT_DMA_SIZE corrected to 32 |
| 020 | 2026-05-14 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Slider audio path completion: direct mixer multiplier, always-on update, per-block interpolation, configurable log taper |
| 021 | 2026-05-16 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Audio jack-detect traced: OUT1L/OUT1R/OUT2L/OUT2R mapped to PD6/PD7/PB4/PB6; runtime model superseded in Session 025 |
| 022 | 2026-05-16 | `lxr02-037_port-02.tar.gz` (local changes; no new tarball) | Dither audit + 24-bit path upgrade: sample_mx_t widening at mixer/output stage, true 24-bit DMA pack, loudness regression fixed; dth global menu option planned but not yet wired |
| 023 | 2026-05-17 | local working directory `lxr02-037_port/` | CPU refactor + DSP hot-path cleanup: foreground front-panel service, 5kHz LCD, slider LUT, filesystem idle poll limit, oscillator interp budget, oscillator-only ITCM, combined sample/loop load, encoder residue fix, memory audit |
| 024 | 2026-05-21 | local working directory `lxr02-037_port/` | Copy/clear audit and fix: clear-mode encoder target select + execute, shift/copy release ownership, COPYCLEAR_AUDIT, README/MEMORY consolidation |
| 025 | 2026-05-23 | local working directory `lxr02-037_port/` | SD/FAT compatibility, stale globals/.all load policy, menu globals cleanup, CLK/RST correction, OUT jack-detect retained-state polling |
| 026 | 2026-05-25 | local working directory `lxr02-037_port/` | Load/save button glitch root-cause audit (fix pending menu.c); filesystem malformed-file name fallthrough fix (afatfs_feof pattern) |
| 103 | 2026-11-24 | local working directory, branch `dev-ph7-alkaline` | Katran drone/noise synth (8th type), dual full/half-rate core, short-label merge, stereo rotation, Colloid mono filter balance and paraphonic release hold |
| 104 | 2026-11-25/26 | local working directory, branch `dev-ph7-alkaline` | Tune-ups: step condition `!1-` and repeat wrap fix, track-button preview, Load/Save pot 1, MIDI Omni channel, DJ mode (centi-BPM/tap/nudge/jump), Tetrakt four track-7 decays, Tetrakt looped samples, one-shot LFO waves |
| 105 | 2026-11-26 | local working directory, branch `dev-ph7-alkaline` | Katran Part A rework: band filter, chaos 7→4 rows, per-oscillator types, label/page reorganisation, ring/FM modes, Osc 2 self-feedback (sidebands), output drive, step-synced rate with clock pull, ring crossfade fix, F3 after matrix |
| 106 | 2026-11-29/30 | local working directory, branch `dev-ph7-alkaline` | Pattern generators: type-agnostic engine, arpeggiator (Pattern + live MIDI), sustain/legato/release step specials, Scene-change crash fix, 64-bit automation mask, step multiple, HardFault capture |
| 027 | 2026-07-04 | local working directory, branch `dev-burst-reduction` | Main-loop burst reduction: chunked kit/all/performance sound apply; AUDIO_DMA_FRAMES left at 96 |
| 028 | 2026-07-05 | local working directory, branch `dev-burst-reduction` | frontPanelParser removed: direct Menu/Button/LED/Preset/MIDI/Pattern/Sequencer APIs; PatternData + Scene/Pattern introduced |
| 029 | 2026-07-06 | local working directory, branch `dev-burst-reduction` | Pattern storage ownership pass + Preset folder move: Sequencer raw pattern storage access removed, PatternData APIs expanded, `Core/Preset` moved to `Core/Scene/Preset`, staging/globals audits written |
| 030 | 2026-07-07 | local working directory, branch `dev-burst-reduction` | Phase 2 filesystem start: `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`, generated `SD_CARD/Kit`, `storageTypes.c/h`, directory-kit load from root `Kit/`, space/underscore numbered folder scan |
| 031 | 2026-07-09 | local working directory, branch `dev-burst-reduction` | One-pattern/8-bar bridge, STEP track settings, LED flash overlay, kit converter rebuild, morph VOICE mode, voice preview, per-track shuffle |
| 032 | 2026-07-10 | local working directory, branch `dev-burst-reduction` | Instrument parameter refactor follow-up: descriptor voice pages, Scene kit readthrough, runtime shapers, Slak load fix, instrument spec consolidation; Morph/mod/automation descriptor paths still broken |
| 033 | 2026-07-11 | local working directory, branch `dev-burst-reduction` | Phase 3 instrument runtime: LFO target/display/apply repair, LFO two-target expansion, descriptor Morph fix, per-voice Morph, Scene modulation targets, per-voice Morph modulation, docs/spec closeout |
| 034 | 2026-07-12 | local working directory, a development branch | Instrument Load completion: instrument registry flags, Choke/track-7 behavior, root Instrument pool/load UI, scene-aware Kit/Instrument load refinements, and staged transactional Instrument commit to eliminate stale modulation/runtime state |
| 035 | 2026-07-13 | local working directory, branch `dev-phase2-filesys` | Phase 3 Kit/Instrument Morph Load, LFO `self` storage, descriptor-domain LFO scaling, and new-format Kit Save to `Kit/` directories |
| 036 | 2026-07-14 | local working directory, development branch | asyncfatfs LFN/case expansion, File/Dir diagnostics, Kit Save repair, `000` slot policy, restored Kit load/save, and root Instrument Save |
| 037 | 2026-07-15 | local working directory, branch `dev-phase2-filesys` | FAILED TESTING: Morph save/load expansion and asyncfatfs rename/replace attempts left Kit Save unable to create/load usable Kit directories; consider rollback to Session 036 boundary or pre-LFN expansion |
| 038 | 2026-07-15 | local working directory, branch `dev-phase2-filesys` | Save/Load repair: recursive Kit overwrite, root Instrument Save repair, KitMrp/InstrumentMrp Save projection, Load/Save UI polish, asyncfatfs reference |
| 039 | 2026-07-16 | local working directory, branch `dev-phase2-filesys` | Scene and Bank directory bridge: Scene-owned mix settings, root Scene Save/Load, BankData, Bank boot/load/save, v2 draft pattern.pat, Dev Mode menu gate |
| 040 | 2026-07-18 | local working directory, branch `dev-ph3-fsfix` | Verified 16-Scene Bank/settings/compact targets, native exact AsyncFATFS cleanup, hardware-confirmed BnkL14 Bank Load repair, and 8-bit instrument parameters |
| 041 | 2026-07-19 | local working directory, development branch | Generalized one-cache `.hcindex` flow, Bank boot/index repair, post-save index refresh, SRAM closeout, and Session 042 preparation |
| 042 | 2026-07-25 | local working directory, development branch | HCNAMES authority, exact 81-byte musical identity, independent 9,000-byte cache/2,048-byte stage, selective Bank preservation, five asyncfatfs handles, Instrument `.hctmp` kit restore, and documentation recovery |
| 043 | 2026-07-25 | local working directory, development branch | Bitmap-only Pattern storage, 1,024-float slider LUT, tagged instrument runtime slots, transient PCM FLASH relocation, SRAM/DTCM reservation policy, and fresh memory manifest |
| 044 | 2026-07-28 | local working directory, branch `dev-ph3-autosave` with uncommitted load/save and boot-pacing changes | Cold-boot tagged-runtime/LFO repair, working runtime Bank Load and final index ordering, unified OK/OW command UI, and inconclusive intermittent-boot pacing experiment |
| 045 | 2026-08-02 | production source restored to commit `326a8a1` on branch `dev-ph3-autosave-retry`; later rejected code retained only as `*.failed` reference | Autosave A/B format and bounded parameter drain, single canonical dirty mask, Phase 1 scalar mutation hooks, settings/provenance persistence, boot splash ordering, and quarantine of the failed Phase 2 branch |
| 046 | 2026-08-10 | rollback boundary commit `c9807fa`; later Session 046 firmware experiments reset, documentation/SD fixtures remain in the working tree | Boot filesystem localization and failure transparency, duplicate-safe HCNAMES handling, accepted Phase 1 scalar coverage, working autosave lifecycle trace, and rollback-safe Session 047 reimplementation plan |
| 047 | 2026-08-10 | current working tree after bounded-CRC/boot-capture implementation | Bounded AutoSave CRC, missing-pair selector repair, trace arbitration, ASENSURE forensic capture, and focused hardware validation |
| 048 | 2026-08-11 | `/Users/bc/Helicase Project/Helicase-check-fs/Helicase`, intentional dirty worktree based on `63bdd6e` | HCNAMES source authority, source-free settings, immediate Instrument/InstrumentMrp AutoSave mutation marks, trace/exit repair, and hardware acceptance |
| 049 | 2026-08-12 | intentional dirty worktree on `dev-ph3-autosave-ph2` | Kit/Scene/Bank write-on-load markers; KitMrp and Scene accepted, Bank persistence/restore failure isolated |
| 050 | 2026-08-16 | intentional dirty worktree on `dev-ph3-autosave-ph2` | Scene Load facade acknowledgement and AutoSave publication |
| 051 | 2026-08-17 | intentional dirty worktree on `dev-ph3-autosave-ph2` | Scene Load HCNAMES exit flush, InstrumentMrp reversible `kit` row |
| 052 | 2026-08-18 | intentional dirty worktree on `dev-ph3-autosave-ph2` | Bank Load persistence and AutoSave scene-present mask |
| 053 | 2026-08-19 | intentional dirty worktree on `dev-ph3-autosave-ph2` | AsyncFATFS recursive-delete reimplementation, HCNAMES source-provenance failure |
| 054 | 2026-08-20/21 | commits `b9bdb92`, `0827b40` on `dev-ph3-autosave-ph3` | Recursive-delete root cause (Bugs #1-#5), HCNAMES source-on-save, trace diagnostics |
| 055 | 2026-08-21 | uncommitted on `dev-ph3-autosave-ph3` | Hardware-confirmed recursive-delete/HCNAMES fixes, Load-menu freeze fix |
| 056 | 2026-08-24 | commits on `dev-ph3-autosave-ph4` | AsyncFATFS LFN duplicate-creation fix, file-size fix, AutoSave page-exit expedite |
| 057 | 2026-08-28 | commits on `dev-ph3-autosave-ph4` | AutoSave Bank-identity handling, settings.cfg safe write, Bank Save rebuild |
| 058 | 2026-08-29/30 | commits on `dev-ph3-autosave-ph4` | Bank Load/Save speedup, stopped-playback fast drain, SD response-timeout fix |
| 059 | 2026-08-30/31 | commits on `dev-ph3-autosave-ph5` | AsyncFATFS directory initialization optimization, typed `.hcindex` validation and recovery |
| 060 | 2026-09-01/04 | commits on `dev-ph3-autosave-pre-overscope-apply` | AutoSave writer speedup, HCNAMES atomic safe-write/refreshed flag, source fields, AppleDouble filter |
| 061 | 2026-09-05/08 | commit `6642f4c` on `dev-ph3-autosave-ph6` | AutoSave boot readers (matching-winner and HCNAMES-authoritative), typed HCNAMES |
| 062 | 2026-09-09/10 | commit `7b3254b` on `dev-ph3-autosave-ph6` | Phase 4 dynamic Pattern storage: pool allocator, per-step specials, step-edit bridge |
| 063 | 2026-09-12 | commit `6bc4fb9` on `dev-ph4-pattern` | PAT4 v4 binary file format, Pattern Save/Load, HCNAMES 145-row expansion |
| 064 | 2026-09-12/14 | commits on `dev-ph4-pattern` | Per-Scene PAT4 A/B Pattern AutoSave, HCPR v2, boot restore, hardware accepted |
| 065 | 2026-09-15 | uncommitted on `dev-ph4-pattern` (base `87e275e`) | Step automation editing (Method 1) and sequencer playback |
| 066 | 2026-09-15/16 | uncommitted on `dev-ph4-pattern` (base `87e275e`) | VOICE-page held-step automation overlay (Method 2) |
| 067 | 2026-09-18 | uncommitted on `dev-ph4-pattern` (base `87e275e`) | Pattern Stack Service: unified pool mutation dispatcher, publication ordering fix, dtype offset bug fix |
| 068 | 2026-09-19 | commit `613f466` on `dev-ph4-5-fixes` | Front-panel event ring rebuild, played-Pattern mirror fix, per-track sequencer length fix |
| 069 | 2026-09-20 | commit `9627f70` on `dev-ph5-effects` | Pattern Stack Service bounded CPU convergence: non-semantic maintenance, trailing-slack reservation, reactive compaction, finite repair epoch, O(1) dirty predicate, quiet window scheduling, shared background CPU budget |
| 070 | 2026-09-22/25 | commit `e3ae961` on `dev-ph5-effects` | Systems fitness pass: Makefile `-MMD -MP`, Load/Save revision (LSR-01..04), probability gating, Scene automation targets, LED layer bitmap, Scene automation runtime overlay |
| 071 | 2026-09-25/26 | `dev-ph5-effects` (S071 closeout) | Per-Scene voice-edit masks, base-independent LFO voice-Morph, Scene superpage live display, LED chase and LFO target-voice fixes |
| 072 | 2026-09-27/28 | `dev-ph5-effects`, HEAD `58569ae` + uncommitted Steps 9–11 | Phase 5 Effects bus: registry, `flt`, FX bus/fader modes, `.fx` v2 + HCNAMES 161, Effect page, FX sequencer, Effect automation/LFO, edit-mask gate/fan-out |
| 073 | 2026-09-28/29 | `dev-ph5-effects`, HEAD `692abf8` + uncommitted closeout edits | Program flash 480 → 736 KiB, Load:[Samples] restored, DSP CPU refactor (about 10 % worst case), `tools/dsp_test` bench |
| 074 | 2026-09-29/30 | `dev-ph5-effects`, HEAD `50610dd` | Effect-page underlines, CrumpBit (first arena Effect), master bus compressor, `xfd` fader mode, AutoSave torn-record fix |
| 075 | 2026-10-01/03 | `dev-ph6-copyclear`, HEAD `76aef20` | Phase 6 copy/clear (`Core/Menu/CopyClear/`), `srt` retired, F1/F2 hardware follow-ups, morphable FX send, automation-priority fix |
| 076 | 2026-10-06 | `dev-ph6-cleanup`, HEAD uncommitted | Scene parameter automation override clear rules; LFO Scene-reset retrigger and phase-offset scaling fix; copy/clear morph additions; reload scene, bar chaselight, SHIFT+SELECT pattern length |
| 077 | 2026-10-08 | `dev-ph6-cleanup`, HEAD uncommitted | Background Scene region (17th `pat_background_region`), copy snapshot migration, per-track Scene playback, blank menu after load fix, Scene morph fan-out correction, bar-to-step copy, PERF mode morph automation underline |
| 078 | 2026-10-08/10 | `dev-ph6-cleanup`, P1 `0c23def`, P2+P3 `b537e6f`, P4 uncommitted | Continuous per-track step scale (Q8.8 DDA), shuffle, run modes, track Morph/automation, STEP multi-step editing, held-step overlay, underline/clear fix, run-mode remediation |
| 079 | 2026-10-10 | `dev-ph6-cleanup`, HEAD uncommitted | Step trigger conditions (37 → 39 entries), per-step roll/rhythm/fill, micro-timing; P2 remediation: step-button toggle, scroll marker, rhythm presentation, roll fill duck; SD_CARD v1 → v2 conversion |
| 080 | 2026-10-10/11 | `dev-ph6-cleanup`, `4869a98` | PERF performance surface: looper, BAR VOICE-trigger overlay, SHIFT+REC menu, Scene queue/change division, Scene chaining, loopable tracks |
| 081 | 2026-10-12/16 | `dev-ph6-cleanup`, `2a0fd86` (logged after S082) | Live record and live erase, step reset rule, R12/R13 automation priority, 96-PPQ roll table, linear automation ramps (`asm`), loop while record, VOICE bar pulse |
| 082 | 2026-10-16/20 | `dev-ph6-midi`, `8a83df0` | Load/Save cleanup, Bank Replace/Merge, background Bank load through Scene 17, work while loading |
| 083 | 2026-10-21/22 | `dev-ph6-midi`, `bbea23f` | MIDI rework: `Core/MIDI/` rebuild, note map, MIDI writes as menu edits, NRPN, MIDI Learn (`midilrn.cfg`), PC/CC0, Continue/SPP, transmit; track `ch`/`nte` `off`, CC2 = BAR overlay, `pv<`/`pv>` |
| 084 | 2026-10-22/26 | `dev-ph6-midi`, `f2b80a9` | Roll fix-up, time-window roll engine, PERF/MIDI overlay rolls, per-track recorded spans, external clock interpolation; LXR1/LXR-02 import tools closed |
| 085 | 2026-10-27 | `dev-ph7-voice_expansion`, `6bfa389` | Drum osc2 mod modes `snc`/`rng` under no-CPU-increase rule; mod envelope and `rng` depth ramp; S086 type-expansion plan |
| 086 | 2026-10-27/28 | `dev-ph7-voice_expansion`, `e67879e2` + uncommitted | Stock table waves `Re3`/`Sw3`; continuous oscillator `pos`; mixer hot-loop gate; S087 sample/wavetable plan |
| 087 | 2026-10-28/29 | `dev-ph7-voice_expansion`, uncommitted on `f3805478` | Oscillator `typ` row (`wav`/`smp`/`slp`/`wtb`), sample flash catalogue v2 + installer, step-automation order fix (D6), Q20.12 sample/wavetable readers, `pos` on samples, modulator `s`/`l`/`w` entries, one-shot sample mod oscillators, transient click sample list, display/naming corrections, MEMORY.md refactor |
| 088 | 2026-10-29 | `dev-ph7-voice_expansion`, uncommitted on `80029d31` | Oscillator run modes `rst`/`fre`/`itp` (P0); fader zipper fix with block-rate one-pole smoothing (P1); float-through distortion for retrigger HF puff (P1) |
| 089 | 2026-10-30 | `dev-ph7-voice_expansion`, uncommitted on `d944c87f` | Per-instrument SRR enable (P0); voice chain architecture + WFd wavefolder chain with 8 fold types (P1/P2); Drum FM depth ramp efficiency −9 instr/sample on 3 dearest carriers (P3); CPU at ceiling (binding) |
| 090 | 2026-10-31/11-01 | `dev-ph7-voice_expansion`, uncommitted on `7f8b5d07` | Load/Save speed-up: RAM instrument snapshot replaces `.hctmp` (P1); mirror-served `.hcnames` reads, index reuse, type-step cancel (P1); AutoSave settle stage 13 + Load/Save drops AutoSave (P2); defect corrections — Save names, input lock, Scene Save freeze from FAT directory bloat, boot-time directory tail trim (P3); batch ticking 15 µs/500 µs, runtime watchdog 12 s every build, trace `w` owner (P5) |
| 091 | 2026-11-04/06 | `dev-ph7-voice_expansion`, uncommitted on `5c9a92f9` | CrumpBit sub-type expansion (dly/cmb/pit/grn/rvb), granular rework, efficiency pass to 170-cap, labels hook, parameter cleanup |
| 092 | 2026-11-07/08 | `dev-ph7-voice_expansion`, HEAD `3abaece5` (no code changes) | Alkaline (TB-303) pre-implementation: plan (P0), ngspice circuit models of VCO/Q8 (P1), VCF diode ladder (P2), VCA/VEG (P3), control network + end-to-end run (P4), DSP equations with golden and real-time solvers validated against SPICE (P6) |
| 093 | 2026-11-08/10 | `dev-ph7-alkaline`, HEAD `1ea13d41` | Alkaline (TB-303) firmware implementation: C engine from DSP model (P0), overhead reductions B-R/B2R (P1/P2), kernel + control prep Re3/Sw3 removal (P3), firmware integration phases 1–2 (P4/P5), parameter tweaks attack/decay/resonance×1.5/drive×16/pos (P6), FAILED wavetable+samples (P7), wavetable reassessment with catalogue v3 8-bit removal and interpolation-slot blend (P8); device-tested and passing |
| 094 | 2026-11-11/12 | `dev-ph7-alkaline`, HEAD `264c1e34` | Voice DSP adjustments (crash removal, PWM osc type, Alkaline VCA overdrive/tone, LFO sync fix), SRAM D-cache discovery (MPU S-bit), cycle budget, memory allocation speed-ups, PWM position law fix |
| 095 | 2026-11-12/20 | `dev-ph7-alkaline`, HEAD `dd81f19c` | P1: Space group effects (Delay/Reverb/Echo) with elastic seating, feed-through, drain-into-OFF, slot lock; P2: Colloid instrument (6th type, Basic, 12 oscillators, pair loops, TPT SVF); P3: Colloid follow-ups (filesystem fix, 4 PWM forms, pitch slew, intervals, filter redesign, post drive/tone); P4: StereoFilter removal, Space mix removal, compressor/drive improvements |
| 096 | 2026-11-15/20 | `dev-ph7-alkaline`, HEAD `85c24c7c` | P1: Tetrakt 7th instrument (four-layer sample player, Basic, fused read, space stage S1+W2, host tests, device probe); P2: Instrument fixes (Delay/Echo linear interpolation, Colloid filter envelope range, UBP/off filter types, spatializer ranges, PWM gliding fix, compressor duck easing); P3: Colloid gate C1, pitch envelope C2a, noise source C2b, wavetable scan `wts` C2c, MIDI note-mode module M, paraphonic MIDI C3, channel pressure Learn C4, Tetrakt MIDI layers T1; assessment and targeted fixes |
| 097 | 2026-11-17/18 | `dev-ph7-alkaline`, HEAD `85c24c7c` (committed after S097) | P0: Program flash assessment (SOM archived −8,536 B, stale comments fixed); P1: menu/semantics refactor (`menuPages` −2,040 B, name tables −1,160 B, descriptor labels as indexes −3,032 B, filesystem clones −984 B, value formatters −288 B); P2: `-Os` cold sources + cold-last link order (−11,676 B default; `FS_OS=1` −47,916 B tried/reverted); P3: filesystem probe, Scene Load stumble fix (load-apply mask), OK drop fix (held OK replay), Pattern realign on playing-Scene Load, Bank replace Save mask fix, boot notice text/underrun fix, background budget 3 % |
| 098 | 2026-11-18 | `dev-ph7-alkaline`, uncommitted on `85c24c7c` | P1: Scene switch corrections — per-track identity-based switching (identical tracks/slots/Effect continue untouched; changed tracks get per-track reset, realign, change mark; shared X-macro field lists with Scene 17 copy; masked modulation rebind; `'x'` DEV trace; host test `scene_identity`); P2: Scene and Pattern Loads through Scene 17 (`pm_bg_kind`, background machine phases for all three Load kinds, availability session, copy/clear waited not dropped); T3: Scene 17 mode LED (fast-blink whenever Scene 17 exists). +3 B SRAM1, +3,752 B flash (`FS_OS=1`). Assessment applied (F1 carry_rebind guard, F2 comment fix). Device matrices remain |

---

## Session Summaries

### 001 — Hardware Bring-up (2026-04-19)
Full peripheral confirmation on physical hardware: LCD, LEDs, buttons, encoders, sliders, both audio DACs (I2S2/I2S3, CS4344), MIDI DIN TX, USB MIDI, CLK/RST jacks. Clock brought to 216MHz. Key discoveries: EXTI_IMR must be cleared before sysclk_init (bootloader leaves EXTI4/5 armed); DCD_DevConnect() needed explicitly for USB (VBUS sensing disabled for ADUM3160). SD card SPI noted as working — **later found to be a false positive** (PA8=CS was wrong; CMD0 0x00 was 74HC165 driving MISO low).
- **Find here**: IRQ numbers, clock config, EXTI_IMR rationale, USB init order, pin confirmations

### 002 — LCD, Quad Encoders, Menu Stub (2026-04-21)
Non-blocking LCD driver (TIM7, 10kHz, 128-entry SPSC ring). Quad encoder RV1-4 rewritten as atan2-based delta tracking (analog sine/cosine, not Gray code). frontPanelParser audit. Menu stub with dirty-flag repaint. Encoder direction fixed (A/B swap). Algorithm at this point: GRAY table lookup — **later replaced in Session 4**.
- **Find here**: TIM7 LCD driver design, atan2f(b,a) argument order rationale, menu_dirty flag pattern, lcd_init ordering

### 003 — Resource Audit, 24-bit Audio, Encoder Investigation (2026-04-23)
Flash/RAM budget established. 24-bit I2S confirmed: SPI_DR is always 16-bit even in 24-bit mode; DMA uses int16_t MSW+LSW pairs. Encoder hardware traced: PE13/PE14 have external 10kΩ pull-ups (no internal pull). Eight encoder approaches tried and documented. Final for this session: bare Dannegger in TIM14 at 2kHz — **superseded in Session 4**. Hardware map corrected (R73/R74 = 1kΩ series, R75/R76 = 10kΩ pull-ups, no filter caps).
- **Find here**: Flash sector layout (initial), 24-bit I2S DMA rationale, encoder hardware trace, PE13/PE14 pull-up confirmation

### 004 — TIM1 IC Encoder, Acceleration, Rebound Suppression (2026-04-24)
**Permanent encoder solution**: TIM1 Input Capture on CH3/CH4 (PE13/PE14 as AF1), ICxF=0xF hardware filter (32-sample silicon debounce). LUT state machine tried then abandoned (val>>2 asymmetry). Dannegger difference algorithm adopted with `last = new & 3` seed. Phase-offset seed `(new+3)&3` tried and discarded. Acceleration: 8-entry timestamp circular buffer, 1×–4× linear multiplier, 100ms decay. Rebound suppression: `ts_dirs[]` majority-direction check. Sessions 4 and 4b merged into this log.
- **Find here**: TIM1 IC configuration, why LUT was abandoned, why (new+3)&3 is forbidden, acceleration constants, ts_dirs[] design

### 005 — Full Menu System, Preset Load, Display Fixes (2026-04-26)
Complete menu port: all voice pages, global/MIDI page, load/save page. Preset load (kit + globals from SD). Display bugs fixed: active param indicator (upr_three), scroll sign (checkScrollSign), edit mode entry (btnClicked), MODE4 mapping (BUT_MODE1-buttonNr formula), SELECT sub-page switching. LCD cursor for save page name editing. Encoder seed corrected to `last = new & 3`. quadEnc renamed to endlessPots. Directory restructured. `while→if` in buttonHandler_processEvents (intentional — documented). Known issue at end: display desync on rapid SELECT presses — **resolved in Session 6**.
- **Find here**: Menu architecture, BUT_MODE1=31 offset formula, why while→if is intentional, load/save page memset fix, directory structure

### 006 — Display Race Fix, Encoder Overflow, EndlessPots Refactor (2026-04-29)
**Display corruption root cause**: `lcd_q_count` shared RMW race (ldrb/adds/strb non-atomic). Fixed with head/tail-only SPSC ring — no shared counter. Setcursor now emitted unconditionally before every data write. Three encoder acceleration bugs fixed: uint8 wrap on fast spin (int16 saturating add), load/save underflow (same fix), rebound amplified by acceleration (ts_dirs[] majority check). EndlessPots: volatile struct split, compound-literal macros replaced, hot-path init guard. RV1-4 knob repaint collapse (menu_knobs_dirty flag). **Two failed approaches documented**: TIM7 idle gating (wakeup race → freeze), broad repaint coalescing (lag and freeze). SD card confirmed on bit-bang GPIO — all SPI1 contention concerns from Sessions 1-4 are moot.
- **Find here**: lcd_q_count race explanation, SPSC ring design, int16 saturating add pattern, why TIM7 gating is forbidden, why broad coalescing is forbidden, SD pin confirmation (PC12/PD2/PC8/PD0)

### 007 — Save Logic, DSP Prep, Encoder Asymmetry Fix, Memtest, Screensaver (2026-04-30)
Kit save (.SND) and globals save (.GLO) implemented and verified. Latent uint8_t loop counter bug fixed in preset_loadGlobals. DTCM linker section (.dtcm/.dtcmz) with INDTCM/INCCM macros. F765 RNG ported (bare register, direct write, no StdPeriph). Compat shims (stm32f4xx.h, full MidiMessages.h, frontPanelParser stubs, globals.h, SeqStep.h). uint32_t systick_ticks added alongside time_sysTick. **Encoder firing asymmetry fixed**: val>>2 was floor division on negatives (CCW fired on 1 transition, CW needed 4) — replaced with round-toward-zero divide. Flash sector layout probed by memtest (sectors 5-11 BLANK, app in sector 2, single-bank). Screensaver ported. CGRAM custom character support. AudioCodecManager reshaped to interrupt-driven double-buffer model. Boot splash added.
- **Find here**: .SND/.GLO file format, DTCM placement, systick_ticks vs time_sysTick rationale, round-toward-zero divide explanation, flash sector layout, memtest safety analysis, bCurrentSampleValid → SPSC queue transition

### 008 — Audio Buffer Pipeline Fix, DSP Voice Bring-up (2026-05-04)
**Audio glitch root cause**: `ready_slot` scalar overwritten by second render before ISR consumed first — non-atomic `ready_count` RMW corrupting queue. Fixed with 2-entry SPSC head/tail queue (no shared counter). ISR signalling: both HT and TC fire `pack_audio_half`. Pipeline verified via systematic `sineBufferTest` isolation. `bCurrentSampleValid` superseded by `audioCodec_queueFreeSlots()`. All DSP voices brought up: **VLA stack corruption** in Snare (`transBuf[size]`) and Cymbal (`mod[size]`, `mod2[size]`) silently corrupted all voices — fixed with `static [...OUTPUT_DMA_SIZE]`. **RNG bugs**: `RCC_AHB2ENR` at wrong address (0x40023830 = AHB1ENR; correct 0x40023834), `RNG_CR |=` RMW on unpowered peripheral (→ AHB stall → underruns; fixed with direct write). `GetRngValue()` changed to `int16_t`, cast required at every call site. LFO noise normalization fixed (was dividing by 0xffffffff → near-zero). FPU explicitly enabled in sysclk_init (CPACR). Makefile changed to -O2. Result: 78 startup underruns, stable thereafter.
- **Find here**: SPSC queue design, why ready_count was removed, VLA prohibition rationale, RCC_AHB2ENR correct address, RNG_CR direct-write rationale, GetRngValue cast requirement, LFO noise divisor, FPU CPACR enable, -O2 requirement

### 009 — Refactor and Consolidation (2026-05-04)
Pure refactor — no behaviour changes. `AudioCodecManager.c` absorbed `audioTest.c` and `sineBufferTest.c` into a 10-section documented structure. `audioCodec_init()` is now the single hardware entry point. `CodecInit()` retained as no-hardware legacy wrapper. `audioCodec_renderSineBlock()` absorbed from sineBufferTest. Both DMA ISRs definitively in AudioCodecManager.c. `lcd_diagDisplayInt()` and `lcd_diagDisplayFloat()` added (no printf, bare-metal safe; float format: `LABL: +0.00000E0`). `sdTest.c/h` moved to `Core/Hardware/SD/`. `main.c` TEST FUNCTIONS block added (commented out) with sine test and SD test, each with usage notes. All stale copy/backup files deleted. `random.c` comments updated to document the AHB2ENR address fix and RNG_CR direct-write rationale. Repository renamed to `lxr02-037_port`.
- **Find here**: AudioCodecManager section map, lcd_diagDisplay format spec, sdTest_tick() 1-second blocking wait note, plli2s_init HSERDY guard explanation, Stream 4/7 sync drift limitation

### 010 — Architecture: SD Blocking, Non-blocking SD ISR Plan, ISR Redesign (2026-05-05)
Pure fact-finding and design session — no code written, tarball unchanged. **Root cause of post-kit-load underruns identified**: `preset_loadDrumset()` and `preset_saveGlobals()` call blocking FatFS operations from the main loop. `f_open` blocks 1–50ms; render budget is 2.18ms. Hardware SPI remapping investigated and confirmed impossible (all viable SPI peripherals taken, SPI5/6 on unbonded TFBGA100 pins). DSP-in-DMA-ISR approach proposed and rejected (hard 2.18ms ceiling, system locks on overrun — no graceful degradation). SD-chunking-in-main-loop proposed and rejected (f_open is one FatFS call that still blocks for its full duration). **Agreed architecture**: non-blocking SD FSM on TIM5 ISR (priority 6), with byte-pump at SPI layer and explicit FSM states replacing all SD busy-wait loops. Three-session plan established. BAR1/BAR2 race condition (voiceControl_noteOn/Off called from main loop touching DSP state) identified as latent bug. Internal DAC non-use on PA4/PA5 documented. TIM6_DAC_IRQHandler name explained. Revised NVIC priority table designed.
- **Find here**: Why hardware SPI is impossible on this board, why DSP-in-ISR is wrong, why main-loop chunking is insufficient, non-blocking SD ISR architecture, target NVIC priority table, TIM6/DAC shared IRQ explanation, internal DAC PA4/PA5 conflict warning, BAR1/BAR2 race condition, encode_read4 TIM1/TIM6 preemption issue, pre-Session-17 96-frame hardware timing budget calculation

### 011 — SD Solution: asyncfatfs Adoption, Implementation Plan (2026-05-05)
Design and planning session — no code written, tarball unchanged. **Original LXR SD architecture analyzed**: two-MCU design — AVR owns SD and trickle-feeds parameters to STM32 via UART; STM32 mainboard has SD access only for sample upload (halts audio first, never concurrent SD+audio). **FatFS blocking surface fully traced**: 28 disk_read/disk_write sites across ~20 functions, up to 6 levels of call nesting. Forking FatFS for async conversion estimated at ~20 functions × manual state machine conversion — high risk, high LOC. **NB_FatFS evaluated and rejected**: C++ with heap allocation, lambdas, no _FS_TINY, no FAT16, 9500 lines, designed for hardware DMA callbacks. **asyncfatfs (Betaflight/Cleanflight) adopted**: ground-up FAT16/FAT32 reimplementation, pure C, polling FSM with 8-sector LRU cache, 3700 lines, battle-tested on STM32F4/F7, no heap, fixed file pool. Main-loop polling chosen for initial implementation (ISR migration path preserved for future). Detailed pseudocode written for every new and modified file.
- **Find here**: Original LXR two-MCU SD architecture, FatFS blocking call graph, NB_FatFS rejection rationale, asyncfatfs adoption rationale, asyncfatfs directory/file map with line-by-line notes, sdcard_lxr02.c shim pseudocode (state machine for bit-bang sector transfers), sd_fsm.c pseudocode (high-level operation sequencing), presetManager rewrite pseudocode, kitBrowser rewrite plan, main.c boot sequence pseudocode, Makefile changes, RAM budget (~5.6KB), ISR vs main-loop polling analysis, burst size options (A/B/C/D documented)

### 012 — asyncfatfs Implementation + Bug Fixes (2026-05-08)
Full asyncfatfs integration implemented and verified on hardware. New files: `sdcard_lxr02.c` (SD card driver shim, state machine over bit-bang SPI, 16 bytes/burst), `sd_fsm.c` (operation state machine: LOAD_KIT, SAVE_KIT, LOAD_GLOBALS, SAVE_GLOBALS, SCAN_KITS, LOAD_NAME), `asyncfatfs.c/h` + `fat_standard.c/h` + `sdcard.h` (upstream library with LXR-02 modifications). Rewrote `presetManager.c` (async via sd_fsm, preset_status_t polling), `kitBrowser.c` (async via sd_fsm), `menu.c` (added `menu_pollPresetStatus()` for deferred post-load work). Boot sequence reordered: all SD ops complete before `audioCodec_init()`. ChaN FatFS removed from build. **Four bugs found and fixed**: (1) `preset_morph()` index 127 causes uint16 underflow in `midiParser_ccHandler` → wild write to `midiParser_originalCcValues[65536]` — memory corruption on every kit load since Session 7/8, masked by BSS layout luck. (2) HiHat VLA stack corruption — `mod1[size]`/`mod2[size]` in `HiHat_calcSyncBlock()` missed in Session 8 VLA sweep, masked because boot kit hi-hat produces no sound. (3) sd_fsm read hung at EOF for short .SND files (<END_OF_SOUND_PARAMETERS bytes). (4) FSM collision: `preset_loadName()` blocked subsequent `preset_loadDrumset()` on load page.
- **Find here**: asyncfatfs integration details, sdcard_lxr02 shim design (why SD_sendCommand can't be used — CS deassert), sd_fsm operation phases, preset_status_t state machine, menu_pollPresetStatus design, boot sequence ordering, preset_morph index 127 overflow root cause and fix, HiHat VLA root cause (why boot kit masked it), EOF handling for short .SND files, FSM single-operation constraint, BSS-layout-dependent corruption investigation

### 013 — DSP Performance Audit, Cache/MPU Enable, LFO Kit Load Fix (2026-05-08)
Full DSP pipeline audit (DSP_AUDIT.md) answering 10 questions about underrun causes, with 15-item prioritised action list. I-Cache enabled, D-Cache enabled with MPU (Region 0: 1MB WT for all SRAM, Region 1: 4KB Strongly-Ordered for DMA buffers). DMA buffers placed in .dma_nocache linker section; audioOutBuffer moved to DTCM via INDTCMZ. -Ofast for DSP files, -flto added (user). **LFO kit load bug**: PAR_VOICE_LFO1-6 values not reaching modulation targets during kit load. Root cause: `frontPanel_sendData()` for CC_VELO_TARGET/CC_LFO_TARGET was inadequate in merged single-MCU context. User fix: `preset_sendModTarget()` in presetManager.c calls `modNode_setDestination()` directly, bypassing frontPanel_sendData roundabout. Agent-written parameterArray population (PAR_VOICE_LFO/PAR_TARGET_LFO → &parameter_values[]) was kept but was not the fix. **Note**: preset_sendModTarget has a missing `break` between CC_VELO_TARGET and CC_LFO_TARGET cases (fall-through bug).
- **Find here**: DSP audit questions/answers, I-cache/D-cache/MPU configuration, .dma_nocache linker section, DTCM placement, -Ofast DSP Makefile rule, PAR_VOICE_LFO kit load root cause, preset_sendModTarget design, ResonantFilter double-literal locations, DrumVoice VLA location

### 014 — Sequencer Import + Front-Panel Audit Closure (2026-05-09)
Session focused on integration parity and documentation closure. `Core/Sequencer/` now carries original-LXR `sequencer.c/.h`, `EuklidGenerator.c/.h`, `SomData.c/.h`, and `SomGenerator.c/.h`, while `sequencer_.c/.h` is retained as a legacy reference copy. `BUTTONHANDLER_MENU_AUDIT.md` and `LED_AUDIT.md` were closed with results docs (`BUTTONHANDLER_MENU_AUDIT_RESULTS.md`, `LED_AUDIT_SUMMARY.md`). `Core/MIDI/frontPanelParser.c` was expanded from mostly no-op behavior into an explicit local dispatcher for the button/menu/LED protocol traffic, with remaining SOM/trigger/euclid backend gaps marked as intentional `_SEQUENCER_ADD_SPIKE_` no-ops pending backend linkage in this build target.
- **Find here**: sequencer source import scope, audit closure status, parser mediation behavior, remaining backend no-op branches

### 015 — Sequencer Front-Panel Fixes + Timing + PATGEN (2026-05-09)
Session 15 closed the root sequencer audit files and fixed the hardware-reported regressions after the Session 14 import. Reverse sequencer LED/SEQ feedback now uses `seq_notifyFront()` and `SeqLedState`; Euclid/SOM/copy-clear paths are wired; `BUTTON_TIMEOUT` is corrected to 500ms; `seq_init()` runs at boot so default sub-steps/probability/volume exist; sequencer tempo math was temporarily moved to milliseconds on the 1kHz port tick (restored to canonical 4kHz `systick_ticks` in Session 17); PATGEN main-step LEDs refresh after generation; and the Euklid front-stacking bug was fixed by restoring ARM `__CLZ(0) == 32` semantics in the CMSIS shim.
- **Find here**: reverse SEQ_CC direction collision, SeqLedState LED bridge, missing seq_init root cause, 4x slow tempo math, future sequencer jitter audit, PATGEN LED refresh, __CLZ zero-input/Euklid dependency, audit consolidation

### 016 — Parameter Morph + Endless-Pot Ghost Fixes (2026-05-10)
Session 16 implemented original-LXR parameter morph as a rate-limited front-panel CC dump with original interpolation, mod-target protections, index-127 skip, and a no-cache generation scheduler that guarantees a complete final pass at the latest morph value. It also fixed `preset_sendModTarget()` velocity fallthrough. RV1-RV4 analog endless pots gained raw A/B snapshot baselines, page-change rebaselining, post-delta rebaselining, `PAR_MORPH`-only double angular speed, and pre-delta false-start cancellation; `ENDLESS_POT_DEADZONE` is now 20.
- **Find here**: original morph behavior, parameters2[] placeholder, no morph skip cache, transient waveform final-pass bug, mod-target skip rules, endless-pot baseline/deadzone state, PAR_MORPH-only double speed, BPM drift diagnosis, audit consolidation

### 017 — Save/Load Completion, Timebase, CPU Widget (2026-05-11)
Session 17 completed the load/save backend for kits, morph kits, patterns, performances, all-files, and globals; reorganized `Core/Hardware/SD/` behind `filesystem.c/h`; removed obsolete FatFS/test leftovers; restored canonical 236-byte `.snd` saves with short-kit zero-fill; implemented direct streaming `.pat`, `.prf`, and `.all` serializers; fixed load-page empty-slot and async-name races; restored canonical "Loading pattern" UI behavior; split the audio hardware buffer (`AUDIO_DMA_FRAMES=96`) from the canonical DSP/control block (`OUTPUT_DMA_SIZE=16`); restored `systick_ticks` to the original 4kHz mainboard timebase while keeping TIM6 `time_sysTick` at 1kHz for UI/service work; added a DWT-based Global `cpu` widget; polished boot splash/screensaver behavior; and fixed PERF/VOICE SELECT LED repaint edge cases.
- **Find here**: filesystem facade/filetype registry, `.snd` 236-byte canonical behavior, short-kit zero-fill, morph-kit load/save semantics, `.pat`/`.prf`/`.all` container layouts, load/save UI races, 16-frame DSP sub-blocks, 4kHz SysTick split, DWT queue-free CPU-use meter, boot splash/screensaver LCD on/off, PERF queued-pattern LED behavior, VOICE subpage LED behavior

### 018 — Sample Flash Loading, Loop Append, Audio Resume (2026-05-12)
Session 18 implemented user sample loading from SD into flash. The linker now reserves sectors 6-11 (`0x08080000-0x081FFFFF`) for sample storage; `sampleFlash.c/h` provides guarded F765 erase/program helpers; `SampleMemory.c/h` now scans and caches 120 metadata/display-name entries with loop flags; `Load:[Samples ]` wipes/reinstalls accepted WAVs from `/samples`; `Load:[SampLoop]` appends looped WAVs from `/loops`; the menu shows compact `s01`.. labels and full filename-derived 8-char names; and `AudioCodecManager` gained suspend/resume that hardware testing confirmed returns audio after sample load. User verified normal sample load sounds good. Big caveat: `SampleInfo.size` is 32-bit metadata now, but oscillator indexing still uses the legacy `phase >> 17` path, so true long-sample playback remains unfinished.
- **Find here**: sample flash linker reserve, sampleFlash sector guards, SampleMemory 120-entry metadata/name tables, `/samples` full install, `/loops` append loop install, mono 16-bit 44.1kHz WAV validation, whole-filename lexicographic LFN sort, first4+CGRAM0+last3 display-name abbreviation, audioCodec_suspend/resume, long-sample playback caveat

### 019 — MIDI, Clock, and Trigger-Jack Implementation (2026-05-14)
Session 019 implemented all outstanding MIDI, clock, and jack phases from AUDIT-CLOCK-MIDI.md. USART3 RX/TX is now fully interrupt-driven with dual TX FIFOs (realtime priority + normal). TIM2 is initialised as a shared free-running 1 µs timestamp counter. A new `MidiRealtime.c/h` provides a 32-entry timestamped SPSC ring for MIDI_CLOCK/START/CONTINUE/STOP, pushed in the USART3 and USB ISRs. TIM3 (4 kHz, IRQ29, priority 2) is the new sequencer timing owner: it drains the realtime ring, drains jack events, and calls `seq_tick()` — removing all three from the main loop. Real trigger-jack backend replaces the PD3 diagnostic: PC13 CLK OUT, PD4 CLK IN (EXTI4), PD5 RST IN (EXTI9_5). Voice triggers from MIDI, BAR1/BAR2, and sequencer are deferred through a 32-entry pending ring and drained at the audio render boundary, eliminating the BAR1/BAR2 DSP race. New `PAR_EXT_SYNC` (SyncInpt) replaces the old BPM=0 external-sync toggle. AUTO mode priority: jack > DIN MIDI > USB MIDI > internal. CC1 on the global MIDI channel controls MORPH; the current descriptor/morph target conversion is 0..126 -> value * 2, 127 -> 255. BAR1/BAR2 record through the full MIDI note path using assigned/default voice note numbers (Drum1=36..Drum7=42). `OUTPUT_DMA_SIZE` corrected to 32 (was 16). Build verified; full hardware bench testing is the next step.
- **Find here**: TIM3 sequencer timing owner, TIM2 timestamp counter, MidiRealtime ring design, dual TX FIFO, voice trigger pending ring and audio-boundary drain, EXTI4/EXTI9_5 jack backend, PAR_EXT_SYNC AUTO priority logic, CC1→MORPH mapping and double-fire fix, BAR1/BAR2 MIDI path with assigned note lookup, OUTPUT_DMA_SIZE=32 correction, startup vector table updates (IRQ10/23/29/39); see Session 025 for current RST IN semantics

### 020 — Slider Mixer Multiplier + Taper (2026-05-14)
Session 020 completed the full slider audio-path audit and moved RV5–RV10 to a dedicated mixer-stage gain multiplier architecture. Sliders now update `slider_vol[]` continuously from ADC DMA with deadzone clamping and configurable log taper mapping, while base voice volume (`voice.vol`) remains fully owned by preset/morph/LFO/MIDI modulation. The mixer applies `slider_vol[i]` as a post-voice multiply for each voice block before routing, and slider zippering was reduced by per-block gain interpolation (`last_gain -> current_gain`). Build verified; hardware listening test reported substantial zipper reduction. The audit doc (`SLIDER_AUDIT.md`) was updated to reflect final implemented behavior and synced to `/Users/bc/Downloads/SLIDER_AUDIT.md`.
- **Find here**: `adcPots.c` slider path rewrite, decoupling from `voice.vol` and parameter system, mixer-stage per-voice multiplier, per-block gain interpolation, configurable `SLIDER_LOG_TAPER_DB`, updated audit checklist and architecture notes

### 021 — Audio Jack Detect Trace + ISR Integration (2026-05-16)
Session 021 completed rear audio jack-detect tracing and confirmed the physical mapping: OUT1L=PD6, OUT1R=PD7, OUT2L=PB4, OUT2R=PB6. The original Session 021 runtime integration was later superseded by Session 025: all four jack-detect pins are now retained state sampled by the 500Hz foreground service, and PD6/PD7 EXTI is masked. `mixer_checkOutJackAvailable()` still consumes cached availability variables (`l1_Available/r1_Available/l2_Available/r2_Available`).
- **Find here**: confirmed OUT jack-detect pin mapping, mixer cached jack-availability hook, hardware map and connector map updates; see Session 025 for current runtime behavior

### 022 — Dither Audit + 24-bit Path Widening (2026-05-16)
Full audit of dither in both LXR-master and our port: the only dither call (`calcDrumVoiceSyncBlock()`) is guarded by `#ifdef USE_AMP_FILTER` which is never defined in either Makefile — dither is entirely inactive in both codebases. DMA was sending `[int16 MSW, 0x0000 LSW]`, wasting the lower 8 bits of the 24-bit I2S frame. Introduced `sample_mx_t` (signed 24-bit value in int32_t) in new `Core/DSPAudio/sample_mix.h`. Widened render buffers, mixer summing/routing, BufferTools helpers, and codec packer (`pack_half()`) to carry true 24-bit data. Voice sync-block and distortion interfaces were prototyped wide then rolled back to `int16_t` (deferred; pinned in DITHER_AUDIT.md). Conversion from int16 voices to widened domain happens in mixer immediately before pan/sum (`bufferTool_convertInt16ToSampleMix`). Loudness regression found and fixed: extra `>>8` in `sampleMix_toS24()` removed. Original `dth` global menu option (short `dth`, long `16bitDth`, DTYPE_ON_OFF, default off, second-last before CPU widget) fully designed in DITHER_AUDIT.md Steps 1–8 but not yet wired — infrastructure now in place. Build verified clean.
- **Find here**: dither audit (why dither is inactive in both codebases), sample_mx_t numeric contract (int16<<8 convention), sampleMix_toS24 loudness fix (do not re-add >>8), deferred voice/distortion widening plan, dth global menu wiring plan Steps 1–8, bufferTool_convertInt16ToSampleMix as conversion boundary

### 023 — CPU Refactor + DSP Hot-Path Cleanup (2026-05-17)
Session 023 started with `AUDIT_REFACTOR.md`, then implemented the lowest-risk CPU wins and wrote `MEMORY_AUDIT.md`. Slider log taper now uses a 4096-entry LUT derived from `SLIDER_LOG_TAPER_DB`; idle filesystem polling is rate-limited; TIM6 was reduced to counters plus a 500Hz foreground service flag; TIM7 LCD drain is 5kHz/priority 7; main-loop DSP subblocks mask only low-priority service interrupts with BASEPRI; BufferTools uses packed saturating word helpers; mixer routing/slider/24-bit conversion work was fused; user-sample oscillator metadata is generation-cached; oscillator frequency setup is cached; oscillator interpolation is capped by a configurable active-target budget currently set to 2 and uses block renders; oscillator-only ITCM is enabled while filter/distortion ITCM remains disabled; global apply after load is amortized; `Load:[Samples ]` now runs sample install then loop append with one audio suspend/resume; modal load LCD transitions drain cleanly; and main encoder direction reversal clears sub-detent residue. `AUDIO_DMA_FRAMES` remains 96. A 128-frame experiment fails the current 4KB `.dma_nocache` MPU/linker window because the two audio DMA buffers alone consume 4096 bytes before the ADC DMA buffer.
- **Find here**: `AUDIT_REFACTOR.md` implementation status, `MEMORY_AUDIT.md` section sizes, TIM6 foreground service, TIM7 5kHz LCD drain, BASEPRI DSP guard, slider LUT, filesystem idle poll limit, oscillator interpolation budget, oscillator-only ITCM, combined sample/loop loader, LCD modal drain, encoder residue fix, `.dma_nocache` 4KB limit and 128-frame explanation

### 024 — Copy/Clear Fix + README/MEMORY Cleanup (2026-05-21)
Session 024 audited `Core/Menu/copyClearTools.c` against `knowledge_files/LXR-master/front/LxrAvr/Menu/copyClearTools.c`, wrote `COPYCLEAR_AUDIT.md`, and found that the direct `seq_*` copy/clear calls were mostly correct while the active regression was in the menu/control path. `menu_parseEncoder()` now lets clear mode own encoder turns (target select) and encoder clicks (execute clear) before normal edit-mode toggling. `buttonHandler.c` no longer exits `MODE_CLEAR` on SHIFT release while COPY is still held, so clear mode stays armed until both combo buttons are released. README was trimmed so content after the `# MOVE EVERYTHING AFTER THIS TO MEMORY.md` marker lives in MEMORY; historical/non-enabled items were removed from README's confirmed hardware list and folded into MEMORY without duplicating the full moved block. `make -j4` passed after the copy/clear code changes.
- **Find here**: `COPYCLEAR_AUDIT.md`, `menu_parseEncoder()` clear-mode ownership, SHIFT/COPY release ordering, README/MEMORY split, retained MEMORY details for known issues/critical reminders/toolchain

### 025 — SD/FAT, Globals Compatibility, CLK/RST + Jack Detect Cleanup (2026-05-23)
Session 025 fixed unsupported-card boot handling, audited and patched `glo.cfg`/`.all` global load semantics, removed obsolete global-menu/settings entries, corrected CLK/RST assumptions from hardware diagnostics, and stabilized OUT jack detect as retained foreground state. FAT12/exFAT now show `Unsupported card` / `use MBR-FAT32` and do not mount. Global settings remain raw/unversioned: 22-byte legacy globals load silently with compatibility defaults, 23-byte current globals load normally, and other lengths use safe fallback plus `check&save` warnings. CLK IN is PD4 rising edge, RST IN is PD5 rising edge/reset-to-pattern-start, and PD6/PD7 jack detect uses pull-ups plus 500Hz foreground polling with PB4/PB6.
- **Find here**: `FAT_AUDIT.md`, `SAVE_ALL_AUDIT.md`, `ST1_JACK_DET_AUDIT.md`, unsupported-card warning, 22/23/stale globals policy, `PAR_FETCH`/phantom-param removal, `menuPages.h` TEXT_EMPTY/PAR_NONE trap, PD4/PD5 rising-edge pull-up config, PD6/PD7 retained-state polling

### 026 — Load/Save Glitch Audit; Malformed File Name Fallthrough (2026-05-25)
Load/save button display glitch diagnosed: `menu_resetSaveParameters()` is called before `menu_activePage` is updated in `menu_switchPage()` `case LOAD_PAGE:`, causing `menu_repaintAll()` to fire on the old voice/seq page with `editModeActive=1` — a one-frame edit-mode flash indistinguishable from an encoder click. Fix is a two-line reorder documented in `LOAD_SAVE_GLITCH_ASSESSMENT.md` but NOT yet applied to `menu.c`. `filesystem_loadName_tick()` and `filesystem_loadKit_tick()` phase-2 zero-byte hang fixed: bare `n==0` does not mean EOF in asyncfatfs (buffer not ready); correct idiom is `n==0 && afatfs_feof(op_file)`, matching all 20+ other read phases in `filesystem.c`. Malformed or zero-byte files now store `"-       "` in `loaded_name`/`preset_currentName` and advance to close cleanly. Kit loads on malformed files abort with `FS_STATUS_ERROR` before touching `parameter_values[]`. Minor TODO noted: `PAR_EXT_SYNC` occupies the slot where `PAR_FETCH` lived in LXR037; cross-system file interchange may cause a parameter offset mismatch at that location.
- **Find here**: `LOAD_SAVE_GLITCH_ASSESSMENT.md`, `FILE_FALLTHROUGH_AUDIT.md`, menu_switchPage ordering fix, afatfs EOF idiom (`afatfs_feof` not bare `n==0`), filesystem_loadName_tick/-loadKit_tick phase-2 malformed-file fix, PAR_EXT_SYNC/PAR_FETCH slot conflict note

### 027 — Main-Loop Burst Reduction (2026-07-04)
Session 027 audited `BURST_REDUCTION.md` against live code, wrote `BURST_REDUCTION_AUDIT.md`, then implemented the low-risk part of the plan without changing `AUDIO_DMA_FRAMES`. The synchronous runtime sound-apply burst in `PRESET_OP_KIT_LOAD`, `PRESET_OP_ALL_LOAD`, and `PRESET_OP_PERFORMANCE_LOAD` is now chunked: `presetManager.c` factors the old six-voice modulation-destination apply into a one-voice helper plus `preset_startDrumsetApply()` / `preset_tickDrumsetApply()`, while `menu.c` owns operation-specific follow-up through `menu_startSoundApply()` / `menu_tickSoundApply()` / `menu_finishSoundApply()`. Boot-time behavior remains synchronous when `audioCodec_renderCount == 0`. `AUDIO_DMA_FRAMES` remains 96; 64-frame latency testing is explicitly deferred until this scheduling change is hardware-tested. `make clean`, `make`, and `make img` passed; user reported no obvious regression but no direct instrumentation/hardware proof of burst reduction.
- **Find here**: `BURST_REDUCTION_AUDIT.md`, chunked drumset/sound apply, `preset_tickDrumsetApply()`, `menu_tickSoundApply()`, kit/all/performance load completion scheduling, `AUDIO_DMA_FRAMES=96` retained, 64-frame test deferred

### 028 — frontPanelParser Removal and Scene/Pattern Split (2026-07-05)
Session 028 removed the obsolete single-CPU front-panel parser bridge instead of replacing it with another mediation layer. `Core/MIDI/frontPanelParser.c/h` were deleted; front-panel opcodes were replaced by direct owner APIs in Menu, buttonHandler, ledHandler, Preset, MidiParser, Sequencer, copy/clear, filesystem, and new PatternData. Pattern-owned data moved under new `Core/Scene/Pattern/` with `PatternData.c/h`; Euklid and SOM files moved there too. LED reverse feedback is now a `SeqLedState` dirty-byte payload drained by `led_processSeqLedState()` in the foreground main loop. Pattern/track/step/automation edits now enter through `pat_*` APIs; sound parameter writes enter through Preset; MIDI config writes enter through MidiParser; transport/mute/roll remain Sequencer-owned. A second pass added detailed comments explaining every new direct-call boundary and risk. `make && make img` passed after the functional removal; the comments-only pass passed `make`. Parser/protocol greps were clean in live code, with remaining hits only in documentation/comments.
- **Find here**: `REMOVE_FPP_AUDIT_2.md`, `MODULE_INTERCHANGE_SPEC.md`, `Core/Scene/Pattern/PatternData.c/h`, `led_processSeqLedState()`, direct `pat_*` APIs, deleted `Core/MIDI/frontPanelParser.c/h`

### 029 — Pattern Storage Ownership + Preset Folder Move (2026-07-06)
Session 029 completed `SCOPING_TARGETS.md` 1.3 and 1.4 as mechanical ownership/refactor work. Pattern storage fields/constants were renamed to `pat_*`/`PAT_*`; the transitional `seq_patternSet`, `seq_tmpPattern`, `seq_selectedStep`, `SEQ_DEFAULT_NOTE`, and `SEQ_NEXT_RANDOM*` names were eliminated from live code. Sequencer still owns timing, transport, quantization, runtime step indices, MIDI output, and recording gates, but storage reads/writes now go through PatternData APIs such as `pat_readStep()`, `pat_getEffectiveTrackLength()`, `pat_recordNote()`, `pat_eraseMainStepSubSteps()`, `pat_commitStagedPattern()`, and `pat_setAllShuffle()`. Filesystem shuffle imports now go through PatternData. Oscillator, MIDI, SOM, and Sequencer default-note/random-pattern references now use `PAT_DEFAULT_NOTE` / `PAT_NEXT_RANDOM`. `Core/Preset/` was moved intact to `Core/Scene/Preset/`, the Makefile include/source paths were updated, `main.c` now includes `ParameterArray.h` directly, and Preset public names intentionally stayed `preset_*`/`parameterArray_*`. New audits documented staging buffers/continuation state and global-parameter duplication, with future direction: one active-pattern temporary buffer until 17th Scene/background-bank-load design, leave new filesystem buffers alone, and eventually replace raw globals with scene/bank/system settings structs. `make`, `make img`, stale-path greps, and `git diff --check` passed.
- **Find here**: `029_SESSION_HANDOFF_LOG.md`, `Core/Scene/Pattern/PatternData.c/h`, `Core/Sequencer/sequencer.c`, `Core/Hardware/SD/filesystem.c`, `Core/Scene/Preset/`, `STAGING_AUDIT.md`, `GLOBALS_STAGING_AUDIT.md`

### 030 — Phase 2 Filesystem Start + Directory Kit Load (2026-07-07)
Session 030 began Phase 2 by writing the initial filesystem spec, updating `SCOPING_TARGETS.md` to the current SD hierarchy, generating `SD_CARD/Kit/` from legacy `Pxxx.SND`, and implementing root `Kit/` directory kit loading. New `Core/Hardware/SD/storageTypes.c/h` owned text-format parsing, numbered folder parsing, kitset/instrument validation, and the then-current instrument-key-to-`ParameterArray` mapping; Session 032 superseded that last piece with descriptor-key-to-Scene-storage writes. `filesystem.c` now scans `Kit/` folders, caches slot presence/display/open names, loads `kitset.kcg` plus six instrument files for normal kits, and keeps morph kit load on the legacy `.SND` path until morph save/instrument morph data is designed. `asyncfatfs` now sets opened handle type from the FAT directory entry so directories can be entered reliably. Menu kit load from the Load page displays one-based slot numbers and cached names. Folder naming was revised to preferred `NNN Name` with `_` accepted for compatibility; a short-alias fallback handles FAT aliases like `001SLA~1`. The generated converter and `SD_CARD/Kit` tree now use space-named folders such as `004 Moch to`. A late pass added detailed comments to all touched code paths per the new session standard. `make` and `git diff --check` passed; hardware reported menu/init load working after discovery fixes, with final short-alias fallback not yet separately re-tested in hardware.
- **Find here**: `030_SESSION_HANDOFF_LOG.md`, `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`, `KIT_DIR_LOAD_AUDIT.md`, `Core/Hardware/SD/storageTypes.c/h`, `Core/Hardware/SD/filesystem.c`, `Core/Hardware/SD/asyncfatfs/asyncfatfs.c`, `tools/convert_legacy_kits.py`, `SD_CARD/Kit/`

### 031 — One-Pattern/8-Bar Bridge + Supplementary Pattern Features (2026-07-09)
Session 031 completed the bridge pass toward one live 128-step pattern: `NUM_PATTERN` is now 1, `NUM_BARS` is 8, `NUM_STEPS_PER_BAR` is 16, while pattern/container files still stream the old 8-slot bridge layout. Sequencer timing was slowed to the corrected default rate with a 96-PPQ master step clock, per-track scale ratios (`/8..x8` including `/25`), per-track shuffle, and PERF SELECT1 realign for the active pattern. STEP mode gained a front-page/track-settings page that refreshes immediately on entry and track change, shows length, scale, MIDI channel, MIDI note, and toggles to a second half for per-track shuffle; empty boot tracks default to 16 steps. LED flash was converted into a group-aware overlay with 16-bit masks, per-group cancellation/restore, preserved 400/80 timing, and SELECT sub-page retention through BAR flash; full LED layer consolidation is now part of the Phase 5 UI/performance cleanup. Directory kit loading was fixed and the legacy kit converter was rebuilt from the Slak canary: `kitset.kcg` is reduced, instrument files emit `[params]` and `[morph]`, comments are not authoritative, `audio_out` values are preserved in kitset (`0=stereo1`, `1=stereo2`, `2=L1`, etc.), and `SD_CARD/Kit` was regenerated from the current `P*.SND` set. Supplementary features added persistent `SHIFT+VOICE` morph endpoint edit mode using `parameters2[]` with a blinking VOICE mode LED, stopped selected-voice re-press preview through `seq_previewVoice()`, and PatternData-owned per-track shuffle. The old single/global shuffle byte is ignored and no longer imported/exported; future storage migration remains an external Python-converter job once Phase 2 storage stabilizes. `make`, `make img`, and `git diff --check` passed; final UI behavior still needs hardware confirmation.
- **Find here**: `031_SESSION_HANDOFF_LOG.md`, `PAT_8BAR_SINGLE_AUDIT.md`, `PAT_SUPPLEMENTARY_FEATURES_AUDIT.md`, `Core/Scene/Pattern/PatternData.c/h`, `Core/Sequencer/sequencer.c/h`, `Core/Menu/menu.c/h`, `Core/Hardware/frontPanel/buttonHandler.c`, `Core/Hardware/frontPanel/ledHandler.c`, `Core/Hardware/SD/filesystem.c`, `tools/convert_legacy_kits.py`, `SD_CARD/Kit/`

### 032 — Instrument Parameter Refactor Follow-up + Spec Consolidation (2026-07-10)
Session 032 followed the instrument-parameter refactor through the live boot path. Voice pages are now populated from descriptor-owned menu layouts in `Core/DSP/Instruments/*/*Parameters.c` instead of hard-coded legacy VOICE cells in `menuPages.h`; the layouts were checked against `menuPages.old`, changed from raw numeric descriptor indexes to instrument-local enum names, and documented next to their row/bind/flag macros. Directory kit loading now writes descriptor-indexed Scene storage, including the 001 Slak kit, and the runtime apply path uses `InstrumentManager` descriptor bindings and special shapers for parameters that cannot be written through a simple struct offset. `storageTypes.c` grew a 32-byte instrument key buffer after the Slak audit found `amp_envelope_decay_closed/open` exceeded the old key length. `instrument_decimation` and `velo_mod_amount` are now `ROW_NOBIND_IMAGE` parameters: morphable, modulatable, and automatable image values with no direct member-offset binding. The Session 032 instrument-file spec was later folded completely into `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`; the separate `INSTRUMENT_FILE_SPEC.md` file was deleted. Hardware reported that boot/menu/audio mostly works after this pass, but descriptor Morph does not work and LFO/velocity modulation plus step automation assignments do not yet affect descriptor-backed parameters.
- **Find here**: `032_SESSION_HANDOFF_LOG.md`, `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`, `Core/DSP/Instruments/InstrumentManager.c/h`, `Core/DSP/Instruments/Drum/DrumParameters.c`, `Core/DSP/Instruments/Snare/SnareParameters.c`, `Core/DSP/Instruments/Cymbal/CymbalParameters.c`, `Core/DSP/Instruments/HiHat/HiHatParameters.c`, `Core/Menu/menu.c`, `Core/Hardware/SD/storageTypes.c/h`, `SD_CARD/Kit/001 Slak/`

### 033 — Phase 3 Instrument Runtime, LFO, Morph, and Scene Mod Targets (2026-07-11)
Session 033 fixed the runtime pieces exposed by Session 032. Descriptor menu labels now render exact padded strings instead of reading past NUL terminators, LFO/velocity target pickers enumerate active descriptors dynamically with one `off`, and VOICE sub-pages can expose 16 cells as four-cell screens. LFOs now support two destination pairs, shared polarity (`neg/pos/bi`), Scene destination `scn`, descriptor/Scene runtime apply, and plain target labels without redundant voice prefixes. Descriptor Morph now routes through the PERF/menu/MIDI path correctly at 0..255, and Morph is split into global set-all plus six Scene-retained per-voice values. `Core/Scene/SceneModTargets.c/h` introduces Scene sound targets (`1vm..6vm`, then Scene `srt`) for velocity and LFO modulation. Velocity Morph modulation retained-sets the visible per-voice value; LFO Morph modulation is a hidden overlay centered on the retained value and serviced by the Morph worker. Root audit docs from the session were consolidated into `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `SCOPING_TARGETS.md`, `MEMORY.md`, and this handoff. Remaining gaps are descriptor-aware step automation and the Phase 3 file/save hierarchy.
- **Find here**: `033_SESSION_HANDOFF_LOG.md`, `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`, `knowledge_files/specification_reference/MODULE_INTERCHANGE_SPEC.md`, `Core/Scene/SceneModTargets.c/h`, `Core/Scene/SceneData.c/h`, `Core/Scene/Preset/presetMorphEngine.c/h`, `Core/Scene/Preset/presetManager.c/h`, `Core/DSP/Instruments/InstrumentManager.c/h`, `Core/DSPAudio/lfo.c/h`, `Core/DSPAudio/modulationNode.c/h`, `Core/Menu/menu.c`, `Core/Menu/MenuText.h`, instrument `*Parameters.c/h` files

### 034 — Instrument Load Completion and Transactional Runtime Commit (2026-07-12)
Session 034 completed the first usable Instrument Load workflow. Instrument registry flags now express Basic/Advanced/Choke loading policy; HiHat uses canonical closed/choke decay keys, while non-Choke slot 6 receives a generated Scene-owned track-7 alternate decay. Root `Instrument/` scanning/loading and the nested Load UI were completed and refined: Kit and Instrument load use Scene LEDs correctly, unsupported legacy load/save types were removed, Instrument entry retains the kit-member display until lower-row browsing, and stopped repeated destination presses preview the voice. A live Voice 2 long-decay investigation isolated a one-slot lifecycle problem: individual Instrument loads left stale modulation/runtime state while a full Kit load repaired it. The fix stages Instrument files outside live SceneData, commits only after validation, clears all outgoing modulation owners before type replacement, resets the incoming runtime, rebuilds all six Morph/runtime images, normalizes/rebinds all six source target relationships, and locks destination-changing UI input until the transaction completes. The separate descriptor-aware Pattern automation migration and raw runtime-float modulation semantics remain follow-up work.
- **Find here**: `034_SESSION_HANDOFF_LOG.md`, `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `SCOPING_TARGETS.md`, `MEMORY.md`, `Core/Hardware/SD/filesystem.c/h`, `Core/Scene/Preset/presetManager.c/h`, `Core/DSP/Instruments/InstrumentManager.c/h`, `Core/Menu/menu.c/h`, `Core/Hardware/frontPanel/buttonHandler.c`

### 035 — Kit Save, Morph Load, LFO Self, and Descriptor-Domain LFOs (2026-07-13)
Session 035 completed the next Phase 3 filesystem/runtime pass, but Session 036 later corrected its filesystem assumptions. Kit Morph Load parses normal Kit directories and copies source normal endpoint values into resident morph endpoints only for same-type slots; Instrument Morph Load is available only for the destination slot's current type and applies the same no-change mismatch rule. Instrument files support storage-only LFO target voice `self`, resolved on load to the destination slot and emitted on Kit Save when an LFO voice target points at the saved instrument's own slot. Descriptor LFO modulation uses descriptor-owned parameter-domain metadata plus InstrumentManager adapters, so temporary values go through the normal owner runtime writer and negative polarity matches original LXR value-relative math. The Session 035 Kit Save implementation exposed that asyncfatfs could create long-name directories without reliably reopening and populating them. Session 036 replaced that foundation with LFN/case-aware asyncfatfs APIs, direct `000..999` library slots with `000` real, and restored Kit Save on those APIs.
- **Find here**: `035_SESSION_HANDOFF_LOG.md`, `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `SCOPING_TARGETS.md`, `MEMORY.md`, `Core/Hardware/SD/filesystem.c/h`, `Core/Hardware/SD/storageTypes.c/h`, `Core/Scene/SceneData.c/h`, `Core/Scene/Preset/presetManager.c/h`, `Core/DSP/Instruments/InstrumentManager.c/h`, `Core/DSPAudio/modulationNode.c/h`, `Core/DSPAudio/lfo.c`, `Core/Menu/menu.c/h`

### 036 — asyncfatfs LFN/Case Expansion, Kit/Instrument Load-Save Restoration (2026-07-14)
Session 036 rebuilt the save/load filesystem foundation after Kit Save exposed incomplete long-name support. asyncfatfs now preserves short-name case bits, creates VFAT LFN file and directory entries, exposes case-sensitive LFN open/create helpers with returned 8.3 aliases, and provides an LFN-aware object iterator used by generic diagnostics and restored production Kit/Instrument scans. Temporary `Load:[File]`, `Load:[Dir]`, `Save:[File]`, and `Save:[Dir]` diagnostics proved exact-case root scans, reads, writes, directory creation, dot-prefixed object visibility, and flush persistence. Kit Save was repaired to create visible `Kit/NNN Name/` folders and mixed-case member files, write `kitset.kcg` after aliases are known, update scan caches, and avoid duplicate visible folders on occupied-slot saves. Numbered library slots are now direct `000..999`; `000` is real for all filetypes, while instrument file voice coordinates remain one-based `1..6`. The Load/Save type cycler now deliberately exposes only File, Dir, and Kit; root Instrument Save was added from the Save page VOICE gesture using the same descriptor-keyed text writer as Kit member files. Morph Save and Scene Load/Save must be redone deliberately on this filesystem foundation before Bank work begins.
- **Find here**: `036_SESSION_HANDOFF_LOG.md`, `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `SCOPING_TARGETS.md`, `MEMORY.md`, `Core/Hardware/SD/asyncfatfs/`, `Core/Hardware/SD/filesystem.c/h`, `Core/Hardware/SD/storageTypes.c/h`, `Core/Hardware/SD/kitBrowser.h`, `Core/Menu/menu.c/h`, `Core/Scene/Preset/presetManager.c/h`, `Core/Hardware/frontPanel/buttonHandler.c`

### 088 — Oscillator Run Modes, Fader Zipper Fix, Retrigger HF Puff Fix (2026-10-29)
Session 088 implemented three oscillator run modes (`osc1_run`: `rst`/`fre`/`itp`) across all four engine types, following a four-layer plan (parameter/menu/storage → fre mode → itp mode → tests/specs). `rst` is the default, bit-identical to the pre-S088 tree (host law B1). `fre` continues the carrier phase on retrigger with gain-matched `slopeEg2_retriggerFrom()`, one-block post-chain ramps (`ampRampArm`), Drum FM depth ramp, and `SVF_recalcFreqSlew()` filter coefficient slew. `itp` resets the phase but crossfades the old carrier (`OscCarrierSnapshot`, 28 B) for 132 samples via `oscSection_renderOldCarrier()` rendered plain (no FM/sync/ring). The two interpolation slots are shared between `itp` fades and wavetable blending; a refused claim falls back to `fre`. The parameter uses `DTYPE_ON_OFF` with a high-nibble tag (`ONOFF_TAG_OSC_RUN`). Separately, the fader zipper artifact was fixed with block-rate one-pole smoothing (`mixer_fader_smooth[6]`, alpha=0.15, τ≈4.5 ms) in `mixer_faderGains()`, and a retrigger HF puff was addressed with float-through distortion (`distortion_curveSampleF()` in all three post-chains). Build: text 676,264, bss 412,884; host tests pass; P1 hardware-confirmed, P0 hardware matrix H1–H17 pending.
- **Find here**: `088_SESSION_HANDOFF_LOG.md`, `INSTRUMENTS_DSP_REFERENCE.md` §6.1, `CPU_USE_DSP_AUDIT.md` items 50–54, `STORAGE_SRAM_MANIFEST.md`, `FILESYSTEM_SPEC.md` (`osc1_run`), `MIDI_SPEC.md` §5.5, `Core/DSP/Instruments/*/`, `Core/DSPAudio/SlopeEg2.c`, `Core/DSPAudio/Oscillator.c`, `Core/DSPAudio/voicePostChain.h`, `Core/DSPAudio/distortion.h`, `Core/DSPAudio/mixer.c`

### 089 — Per-Instrument SRR Enable, Voice Chain + WFd Wavefolder, Drum FM Ramp Efficiency (2026-10-30)
Session 089 delivered four phases. **P0** added `instrumentManager_slotUsesSrr()` to gate `mixer_decimateBlock()` per slot (returns 1 for Drum/Snare/Cymbal/HiHat default chains, 0 otherwise). No new RAM; `.bss` byte-identical to HEAD. Fixed a stale Makefile `link_budget.py` path that had silently prevented image rebuilds since `f3805478`. Hardware H0–H6 passed. An integer S&H follow-up (Q31, 10→7 instructions) was built then reverted by user decision. The original plan to move SRR into engine structs was attempted five times (A–E) and abandoned; root causes were the stale image (broken Makefile path), SRAM1 `.bss` layout shifts, and LTO inlining budget effects — the I-cache cliff explanation from those attempts is superseded by P0 §1. **P1/P2** added the `chn` ("Voice Chain") selector (`VOICE_CHAIN_DEFAULT` 0 = T+D, `VOICE_CHAIN_WAVEFOLDER` 1 = WFd) with `chainType` uint8_t in all four engine structs and the `IM_SPECIAL_VOICE_CHAIN` special writer. The WFd wavefolder chain replaces the transient + drive stages with 8 fold types (Tri, TrD, Sin, SnD, Asn, Chb, TrI, Fd2) in `voiceFold.c/.h`. Integer Q22 triangle core via `smlawb`; 5th-order sine polynomial (error 1.04×10⁻⁴). Four per-sample loops in ITCM (`.itcm.s089`): triLoop 12, chbLoop 14, fd2Loop 20, sinLoop 22, asnLoop 22 instructions. `voicePost_gainDist()` no-add twin for Cymbal/HiHat under WFd. Guards on all eight Snp/Ofs reads. Budget: Drum/Snare 24, Cymbal/HiHat 26+4; all folds within budget. ITCM 12,656→13,032/16,384 B. Hardware passed. **CPU reached its ceiling** (worst-case Scene 100% on `cpu` widget): no per-sample DSP cost may increase from here (binding). **P3** folded the Drum FM depth ramp into 3 dearest carrier loops (option B: `slp`, `smp`, `wtb` blend) as ramped twins in ITCM (`.itcm.s089p3`). Each twin = original + 1 `vadd.f32`. Flash dispatcher `osc_renderTypedFmRamp()` selects by `oscType`. Drum `fm` worst case: `slp` 90→81, `wtb` blend 86→77, `smp` 82→73. Stock carriers keep the S088 pass. ITCM 13,032→15,240/16,384 B. Build: text 683,512, data 424, bss 412,884. Host tests pass (fmramp FR1/FR2 + 2 break proofs). Hardware H1–H6 pending at handoff.
- **Find here**: [089_SESSION_HANDOFF_LOG.md](089_SESSION_HANDOFF_LOG.md), `INSTRUMENTS_DSP_REFERENCE.md` (voice chains, wavefolder, fold types), `CPU_USE_DSP_AUDIT.md` (items 55–60, binding mandates), `EFFECTS_MIXER_DSP_REFERENCE.md` (conditional SRR), `STORAGE_SRAM_MANIFEST.md` (S089 entries), `FILESYSTEM_SPEC.md` (`voice_chain` key), `Core/DSPAudio/voiceFold.c/.h`, `Core/DSPAudio/voicePostChain.h`, `Core/DSPAudio/Oscillator.c` (S089 P3 block), `Core/DSP/Instruments/InstrumentManager.c/.h`, `Core/DSP/Instruments/*/`, `Core/DSPAudio/mixer.c`, `STM32F765VIHx_FLASH.ld`

### 065 — Step Automation Editing + Sequencer Playback (2026-09-15)
Session 065 delivered the first working end-to-end step automation path: the existing pool block `bits 5..0` automation count field is now live, `PatternData.c` has `pat_readStepAutomations()`, `pat_writeStepAutomation()`, `pat_removeStepAutomation()`, `pat_removeTrackAutomationByTarget()`, and `pat_stepAutomationCount()` — all of which enforce the uniqueness invariant at write time and preserve automation entries across specials edits. Four AVR-era stubs were removed. `instrumentManager_targetValid()` now accepts Scene-range IDs (`384+`) for `INSTRUMENT_TARGET_AUTOMATION`. The TIM3 ISR step-advance path copies decoded automation entries into a 32-entry debounced pending buffer (192 B, `sequencer.c`), and the foreground drain applies them via `instrumentManager_writeRuntime()` inside `audio_check_and_render()` (moved there after a 50% success-rate ordering race was identified and fixed). A `uint64_t` per-slot dirty bitmap (48 B, 6 slots) tracks which descriptor indices have been overridden; `seq_restoreAutomatedParameters()` restores the morph-interpolated image value before each voice trigger, covering all trigger sources through the `voiceControl_triggerNow` funnel. The step-edit menu has a full cursor (5 items: number, del/clr, voice, parameter, amount), number-lock mode, single-field detail views with `category+long_name` labels, dtype-aware 3-character value display (waveform/filter/on-off/polarity/note names), and per-dtype upper-bound clamping in the value editor. A `numtostrpu` 3-character overflow bug was found and fixed during the audit. PAT4 persistence is automatic (pool bytes are opaque to the file layer). Hardware-tested: automation fires reliably, restore-on-trigger works, menu navigation and value display are correct.
- **Find here**: `065_SESSION_HANDOFF_LOG.md`, `S065_DYN_PAT_STEP_AUTOMATION.md`, `S065_DYN_PAT_STEP_AUTOM_EDITING.md`, `S065_DYN_PAT_AUTOM_EDITING_ADDITIONS.md`, `PATTERN_DYNAMIC_STACK.md`, `Core/Menu/menu.c`, `Core/Sequencer/sequencer.c/h`, `Core/MIDI/MidiVoiceControl.c`, `main.c`

---

## Key Cross-Session Facts (quick lookup)

| Topic | Canonical session |
|-------|------------------|
| EXTI_IMR must be first in main() | 001 |
| SD card pins: PC12/PD2/PC8/PD0 (NOT SPI1, PA8 was false positive) | 006 |
| Hardware SPI for SD impossible — all SPI peripherals taken or unbonded | 010 |
| TIM7 LCD SPSC ring — no shared counter | 006 |
| Encoder: TIM1 IC, ICxF=0xF, Dannegger, last=new&3, round-toward-zero divide | 004, 007 |
| ts_dirs[] rebound suppression | 004 |
| (new+3)&3 seed — forbidden, tried and discarded | 004 |
| val>>=2 — forbidden, asymmetric floor divide | 007 |
| while→if in buttonHandler_processEvents — intentional | 005 |
| int16 saturating add in menu boundary checks | 006 |
| TIM7 idle gating — forbidden, wakeup race | 006 |
| Broad repaint coalescing — forbidden | 006 |
| menu_knobs_dirty / serviceKnobRepaint — RV1-4 only | 006 |
| VLAs in DSP files — forbidden, silent stack corruption | 008 |
| RCC_AHB2ENR = 0x40023834 (NOT 0x40023830) | 008, 009 |
| RNG_CR direct write (NOT \|=) | 008 |
| GetRngValue() returns int16_t, cast at every call site | 008 |
| LFO noise: divide by 32767.0f (NOT 0xffffffff) | 008 |
| 78 startup underruns — normal, fixed count | 008 |
| audioCodec_init() — single hardware entry point | 009 |
| DTCM not DMA-accessible | 007 |
| Flash sectors 6-11 sample region, erase floor at sector 6 | 007 |
| .SND remains byte-compatible; `glo.cfg` current raw span is 23 bytes with explicit legacy-22 compatibility and stale fallback | 007, 025 |
| plli2s_init HSERDY guard never entered — intentional | 009 |
| AUDIO_DMA_FRAMES=96 gives the hardware render-slot budget 2.18ms; OUTPUT_DMA_SIZE=32 is the canonical DSP/control block (corrected in Session 019; was erroneously 16) | 010, 017, 019 |
| Runtime kit/all/performance load completion must use chunked sound apply (`menu_startSoundApply()` → `preset_tickDrumsetApply()`); keep boot-time pre-audio apply synchronous | 027 |
| DSP render must stay in main loop — ISR ceiling is fatal, no graceful degradation | 010 |
| SD blocking in main loop is root cause of post-kit-load underruns | 010 |
| SD non-blocking FSM originally planned for TIM5 ISR priority 6 — TIM2 reserved for BPM/MIDI | 010 |
| TIM6_DAC_IRQHandler name is a vector table artifact — internal DAC NOT in use | 010 |
| PA4/PA5 are slider ADC inputs — internal DAC on same pins must never be enabled | 010 |
| BAR1/BAR2 processPress() calls voiceControl_noteOn/Off() — latent DSP race | 010 |
| encode_read4 moving to TIM6: cpsid/cpsie must become shadow copy — TIM1 preempts TIM6 | 010 |
| asyncfatfs adopted — replaces ChaN FatFS entirely | 011 |
| LFN create scan must complete entire directory before creating — do not reintroduce early free-run exit | 056 |
| afatfs_fseekAtomic() must call afatfs_fileUpdateFilesize() — removal causes cluster-boundary file-size truncation | 056 |
| SD cards: FAT16/FAT32 supported; MBR-FAT32 recommended; FAT12/exFAT unsupported and boot warning is `Unsupported card` / `use MBR-FAT32` | 025 |
| NB_FatFS rejected — C++, heap, no FAT16, no _FS_TINY | 011 |
| FatFS fork for async rejected — 20+ functions, 28 yield points, high risk | 011 |
| Original LXR: AVR owns SD for presets, STM32 only uses SD for sample upload (halts audio) | 011 |
| asyncfatfs main-loop polling first, TIM5 ISR migration path preserved | 011 |
| sdcard_lxr02.c shim: 16 bytes/burst, state machine over spi_sd.c bit-bang | 011 |
| Storage FSM is single-operation; Session 17 moved the public boundary to filesystem.c/h | 011, 017 |
| asyncfatfs RAM budget: ~5.6KB total (cache + files + state) | 011 |
| SD_init() from sd_routines.c still needed at boot before afatfs_init() | 011 |
| Byte-by-byte f_write loops eliminated — bulk write via staging buffer | 011 |
| afatfs_poll() must be called from ONE context only — never both main loop and ISR | 011 |
| asyncfatfs implemented — ChaN FatFS removed from build | 012 |
| sdcard_lxr02.c sends CMD17/CMD24 directly — do NOT use SD_sendCommand() (deasserts CS) | 012 |
| Storage requests are single-operation — do not post two filesystem requests without waiting for completion/ack | 012, 017 |
| preset_morph() must skip index 127 — uint16 underflow in midiParser_ccHandler → wild write | 012 |
| HiHat VLA fix: mod1/mod2 are static arrays in HiHat_calcSyncBlock — do not revert to VLAs | 012 |
| preset_status_t polling: menu_pollPresetStatus() handles all post-load/save work | 012 |
| Boot sequence: all SD ops complete BEFORE audioCodec_init() — do not reorder | 012 |
| afatfs_fread clamps to file size internally (line 3108) — filesystem streaming code still checks fread==0 for EOF | 012, 017 |
| Obsolete ChaN FatFS and sdTest files were removed from active tree; do not re-add ff.c/diskio.c/sdTest | 012, 017 |
| .SND files may be shorter than END_OF_SOUND_PARAMETERS — original LXR kits vary (229–236 bytes) | 012 |
| No hi-hat at startup — boot kit masks HiHat path, separate DSP init issue, not yet fixed | 012 |
| I-Cache + D-Cache enabled in sysclk_init() — MPU required for DMA coherency | 013 |
| MPU Region 0: 1MB WT at 0x20000000 (all SRAM); Region 1: 4KB SO at 0x20020000 (DMA buffers) | 013 |
| .dma_nocache linker section: NOLOAD at start of SRAM1, 4KB max, Strongly-Ordered via MPU | 013 |
| audioOutBuffer/audioOutBuffer2 in DTCM (INDTCMZ) — single-cycle access for render hot path | 013 |
| -Ofast for Core/DSPAudio/*.c — separate Makefile rule via CFLAGS_DSP | 013 |
| preset_sendModTarget() replaces frontPanel_sendData for CC_VELO_TARGET/CC_LFO_TARGET in kit load | 013 |
| PAR_VOICE_LFO/PAR_TARGET_LFO parameterArray entries now populated → &parameter_values[] | 013 |
| Instrument file schema, Scene descriptor storage, dynamic VOICE pages, and DSP propagation are specified in `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`; the separate `INSTRUMENT_FILE_SPEC.md` was deleted after being folded in | 032, 033 |
| VOICE instrument pages are descriptor layouts from `Core/DSP/Instruments/*/*Parameters.c`, not static `menuPages.h` cells | 032 |
| `instrument_decimation` and `velo_mod_amount` are `ROW_NOBIND_IMAGE`: morphable/modulatable/automatable image values with no direct struct-offset runtime bind | 032 |
| Descriptor Morph was broken after Session 032 and fixed in Session 033; Morph now runs per voice from Scene-owned descriptor images | 032, 033 |
| LFO/velocity target assignment storage/display existed after Session 032; Session 033 added descriptor/Scene runtime modulation, while step automation still needs descriptor-aware `AutomationNode` work | 032, 033 |
| Scene modulation targets live in `Core/Bank/Scene/SceneModTargets.c/h`: initial order is `1vm..6vm`, then Scene `srt`; future FX targets join this namespace | 033, 039 |
| Instrument parser keys allow at least 32 bytes; HiHat canonical keys are `amp_envelope_decay` and `amp_envelope_decay_choke`, while storage accepts legacy closed/open aliases | 032, 034 |
| Instrument registry metadata is firmware-only: Drum/Snare Basic, Cymbal Advanced, HiHat Advanced|Choke; a replacement may not take a Kit above two Advanced types | 034 |
| Root Instrument Load validates into private staging; active commit clears all modulation owners, replaces/resets the slot, rebuilds all six runtime/Morph images, then normalizes and rebinds all sources while UI target switches are locked | 034 |
| Track 7 resolves a Choke sibling `<base>_choke` for a Choke slot 6; non-Choke slot 6 gets generated Scene-owned `slot6_track7_amp_envelope_decay`/morph storage and Scene target `7dc` when it has a base decay | 034 |
| Kit/Instrument Morph Load copies source normal endpoints into destination morph endpoints only for matching instrument types; mismatched slots are no-change | 035 |
| LFO target voice `self` is storage-only, accepted/emitted only for `lfo_target_voice` and `_2`; it resolves immediately to the destination one-based slot and is never stored as a parameter value | 035 |
| Descriptor LFO targets use InstrumentManager parameter-domain adapters and normal descriptor runtime writers; negative polarity is original-LXR `base * (1 - amount + amount * lfo)` in parameter space | 035 |
| Numbered library slots are direct `000..999`; slot `000` is real for all filetypes. Instrument file voice numbers remain a separate one-based `1..6` schema coordinate | 036 |
| Normal `Save:[Kit     ]` writes directory Kit format: `Kit/<NNN Name>/kitset.kcg` plus six visible instrument files with `[params]` and `[morph]`; `kitset.kcg` stores asyncfatfs-returned 8.3 aliases for member opens | 035, 036 |
| asyncfatfs now supports case-preserving SFN display, VFAT LFN create/open for files and directories, case-sensitive LFN matching, object iteration, and returned short aliases; atomic rename/replace and recursive directory replace remain missing primitives | 036 |
| asyncfatfs native deleteTree accepts a captured afatfsObjectId_t, copies it into foreground operation state, reports a delete phase, releases cache/handle ownership, and calls back once; parent-relative, move, copy, and durable replace remain incomplete/unusable | 040 |
| Dot-prefixed files/directories are real filesystem objects and must not be hidden by asyncfatfs. Product scanners may filter by product naming/type rules, but the filesystem layer and File/Dir diagnostics do not suppress ordinary `.` names | 036 |
| Top-level Load/Save cycling promotes Kit, KitMrp, Scene, and Bank; File/Dir/sDir diagnostics remain compiled but appear only when `CONFIG_DEV_MODE != 0` | 039 |
| Root Instrument Save is implemented from nested Save-page VOICE mode and writes one resident voice to `Instrument/<stem.ext>` using the same descriptor-keyed writer as Kit member files | 036 |
| Bank is a 16-resident-Scene workspace: bankset.bcg v2 persists active_scene and scene_mask_voice_edit, local children are 00..15, and Bank Save writes selected children through a temporary sibling/promotion flow | 040 |
| Bank Load must reset Scene child-discovery scratch before every delegated local child. BnkL14 is Bank wrapper phase 20 displayed in hex and was fixed/confirmed on hardware in Session 040 | 040 |
| Resident Instrument parameter values and target selections are bytes; target off is 0xff, wide IDs are resolution-only, Velocity is self-scoped plus Morph token, and LFO supports self/voices/scn | 040 |
| Current global settings are strict allowlisted keyed settings.cfg version 1 with no legacy glo.cfg fallback; Scene Morph/per-voice Morph/decimation remain Scene-owned | 040 |
| Pattern step destinations use canonical 16-bit IDs, but `AutomationNode` is still legacy byte CC/CC2; dynamic modulation-node enumeration also remains follow-up runtime work | 034, 035 |
| ResonantFilter.c double literals (0.5*, 1.0-) on lines 141/167 — software emulation in hot loop | 013 |
| Kit save writes canonical 236 bytes (8-byte name + END_OF_SOUND_PARAMETERS sound bytes); short kit loads zero-fill missing sound bytes | 013, 017 |
| Sequencer sources imported from original LXR: sequencer + EuklidGenerator + SomData + SomGenerator; sequencer_.c retained as legacy reference | 014 |
| frontPanelParser.c/h deleted; protocol opcodes replaced by direct owner APIs and `Core/Bank/Scene/Pattern/PatternData.c/h` | 028, 039 |
| `led_processSeqLedState()` drains Sequencer LED dirty flags in the foreground main loop; do not move it to TIM3 without auditing Menu/button/LED state access | 028 |
| Pattern API boundary: UI/copy/filesystem/generator code should call `pat_*`; Sequencer no longer exposes `seq_patternSet`/`seq_tmpPattern`/`seq_selectedStep` compatibility names in live code | 028, 029 |
| `Core/Preset` moved to `Core/Bank/Scene/Preset`; public names remain `preset_*`, `parameterArray_*`, `paramArray_*`, and `parameter_values[]`/`parameters2[]` still live in Menu until the later instrument/file redesign | 029, 039 |
| Active-pattern load staging buffer (pat_tmpPattern) remains current Pattern loader state. The 16-Scene Bank workspace has no separate resident staging Scene; future dynamic Pattern work may revise this boundary | 029, 040 |
| Future globals direction: replace raw duplicated globals with canonical settings structs split scene-level, bank-level, and system-level; exact membership TBD during Scene/file redesign | 029 |
| Phase 2 root SD layout and current Kit/instrument file state are documented in `knowledge_files/specification_reference/FILESYSTEM_SPEC.md`: `Bank`, `Scene`, `Kit`, `Pattern`, `Sample`, `Wavetable`, `Effect`, `Instrument`, and root `settings.cfg` | 030, 032 |
| Root `Kit/` load is directory-based for normal Kit and KitMrp workflows: scan `Kit/NNN Name`, load `kitset.kcg` plus six instrument files | 030, 035, 039 |
| Numbered folders prefer `NNN Name`; loaders may accept `NNN_Name`; Kit scan also has a FAT short-alias fallback for names like `001SLA~1` | 030 |
| `storageTypes.c/h` owns Phase 2 kit text schemas and parameter maps; all functions in that layer must use the `storage_` prefix | 030 |
| New code must be commented at detailed contract level: why it exists, what it does, inputs/outputs, and clients/accessors/affiliates | 030 |
| Live bridge pattern count is one (`NUM_PATTERN=1`), while pattern/container files still stream the old 8-slot bridge layout | 031 |
| STEP front-page track settings: length, scale, MIDI channel, MIDI note; second half contains per-track shuffle | 031 |
| Empty boot patterns default all tracks to 16 steps, not 128 | 031 |
| Per-track shuffle is PatternData-owned; the old single/global shuffle byte is ignored and omitted in Phase 2 bridge storage | 031 |
| Track scale uses exact ratios on a 96-PPQ master step clock, including `/25`, and realigns from the master clock to prevent drift | 031 |
| `SHIFT+VOICE` began as morph endpoint edit mode using `parameters2[]`; after Session 032 descriptor-backed instrument pages need Scene image morph handling instead | 031, 032 |
| Stopped selected-voice re-press previews voice through `seq_previewVoice()` without advancing pattern state | 031 |
| LED flash is a group overlay with 16-bit masks, per-group cancel/restore, and retained 400/80 timing; final LED layer consolidation now belongs with the Phase 5 UI/performance cleanup | 031 |
| Kit converter uses direct `Pxxx.SND` payload-to-`ParameterArray` mapping; source comments are not authoritative, and `audio_out` lives in `kitset.kcg` | 031 |
| Button/menu and LED audit closures are documented in BUTTONHANDLER_MENU_AUDIT_RESULTS.md and LED_AUDIT_SUMMARY.md | 014 |
| Reverse sequencer SEQ_CC feedback must use seq_notifyFront(), not frontPanel_sendData(), due direction-colliding command values | 015 |
| SeqLedState drains sequencer LED events in main loop; do not move consumer to ISR without race audit | 015 |
| seq_init() is required at boot; otherwise sub-step defaults/probability/volume stay zeroed BSS and sequencer is silent | 015 |
| BUTTON_TIMEOUT is 500ms on this port; original AVR value 38 meant 38 × 13.107ms | 015 |
| systick_ticks is the canonical 4kHz mainboard tick again; UI/service millisecond work uses time_sysTick from TIM6 | 015, 017 |
| EuklidGenerator.c matches original; PATGEN distribution depends on __CLZ(0) returning 32 | 015 |
| Euclid/SOM/copyClear backend paths wired in Session 15; trigger backend remains stubbed | 015 |
| preset_morph() is a rate-limited front-panel CC dump; no skip cache, full final pass required | 016 |
| Morph-kit load writes parameters2[] without overwriting active kit; morph-kit save writes interpolated values except mod-target ranges | 016, 017 |
| Morph skips index 127 and mod-target ranges; mod targets are not morphed | 016 |
| preset_sendModTarget() CC_VELO_TARGET fallthrough fixed; do not remove the break | 016 |
| RV1-RV4 endless pots use raw A/B deadzone baselines; page changes call snapshotAll | 016 |
| PAR_MORPH only gets endless-pot double speed; do not apply to all DTYPE_0B255 | 016 |
| ENDLESS_POT_DEADZONE=20, ENDLESS_POT_TIMEOUT_MS=5000, ENDLESS_POT_DELTA_TIMEOUT_MS=20 | 016 |
| Non-SD client code should include Core/Hardware/SD/filesystem.h only; asyncfatfs/SPI/raw SD details are private | 017 |
| SD layout: Core/Hardware/SD/filesystem.c/h facade, kitBrowser kit-only, SPI/ for bit-bang transport, asyncfatfs/ for FAT/block shim | 017 |
| Filesystem filetype registry owns .snd/.pat/.prf/.all/glo.cfg extensions and add-a-filetype documentation | 017 |
| `glo.cfg`/ALL globals policy: no versioning; 22-byte legacy accepted with defaults, 23-byte current accepted, other lengths safe-prefix/default fallback + `check&save` warning | 025 |
| Pattern/performance/all load/save use async streaming state machines; do not stage large files in RAM | 017 |
| .prf/.all format: name[8], version=2, 64-byte meta, 512-byte kit block, pattern payload without second .pat name | 017 |
| Pattern/performance/all loads show "Loading pattern", lock page changes while busy, then repaint load screen with cursor on file number | 017 |
| Empty pattern/performance/all load slots are canonical no-ops: OK on Empty does not enter storage-busy UI | 017 |
| Typed async name completions are tagged by save type/slot; stale completions from fast encoder spins are ignored | 017 |
| Menu display repaints preflight lcd_queueFree() so cursor/data half-pairs cannot be partially dropped under LCD queue pressure | 017 |
| CPU-use widget is a DWT CYCCNT event-based audio queue-free pressure meter, not generic MCU utilization | 017 |
| Global menu page 4 now shows read-only cpu/CPU use time; Trigger Out2 PPQ and Trigger Gate Mode were removed from the displayed page | 017 |
| `menuPages.h` globals rows are fragile: early `TEXT_EMPTY`/`PAR_NONE` can block later entries, so reordered globals need manual table verification | 025 |
| PERF LEDs: solid SELECT LED is currently playing pattern; blinking SELECT LED is queued/viewed next pattern until ACK | 017 |
| VOICE SELECT LED must be restored to menu_getSubPage() after switching voices | 017 |
| Boot splash text is "Sonic Potions" / "LXR Drums V0.37"; screensaver uses explicit lcd_turnOff/lcd_turnOn and clears on exit | 017 |
| knowledge_files/LXR-master is read-only reference material; do not modify it | 018 |
| App flash ends at 0x0807FFFF; sectors 6-11, 0x08080000-0x081FFFFF, are sample storage | 018 |
| sampleFlash.c must reject erase/write below sector 6 | 018 |
| Load:[Samples ] wipes and reinstalls accepted WAVs from /samples | 018 |
| Load:[SampLoop] appends looped accepted WAVs from /loops and preserves existing samples | 018 |
| Sample WAV support is mono PCM 16-bit 44.1kHz; unsupported files are silently skipped | 018 |
| Sample order uses full long filename when present, lexicographic with ASCII case folded; not natural numeric sort | 018 |
| Sample display name preserves case and compresses long stems as first4 + CGRAM char 0x00 + last3 | 018 |
| SampleInfo.size is uint32_t metadata, high bit is loop flag, lower 31 bits are frame count | 018 |
| LONG SAMPLE PLAYBACK NOT FINISHED: Oscillator.c still indexes with legacy phase >> 17 path | 018 |
| Modal sample install must suspend audio and stop sequencer before flash writes, then resume audio | 018 |
| AUDIO_DMA_FRAMES=96 gives the hardware render-slot budget 2.18ms; OUTPUT_DMA_SIZE=32 is the canonical DSP/control block (corrected from 16 in Session 019) | 010, 017, 019 |
| Runtime kit/all/performance load completion must use chunked sound apply (`menu_startSoundApply()` → `preset_tickDrumsetApply()`); keep boot-time pre-audio apply synchronous | 027 |
| TIM3 owns sequencer at 4 kHz (IRQ29, priority 2): processRealtimeEvents → triggerJacks_tick → seq_tick; do NOT add these back to main loop | 019 |
| TIM2 is a shared free-running 1 µs timestamp counter (PSC=107); do NOT reset on pulse; use unsigned delta subtraction | 019 |
| MidiRealtime.c/h: 32-entry timestamped SPSC ring for MIDI_CLOCK/START/CONTINUE/STOP; push in USART3/USB ISR, pop in TIM3 | 019 |
| Voice trigger ring: 32-entry VoiceTriggerEvent SPSC; all noteOn/Off enqueue; voiceControl_processPending() drained at audio boundary | 019 |
| Jack event ring: 16-entry; push in EXTI4/EXTI9_5, pop in TIM3; CLK IN = PD4 EXTI4 rising edge, RST IN = PD5 EXTI5 rising edge | 019, 025 |
| PAR_EXT_SYNC (SyncInpt): values off/usb/din/pls/aut; PAR_BPM minimum is now 1 — value 0 no longer means external sync | 019 |
| AUTO sync priority: jack > DIN MIDI (500 ms hold) > USB MIDI > internal free-run | 019 |
| CC1 on global MIDI channel targets Morph; future descriptor/per-voice morph conversion is 0..126 → value * 2, 127 → 255 because storage/menu Morph is 0..255 while MIDI CC is 7-bit | 019, 032 |
| BAR1/BAR2 call midiParser_playVoiceMidiNote(voice, vel); notes record through MIDI path; do NOT revert to direct voiceControl calls | 019 |
| Default voice MIDI notes: Drum1=36 … Drum7=42; overridden by CC2_MIDI_NOTE per-voice | 019 |
| RST IN semantics: PD5 GPIO input pull-up, EXTI5 rising edge, resets to pattern start without toggling transport | 025 |
| DIN TX FIFO is dual (realtime priority + normal); TXE interrupt driven; uart_sendMidiByte() is non-blocking | 019 |
| EXTI4 = IRQ10 (CLK IN PD4); EXTI9_5 = IRQ23 (RST IN PD5); USART3 = IRQ39; TIM3 = IRQ29 — all now in startup vector table | 019 |
| Do NOT call seq_tick(), midiParser_processRealtimeEvents(), or triggerJacks_tick() from main loop — TIM3 owns them | 019 |
| DIN TX FIFO inserts and USB MIDI writes from foreground must use short critical sections to avoid TIM3 interleave | 019 |
| RV5-RV10 sliders are not base volume params; they feed `slider_vol[]` and are applied as mixer-stage multipliers after voice synthesis | 020 |
| Slider gain is always refreshed from ADC DMA in `adc_checkPots()` (no hysteresis gate in audio path) | 020 |
| Slider zipper reduction path: per-block gain interpolation in mixer + optional log taper in `slider_raw_to_float()` | 020 |
| `SLIDER_LOG_TAPER_DB` controls taper depth (0=linear; higher=more audio taper). Session 020 default: 60 dB | 020 |
| OUT1L/OUT1R/OUT2L/OUT2R jack-detect mapping is PD6/PD7/PB4/PB6; no plug=LOW (GND), plug inserted=HIGH | 021, 025 |
| All four jack-detect pins are retained state sampled by the 500Hz foreground service; PD6/PD7 use internal pull-ups and EXTI is masked | 025 |
| USE_AMP_FILTER is never defined; dither call in calcDrumVoiceSyncBlock() is compiled out in both LXR-master and our port | 022 |
| sample_mx_t = int32_t carrying a signed 24-bit value; int16 voice outputs enter mixer as int16<<8 via bufferTool_convertInt16ToSampleMix() | 022 |
| sampleMix_toS24() must NOT right-shift before clamp — the <<8 scale is already in the value; do not re-add >>8 | 022 |
| Voice sync-block APIs (DrumVoice/Snare/CymbalVoice/HiHat) remain int16_t* — widening deferred; conversion to sample_mx_t happens in mixer | 022 |
| distortion.h/.c remains int16_t* — widening deferred; see DITHER_AUDIT.md pinned-for-revisit section | 022 |
| dth global menu option (short dth, long 16bitDth, DTYPE_ON_OFF, default off) is designed but not wired; full plan in DITHER_AUDIT.md Steps 1–8 | 022 |
| pack_half() now emits true signed 24-bit payload [MSW,LSW] from sample_mx_t; DMA frame LSW is no longer forced to 0x0000 | 022 |
| Session 023 working source is the local directory `lxr02-037_port/`; future logs should refer to working repository status, not a source archive | 023 |
| TIM6 is now priority 6 and only increments counters + schedules foreground service; shift-register exchange, PB4/PB6 jack detect, encoder-button debounce, and endless-pot scan run in `timebase_serviceFrontPanel()` | 023 |
| TIM7 LCD drain is 5kHz at priority 7; keep the SPSC queue and use `lcd_waitForIdle()` only for rare modal paths that already suspend audio | 023 |
| Slider log taper uses a 4096-entry LUT built from `SLIDER_LOG_TAPER_DB`; `adc_checkPots()` should not reintroduce foreground `powf()` calls | 023 |
| `OSC_WAVE_INTERP_MAX_ACTIVE=2` is the current active cap for waveform interpolation targets per 32-frame DSP block; user-sample interpolation stays enabled | 023 |
| Current ITCM test state is oscillator-only: `ENABLE_OSC_INITCM_CODE=1`, `ENABLE_EFFECT_INITCM_CODE=0`; filter/distortion ITCM tested worse on CPU monitor | 023 |
| `Load:[Samples ]` now installs `/samples` then appends `/loops`; there is no separate visible SampLoop menu entry | 023 |
| `AUDIO_DMA_FRAMES=96` remains the stable hardware DMA half; 128 needs an 8KB `.dma_nocache` MPU/linker redesign because the two audio DMA buffers alone fill 4KB | 023 |
| Clear mode owns encoder turn and click before edit-mode toggling: turn selects clear target, click executes clear | 024 |
| Clear mode should stay armed after SHIFT+COPY until both SHIFT and COPY are released; SHIFT release alone must not cancel if COPY is still held | 024 |
| README now stops at front-matter/hardware/clock summary; MEMORY is the canonical verbose home for known issues, critical reminders, and moved historical details | 024 |
| Load/save button glitch: menu_resetSaveParameters() must be called AFTER menu_activePage is updated in menu_switchPage() case LOAD_PAGE — fix documented in LOAD_SAVE_GLITCH_ASSESSMENT.md, not yet applied to menu.c | 026 |
| afatfs_fread() returning n==0 does NOT mean EOF — it means the SD buffer is not ready yet; always use n==0 && afatfs_feof(op_file) for EOF detection | 026 |
| filesystem_loadName_tick() and filesystem_loadKit_tick() phase 2: malformed/zero-byte files now set name to "-       " and close cleanly; kit loads abort with FS_STATUS_ERROR before touching parameter_values[] | 026 |
| PAR_EXT_SYNC (midi auto-sync) occupies the parameter slot where PAR_FETCH lived in LXR037 — potential cross-system file interchange mismatch at that offset; TODO before any LXR037 file interchange | 026 |
| SceneData must initialize before tagged DSP runtime construction; Scene activation image-applies all six final types before the all-source two-LFO-pair/velocity rebind, and boot starts the exact ordinary Scene worker after audio startup | 044 |
| Load:Bank index residency is not selection readiness: Menu must preview the highlighted Bank's `00..15` children and gate input until the destination mask is published | 044 |
| Pure root Scene/Bank Load ends with a read-only `.hcindex` reload after DSP apply; only a Save that mutated Kit/Scene/Bank owns physical parent rescan and full index rebuild | 044 |
| The committed Autosave implementation/drafts were explicitly rejected and are not an accepted Phase 3 baseline; the intermittent boot hang is also unlocalized despite four pre-audio timing holds | 044 |
| Session 045 accepted Autosave baseline is commit `326a8a1`: 34,768-byte `.hcprms1/.hcprms2` records, one 3,856-byte canonical SRAM mask, a 4,608-byte transaction patch cache, 1,536 gets per write, 256 mask positions per foreground tick, five-second debounce, and 250 ms backlog continuation | 045 |
| Session 045 Phase 1 covers change-aware scalar Bank/Scene/Kit/Instrument endpoint owners; whole-object Load/Save publication is still Phase 2 and is not accepted merely because region-marker stubs exist | 045 |
| `settings.cfg` remains version 1 and now includes `autosave` plus sixteen `scene_source_NN` values; SRAM provenance is exactly 32 bytes, but the full source/update/error/off-on hardware matrix remains open | 045 |
| `DEV_MODE_DIAGNOSTIC` is screen-only and disabled; `DEV_MODE_LOGGING` is file-only and enabled. Never make either diagnostic perform the other mode's work or add timing/file perturbation to the operation being observed | 045 |
| Files ending in `.failed`, `_failed.c/.h`, or `_failed.md` preserve the rejected post-`326a8a1` Phase 2 attempts for diagnosis only; they are not production source, an implementation plan, or evidence of accepted behavior | 045 |
| Session 046 closes at commit `c9807fa`: the retained firmware includes ten-second boot filesystem deadlines/detail codes, failure-transparent Kit/Bank boot handling, duplicate-safe HCNAMES absence proof, and the corrected `D/S/A/V/M/C/P/T` autosave lifecycle trace | 046 |
| Phase 1 scalar coverage is accepted complete for user-testable owners: Scene, Kit/Instrument, and Scene-owned MIDI channel/note. There are no user-editable Bank scalar values in the current UI; do not reopen a vague coverage-matrix task | 046 |
| Current logging files at `c9807fa` are `/bootlog.bin` and `/asavetrc.bin`; duplicate physical entries remain possible. The failed unified `/devlog.bin` experiment is not current code and must not be restored mechanically | 046 |
| All autosave CRC work must be bounded across foreground ticks before further runtime save/load pacing work. The reverted blind 1 ms pacing experiment caused severe boot/load/save regressions and delayed, rather than removed, audio glitches | 046 |
| `/.hcnames` is the sole 129-row resident identity/provenance register: paired `name<TAB>source` records use `-`, `?`, `000..999`, or `@`; its filesystem-owned 258-B source cache replaces the retired 32-B SceneData source array. `settings.cfg` is now a 17-line source-free schema and accepts old `scene_source_NN` keys only to ignore them during migration | 048 |
| Successful root Instrument Load immediately marks type plus owned Normal/Morphable Morph payload; compatible InstrumentMrp marks only Morphable Morph payload. Hardware accepted `J=0x03`, `I=0x07`, 76/76 root bytes, and generation-3 A/B proof of a Drum-2 Morph-only change. HCPRMS names are not identity authority; HCNAMES is | 048 |
| Session 049 scope is only normal Kit Load, root Scene Load without Pattern, and selective Bank Load mutation marks, one owner boundary and hardware fixture at a time. Do not combine it with writer exclusion, boot reader, Save-side marking, KitMrp, recursive delete, or active-Scene Bank behavior | 048 |
| A foreground-poll count is not a time budget — `filesystem_tick()` runs ~7,600×/second on this build; a 300,000-poll Bank Save/Load watchdog fired at a fixed ~39.5 s regardless of Bank size or card speed, aborting mid-write. Removed outright, not replaced with a corrected counter | 057 |
| `filesystem_finish(FS_STATUS_ERROR)` is not cancellation — it releases the shared facade without draining in-flight AsyncFATFS callbacks/handles. Aborting a stall detector while a callback may still be live let a later callback overwrite the next operation's shared `op_file` (observed: trace bytes written into an orphaned Bank instrument file). Only abort a phase proven to own no pending callback | 057 |
| `AFATFS_MAX_OPEN_FILES` must stay 5 — bumping to 8 to test a handle-exhaustion hypothesis was disproven by trace evidence (handle count 0 between Bank Save children, 1 immediately after each child-directory create) and reverted. `sizeof(afatfsFile_t)` is 188 bytes on this target, not the historical 328 | 057 |
| Bank Save is per-Scene delete-then-write, not total-tree-delete-then-recreate — a partial `Save:[Bank]` (subset mask) no longer deletes non-selected resident children | 057 |
| v4 PAT4 binary Pattern format: 10,656 B (160B header + 1,792B addr + 512B bitmap + 8,192B pool), CRC32C at offset 14, generation counter at offset 10, magic "PAT4" | 063 |
| `pat_scene_region_t` is the per-Scene SRAM struct: 10,519 B × 16 Scenes in SRAM1; Option B accessors `pat_sceneRegion()` / `pat_sceneRegionMut()` | 063 |
| HCNAMES is 145 rows: row 0 Bank, 1..16 Scene, 17..32 Kit, 33..128 Instrument (6 per Scene), 129..144 Pattern (1 per Scene, no type field). `AUTOSAVE_HCNAMES_ROW_COUNT` is 145 as of S064 | 063, 064 |
| `filesystem_requestLoadPatternForScenes(slot, scene_mask, cb)` is the root Pattern Load API with mask validation and fan-out `memcpy` of `pat_scene_region_t` | 063 |
| Pattern Save must set `op_scene_load_scene_mask` to the single `op_pattern_scene` bit for HCNAMES multi-row publication compatibility | 063 |
| HCPR is format v2 (34,768 B unchanged geometry); v1 records are rejected by the Pattern-aware reader. Pattern identity/payload never enter HCPR — they live in HCNAMES rows 129..144 and the 32 hidden PAT4 files | 064 |
| Pattern AutoSave uses 16 independent hidden root A/B pairs (`/.pat00a/b` through `/.pat15a/b`), a separate 16-bit dirty mask, one 10,519-byte immutable snapshot, and per-Scene nonzero generation baselines. Pattern is the lowest-priority background claimant after settings, trace, and scalar HCPR | 064 |
| Pattern AutoSave `@` source is `FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE == 0x1ffc`, distinct from Instrument-direct `@ == 0x1ffd`; only HCNAMES rows 129..144 may carry it | 064 |
| Pattern snapshot admission is deferred while `seq_recordActive` or `seq_eraseActive` — the `memcpy` does not mask TIM3 or any interrupt | 064 |
| Pattern AutoSave clear-before-snapshot: the dirty bit is cleared before `memcpy`, a later mutation re-sets it, any writer error re-arms it, and successful completion publishes `R` only if no post-snapshot edit occurred | 064 |
| Boot Pattern reader applies the highest-generation valid hidden PAT4 winner only when the HCNAMES Pattern row is `@` and generation is nonzero; missing/corrupt candidates never empty scalar Scene state | 064 |
| Explicit root Pattern Load and Scene/Bank directory Pattern loads reset the destination generation baseline to zero, starting a fresh AutoSave lineage | 064 |
| `filesystem_cacheCurrentBankSceneNameBlock()` must cache the Pattern HCNAMES row (row 129+scene_index) alongside Scene/Kit/Instrument rows — the S064 fix for the `Empty|@` Bank Load defect | 064 |
| `tools/decode_devlogs.py` operation-name table must match the `fs_internal_op_t` enum in `filesystem.c` (50 entries as of S064); Session 064 synchronized it after the S061/S063/S064 insertions broke labels after operation 8 | 064 |
| Step automation entries are 2 bytes LE in the pool block (bits 15..9 = 7-bit value, bits 8..0 = 9-bit `instrument_param_id_t`), stored after specials, count in header bits 5..0; uniqueness invariant enforced at write time | 065 |
| `seq_drainPendingAutomation()` must run inside `audio_check_and_render()` immediately after `voiceControl_processPending()` — placing it elsewhere creates an ordering race where trigger restore undoes automation | 065 |
| `seq_restoreAutomatedParameters()` reads `morph_interpolation[]` (the morph-crossfader result), NOT `instrument_parameters[]` (raw Scene A); it runs before `instrumentManager_triggerTrack` in `voiceControl_triggerNow` | 065 |
| `seq_automation_dirty[6]` (48 B) is the per-slot dirty bitmap; cleared on `seq_init`, transport stop, and `seq_setStepIndexToStart`; `__builtin_ctzll` bit-scan on Cortex-M7 | 065 |
| Automation pending buffer is 32 entries × 6 B = 192 B in `sequencer.c`; ISR writes, foreground drains, `(step_id, target)` debounce coalesces same-step rewrites | 065 |
| `menu_automationValueMax(descriptor)` returns dtype-aware upper clamp: DTYPE_MENU returns table count−1 (except MENU_WAVEFORM→127), DTYPE_ON_OFF/MIX_FM→1, DTYPE_LFO_POLARITY→2; `menu_formatAutomationValue3(descriptor, value, buf)` formats 3 display chars by dtype | 065 |
| `numtostrpu(buf, num, pad)` writes exactly 3 characters to `buf[0..2]` — do not point it at a 2-character field or it overflows into the adjacent column | 065 |
| `getMenuItemNameForValue()` lacks OOB checking for non-waveform menu tables; `menu_formatAutomationValue3()` bounds-checks before calling it | 065 |
| Makefile now has `-MMD -MP` + `-include $(OBJS:.o=.d)` — header dependency tracking active; the old `make clean` requirement after header edits is obsolete | 070 |
| HCNAMES flush at browser domain transitions must install destination state BEFORE flush so completion callback dispatches to the correct context (Appendix A1-A4 ordering) | 070 |
| `menu_selectionGeneration` (`uint8_t`) tags async name/preview callbacks; stale completions (generation mismatch) are silently discarded — Kit/KitMrp/Instrument loads no longer gate via `menu_storageBusy` | 070 |
| `seq_evaluateStepCondition()` reads specials BEFORE the trigger-active check; `step_allowed` gates both trigger and automation; erase is independent of probability | 070 |
| Scene automation targets (IDs 384..403) use runtime-only overlays (`morph_step_override[]`, `slot6_track7_decay_step_value`, `preset_applyVoiceAudioOutRuntime()`), NOT retained Scene/Kit setters — prevents AutoSave thrashing and user-value corruption | 070 |
| `seq_scene_automation_dirty` (`uint32_t`) bitmap + `seq_restoreAllSceneAutomation()` walks bitmap and restores from retained SceneData on transport restart — mirrors the voice-parameter dirty/restore model | 070 |
| `seq_restoreAllAutomation()` must run in `seq_setStepIndexToStart()` BEFORE `seq_clearAutomationDirty()` — clearing without restoring loses dirty overlays | 070 |
| `seq_setRunning()`: stop sets `seq_running=0` first, start sets `seq_running=1` last — closes TIM3 preemption window where ISR sees running state before init completes | 070 |
| `led_activeLayers[41]` per-LED bitmap with priority: pulse > flash > blink/chase > base; `led_renderFromStack()` replaces blind `led_reset()` in all expiry paths; chase at blink priority | 070 |
| Pattern `fs_pattern_generation[]` must NOT be reset to 0 at load — seed from `winner_generation` (boot) or retain monotonic value (explicit load); zero causes older hidden file to win | 070 |
| Voice Morph automation 7→8 bit expansion: `menu_morphAutomationStore()` (0..255 → 0..127), `menu_morphAutomationExpand()` (0..126→0..252, 127→255) | 070 |
| `decode_devlogs.py` offsets shifted by Phase C source bytes: `SCENE_PARAMS_OFF=10`, `KIT_PARAMS_OFF=10`, `INST_NORMAL_OFF=13`, `INST_MORPH_OFF=85` | 070 |
| HCNAMES is **161** rows since S072 (supersedes the 145-row fact): rows 145..160 are one Effect name/source per Scene (`name<TAB>source[<TAB>R]`); HCPR AutoSave header is **v3** (v2 rejected, no migration) | 072 |
| Voice engines render **pre-volume**; the mixer applies `slider × instrumentManager_runtimeVolume()` after decimation (`mixer_voice_last_gain[]`). Volume is the last stage on every engine (S072 D1 bug fix: Snare/Cymbal/HiHat used to apply `vol` before distortion) | 072 |
| `sine_table` lives in flash; the rest of DTCM is the NOLOAD `.dtcm_fxbuf` arena (126,624 B, ASSERT ≥ 120 KiB) owned by `FxBuffer`; never zeroed by the system — "clear unless you adopt" | 072 |
| Only SceneData writes `scene_t.effect`; UI/hook Effect writes go only through the EffectsManager edit API, which fans out through the active VOICE edit mask | 072 |
| Effect target IDs: block 7 = 448 + local (0..62 automatable; 511 stays the off sentinel); `fxm` Effect Morph = Scene target 404; LFO namespace byte 8 = `fx` | 072 |
| `effects_service()` runs every render block and rescans all descriptors (no dirty notifications): Morph base (Pattern `fxm` > held FX Morph lane > retained) → interpolate → FX lock → Pattern overlay → LFO → clamps → `write_param` on change | 072 |
| Effect Pattern overlays end when the writing track plays an automation step without that parameter: TIM3 queues an Effect step marker (pending identity bit 11) before an owning track's entries; the drain's reset latch clears all overlays before a new pass | 072 |
| VOICE edit-mask gate: a Scene can join the active mask only with the same Effect type and six Instrument types (`scene_editLayoutMatches()`); `bank_revalidateVoiceEditMasks()` runs at every load-completion funnel, end of boot, and after `effects_changeType()` | 072 |
| Blank Effect/Instrument names save as `none.fx`/`none.drm` (all-space stem → `none`); an empty (NUL) stem becomes `inst` — pass explicit spaces for a blank HCNAMES row | 072 |
| Flash headroom after S072: 8,080 B of the old 480 KiB window. **S073 moved sector 6 to the application:** window `0x08008000–0x080BFFFF` (736 KiB), samples from sector 7 (`0x080C0000`); headroom 266,560 B at S073 close | 072, 073 |
| Sample flash floor is **sector 7** (`SAMPLE_FIRST_SECTOR`). `sampleFlash.c` refuses any erase/write if `SAMPLE_ROM_START_ADDRESS` differs from the linker's `__sample_flash_start`. Installs made before S073 read as 0 samples. Never roll a pre-S073 image back over a grown image without reinstalling samples | 073 |
| Every boot checks a stamped CRC32 per application sector (`flashImage.c`, `.image_check` in sector 1, `tools/stamp_image_check.py`). `Img BAD s:…` names a sector the bootloader failed to write. The bootloader is still unproven past `0x08080000` | 073 |
| **Constant-CPU rule:** never save CPU by skipping DSP work because something is inactive, silent or at zero; budget the worst case with everything active | 073 |
| Instrument descriptor rows carry a flash `special` writer tag (`IM_SPECIAL_*`); `instrumentManager_writeSpecialRuntime()` switches on it. Tag new rows and run `make -C tools/dsp_test special_tags` | 073 |
| DMA buffers (`.dma_nocache`, MPU region 1) are **Normal non-cacheable** (was Strongly-Ordered); `pack_audio_half()` must end with `DSB` | 073 |
| DSP refactors are proved on the host with `tools/dsp_test/` (host comparison + ARM `fpseq.py` check; `DSP_TEST.md`) | 073 |
| `SRAM_MANIFEST.md` is now `STORAGE_SRAM_MANIFEST.md` (flash, sample flash and RAM in one place) | 073 |
| Copy/clear lives in `Core/Menu/CopyClear/` (session, copyOps, clearOps, copyClearService); reference `COPYCLEAR_UTILITIES.md`. Pattern data never fans out; Scene children (Instrument, Kit, Effect, FX sequence, `send`) fan out through the destination's edit mask | 075 |
| Every Scene pool keeps a permanent **132 B swap block** (top 33 chunks); usable pool is **8,060 B** (2,015 chunks). Only the exclusive holder (`patSvc_beginExclusive()`) may use the raw block API | 075 |
| While a copy/clear operation runs, AutoSave, Pattern AutoSave, trace, settings writers and the Pattern repair epoch do not start (`copyClear_backgroundSuspended()`); the 9 kB name cache is lent lazily and other filesystem ops are refused while lent | 075 |
| Global `srt` is retired: AutoSave Scene cell 7 reserved (written 127), Scene target 390 a placeholder, PERF cell is `fxm` (Effect Morph) | 075 |
| **Automation always wins** until the voice's next trigger: every Morph-base runtime write is guarded by `seq_automationHoldsParameter()`; a menu edit applies only that parameter's interpolation; external MIDI CC is lowest priority (stores the clamped Normal endpoint; the Morph sweep applies it) | 075 |
| One pan rule: stored 0..127, **63 = centre = display `0`** (`DTYPE_PM63`); Effect stereo balance laws are centred on 63; mono laws unchanged | 075 |
| FX send has Normal/Morph endpoints (`fx_send_morph[6]`, AutoSave Scene cells 45..50, `sceneset.scg` `fx_send_morph`); Scene parameter count is **51** | 075 |
| `pat_background_region` (10,519 B, 17th region) replaces `pat_autosave_snapshot`: used by Pattern AutoSave snapshot, copy/clear overlap paste pool, and future Bank Load staging; never a playable Scene | 077 |
| `ccSvc_snapTable[128]` (256 B static) holds the paste source table; removed from the 9 kB name buffer. `CC_SNAP_OFFSET` widened to `0x0FFFu` | 077 |
| `filesystem_patternSnapshotInUse()` returns nonzero during autosave drain phases 2–6; copy/clear overlap waits on this gate, not the retired `ccSvc_ensureScratch()` | 077 |
| Per-track Scene playback: `seq_perTrackPattern[7]` maps each track to its played Scene; `seq_perTrackActive` flag; ISR reads played Scene per track for region/specials/automation | 077 |
| `preset_startSingleVoiceApply()` / `preset_tickSingleVoiceApply()` factor single-voice instrument apply from the drumset worker with supersede coordination | 077 |
| `preset_getSlotPlayedScene(slot)` returns the played Scene for a voice slot, used by the mixer for live fader/send reads | 077 |
| PERF hold-VOICE+press-SEQ gesture assigns tracks to Scenes; double-click on SEQ toggles per-track override; PERF VOICE release without action toggles mute. `DOUBLE_CLICK_TIMEOUT 300u` | 077 |
| Background `.hcnames` rewrite must NOT raise `menu_storageBusy` — it locks mode switches/encoder/pots/widgets/copy-clear for ~3 s. Use a lightweight callback (`menu_residentNameDeferredFlushComplete()`) instead | 077 |
| `menu_endResidentNameScratchSession()` must guard `filesystem_status() == FS_STATUS_BUSY` — without this guard, re-entering Load/Save during a write triggers a spurious FsErr overlay | 077 |
| Scene morph copy/reset fans out through `bank_sceneFanoutMask()` like `copy kit`/`clear fx`, NOT like `copy scene`/`clear scene` (which exchange/reset the edit mask) | 077 |
| `CC_KIND_BAR_TO_STEP` (6): cross-kind paste uses bar source geometry (src×16) with step destination geometry (job->start directly); no identical-paste check | 077 |
| PERF morph automation underline: `va_searchPerfMorphMask` (7-bit), `menu_applyPerfMarkers()` walks 4 visible compact-view cells; the scan/classify/render pipeline was extended to PERF page | 077 |
| Instrument automation resets once per step, at the step's **first** trigger (delayed hit, first roll hit, or roll renewal); a per-voice pending-reset mask (`voiceControl_pendingReset`) carries it, and deferred steps queue their automation at fire time | 081 |
| R12: a menu edit of an Instrument parameter beats its automation until that voice's next trigger, a transport change or a Scene change (`seq_menuOverride[6]`); other targets: the menu value applies until their next automation | 081 |
| R13: Effect parameter = menuHold > FX lock (its step only) > track overlay > menu; the FX Morph lane is one-step | 081 |
| Step roll table is 96-PPQ ticks `{0,48,32,24,16,12,8,6,4,3}` (`off 1/8 8tr 16 16t 32 32t 64 64t 128`); stored roll indices shifted with no migration | 081 |
| LiveRecord never calls buttonHandler or MidiParser, and the Sequencer never calls LiveRecord. One deviation: LiveRecord includes `menu.h` for `menu_automationTargetRecorded()` (Hardware fix 1) | 081 |
| `asm` (per-track Pattern setting, PAT4 track-header byte 5): linear ramps between consecutively played automated steps; ramp samples are automation writes (`seq_writeInstrumentAutomation()`); keep `seq_rampNextStep()` in step with the play-mode switch | 081 |
| `LIVEREC_AUTOMATION_FIRST_CHANGE` (`config.h`, default 1): live record writes a parameter's first change in a step, at once | 081 |
| The master morph `mrp` is never recorded or automatable; individual voice/FX Morph edits are recorded with their captured value (`liveRec_morphValue[7]`) | 081 |
| LED pulse/flash deadlines compare by signed 16-bit distance (`led_timeReached()`); never `time_sysTick > end` | 081 |
| `seq_drainPendingAutomationTo(limit)` replaces `seq_drainPendingAutomation()`; runs inside `voiceControl_processPending()` after restore and before fire. A step's own automation lands before its trigger (D6) | 087 |
| `voiceControl_processPending()` is prepare → drain → fire: `voiceControl_prepareTrigger()` (restore), `seq_drainPendingAutomationTo(mark)`, `voiceControl_fireTrigger()` (trigger). The old `seq_drainPendingAutomation()` call in `main.c` is removed | 087 |
| `osc1_type` (`typ`): selector row (not morphable, stored single-ended, applied before Morph image); `INSTRUMENT_PARAM_FLAG_SELECTOR` 0x08; `DTYPE_MENU` id 4 (`MENU_OSC_TYPE`); step-automatable (no ramp). A missing key loads 0 (`wav`) | 087 |
| Sample flash catalogue v2: 8 KB at `0x081FE000`, magic `"LXC2"` (programmed last), 128 × 28 B sample entries, 128 × 20 B wavetable entries. Items from `0x080C0000` | 087 |
| `sampleInstall_commit()` writes the header once (magic last); `sampleInstall_abortItem()` never rewinds the cursor onto programmed flash | 087 |
| Sample/loop readers use Q20.12 phase (`OSC_SAMPLE_PHASE_SHIFT` 12); ≤ 2²⁰ points per sample. Eight loops: smp/slp × {plain, FM, sync, ring} in `.itcm.s087` | 087 |
| Wavetable readers: any frame length (UMULL indexing). One-frame base loop. Frame blending claims one of two interpolation slots (sticky, stamps 1..255 never 0). `osc_wtbPlanBlock()` splits at frame crossings | 087 |
| Modulator `wav` list after A21/A22: stock 0–7, then s01..sNN, l01..lNN, w01..wNN. 127-entry limit. Modulators get no `typ` or `pos` rows | 087 |
| `pos` on samples: linear difference, one-shot edges clamped (0 / past end = ended), 4× speed cap, fixed loop region, re-anchor on type change. `pos` on `wtb` = frame position | 087 |
| Display name rule (P2): first 4 + last 4 for names over 8 characters (`storage_displayNameFromLfn()`). Takes effect on next Sample upload | 087 |
| `osc_modulatorTrigger()` restarts a modulator's sample at start on every hit for `s` entries. Called from Drum and HiHat triggers; stock waves and `l`/`w` return immediately | 087 |
| Transient click sample list: Snp, Ofs, 12 built-in clicks, then s01..sNN. New sample loop 20 instr/sample; built-in click stays at 22. No worst-case CPU increase | 087 |
| v1 sample loops and dormant `wav` interpolation removed in S087 P1 (`osc_interp_a/b`, `osc_syncWaveform()`, v1 cache, four dispatcher entries, `stub_silence_buffer`); ITCM dropped from 15,032 to 12,640 | 087 |
| Sine table is 1,024 points (`TABLESIZE` 1024); readers `>> 22`, fraction mask `0x3fffff`; was 4,096 / `>> 20` / `0xfffff` before S095 P2 | 095 |
| FxBuffer arena prefix: first 512 B (`SK_PREFIX_BYTES`) reserved for 64 B control block (`sk_ctl_t`) + 448 B type state header; usable ring starts after the prefix | 095 |
| Effect type enumeration after S095 P4: OFF 0, CrumpBit 1, Delay 2, Reverb 3, Echo 4, count 5. StereoFilter removed | 095 |
| Space effects are 100% wet send bus (no mix parameter); dry path kept for handoff only; `vol` stays 127 | 095 |
| Feed-through handover: on effect type change, old tail is read from old ring and injected into new effect's loop via `sk_feedBegin()`/`sk_feedRead()` compiled loop variants; slot lock reserves one interpolation slot during feed | 095 |
| Drain into OFF: outgoing effect keeps rendering with muted input until tail reaches −80 dBFS or 6 s ceiling; EffectsManager owns the logical/physical type split | 095 |
| Reverb runs at half sample rate (22.05 kHz) with 11-tap halfband decimator/interpolator; always 64 KB ring | 095 |
| Colloid is the 6th instrument type, Basic class: 12 free-running oscillators (or 6 PWM) with integer pair loops, division-free TPT SVF filters, mid/side stereo positioning, ADSR with sustain switch; voice struct 1,112 B after P3; 50 rows, 8 pages | 095 |
| Colloid `sus` (sustain switch) holds only while transport runs (`susOn = sus && seq_isRunning()`); transport stop releases all Colloid voices | 095 |
| Colloid pair loops in ITCM: `.itcm.s095p2` (plain/PWM Rec), `.itcm.s095p3` (PWM Sin/Tri/Saw warp loops) | 095 |
| `fbk` unity for Space effects is parameter value 100 (not 106); `fbk` range 0..1.20 | 095 |
| Compressor threshold −8..−40 dBFS (was −3..−30); makeup reference −20 dBFS (was −12); filter drive floor 1.0 (was 0.4); half makeup on voice distortion via `distortion_makeup[128]` table | 095 |
| Handoff record `fxbuf_handoff_t` is 196 B (+16 B from S095 P1 feed-through fields) | 095 |
| Flash after S095: 720,084 B; ITCM: 15,232 / 16,384 B; CPU budget: Basic 19,620, Advanced 21,803, Effect 16,634, shared mixer 12,784 | 095 |
| Elastic seating (`sk_seat()`): arena divided between Effect and voice units; growth happens at the wrap point when write head crosses old end; `sk_feedCut()` aborts a feed if a share change removes coverage | 095 |
| Colloid pitch slew (P3 F3): per-oscillator `pitchCur[o]` slewed in log2 Hz, `alk_exp2f` per oscillator; `por`/`pmd`/`lgt` removed | 095 |
| Colloid intervals (P3 F4): `in1`/`in2`/`in3` are PM63 semitones; `o mod 4` grouping; `colIntervals`/`colMember`/`colRatio` removed | 095 |

---

## Append Template

```
| 0NN | YYYY-MM-DD | working repository status/path | One-line topic |
```

```
### 0NN — Title (YYYY-MM-DD)
One paragraph summary.
- **Find here**: comma-separated topics
```

Add any new cross-session facts to the Key Cross-Session Facts table.

### 037 — Failed Morph/Kit Save Expansion Attempt (2026-07-15)
Attempted Morph Kit/Instrument save expansion, asyncfatfs LFN rename/replace policy, menu exposure fixes, and repeated Kit Save repairs. User hardware testing failed: Kit Save still does not create/load a usable Kit directory, and optimistic cache insertion briefly made nonexistent/unloadable Kits appear in the list. Treat this session as failed and high-risk; next session should isolate or roll back rather than stack more patches.
- **Find here**: failed Kit Save, failed KitMrp/InstrumentMrp expansion, asyncfatfs LFN rename/replace attempts, fake Kit cache issue, rollback boundary notes

### 038 — Save/Load Repair, KitMrp/InstrumentMrp Save, And Asyncfatfs Documentation (2026-07-15)
Recovered from Session 037 by removing broken Scene/Kit/Morph save remnants, rebuilding Kit Save on recursive directory replacement and verified exact-card scan behavior, restoring Instrument Save without corrupting root `Instrument/`, adding diagnostic filesystem error reporting, and tightening Load/Save hardware UI behavior. `Save:[KitMrp]` and nested InstrumentMrp Save now use new-format text payloads with current interpolated values written to both endpoint sections, while resident kit/instrument names remain unchanged. Added/updated Session 038 source-of-truth logs, filesystem specs, and asyncfatfs reference documentation.
- **Find here**: Session 037 cleanup/correction, recursive Kit overwrite, filesystem error overlays, Save:[KitMrp], InstrumentMrp Save projection, Load/Save endless-pot/BAR behavior, asyncfatfs API reference

### 039 — Scene/Bank Directory Bridge And Draft Pattern Persistence (2026-07-16)
Implemented Scene-owned per-voice mix settings, root Scene Load/Save, BankData, Bank scan/load/save, Bank-first boot fallback, `Bank/000 Slak/00 Slak` fixture generation, and the source move to `Core/Bank/Scene/`. Hardware retests fixed Save Scene reachability, OK/OW completion cursor reset, per-voice VOICE `mix` Scene setting pages, the no-file-self-name rule, Scene/Kit/Bank retained-name seeding, Scene Save root-wipe prevention, Bank child Scene re-entry, Load Bank OK affordance, universal `none` defaults, `ERR BnkL06` display-name open-key failure, and hidden diagnostic menu entries behind `CONFIG_DEV_MODE`. Scene/Bank saves now emit draft v2 text `pattern.pat` rows with 128x7 step-active bits plus per-track length/scale while still loading v1 placeholders.
- **Find here**: Scene data ownership, Scene Save/Load, BankData, Bank Load/Save, Bank boot fallback, Scene/Bank deletion safety, `ERR BnkL06`, no `name=` fields, universal `none`, v2 pattern.pat draft, Dev Mode Load/Save diagnostics

### 040 — Sixteen-Scene Bank, Compact Parameters, And Exact Async Cleanup (2026-07-18)
Verified and documented the current 16-Scene Bank workspace, v2 bankset manifest and strict settings.cfg, compact byte Instrument parameter/target tokens, and native identity-based AsyncFATFS tree deletion. Fixed hardware-confirmed ERR BnkL14: Bank Load now resets Scene child-discovery scratch before every delegated Bank-local Scene, preventing a Kit/pattern/effect name from child 00 being reused for child 01. Captured the remaining AsyncFATFS work as API-truthfulness, parent-relative capability, delete hardening, move/copy, and crash-recoverable replacement recommendations; reconciled active filesystem/API specifications with current code.
- **Find here**: 16-Scene Bank persistence/UI/apply, byte parameter target contract, settings.cfg scope, afatfsObjectId/deleteTree/removeObject, TOut06 repair, BnkL14 cause/fix, Session 040 AsyncFATFS follow-up, specification reconciliation

### 041 — Generalized `.hcindex` Cache, Bank Boot Repair, And SRAM Closeout (2026-07-19)
Completed the generalized directory-index flow for Instrument, Kit, root Scene, and root Bank using exactly one shared 1,000-row display-name cache; removed the retired per-library arrays and the former Instrument 128-entry limit. Fixed Bank boot/index regeneration and post-save Kit/Scene/Bank index refresh/display invalidation, rebuilt the complete filesystem specification from its restored copy, reconciled memory/module/asyncfatfs references, and prepared the Session 042 KitBrowser/`.hcnames` plan.
- **Find here**: one-cache invariant, 9,000-byte shared cache, 69,000-byte retired arrays, 2,013-byte KitBrowser bridge, slot-ordered root indexes, Instrument registry indexes, Bank boot reload, post-save rescan/rewrite, SRAM manifest, Session 042 pre-plan, specification restoration

### 042 — HCNAMES, Cache Disposal, Staging Separation, And Instrument Load Closure (2026-07-25)
Made root `/.hcnames` the authoritative fixed 129-row resident-name register; reduced active musical identity to one Bank, one Scene, one Kit, and six Instrument names (81 bytes); retained exactly one 9,000-byte shared `.hcindex`/HCNAMES cache; and separated it from the aligned 2,048-byte non-Pattern Kit/Scene/Instrument staging workspace. Removed resident name/stem fields, Bank child name/key arrays, File/Dir list caches, recursive delete stacks, and KitBrowser storage. Corrected the Bank boot freeze by closing redundant asyncfatfs directory handles, then accepted five 328-byte handles (+656 B) as concurrency headroom. Implemented the hidden typed `.hctmp` source above Instrument pool row `000`, extension-free display, index-first scrolling, deferred family-exit HCNAMES writes, and rapid-backspin cancellation; Instrument Load is now confirmed working. Reconciled the recovered Session 042 plans/logs into the archived handoff and permanent specifications.
- **Find here**: `/.hcnames` row contract and update state machine, `.hcindex` cache ownership, 81-byte identity, 2,048-byte stage/512-cell capacity, Pattern direct-final-SRAM policy, mask-selective Bank Load, five-handle lifetime rules, `.hctmp` Instrument `kit` row, canonical name repair, rejected shared-union/two-image designs, residual 107-byte diagnostic UI, and [042_SESSION_HANDOFF_LOG.md](042_SESSION_HANDOFF_LOG.md)

### 043 — Pattern/Runtime/Transient Storage Closeout (2026-07-25)
Replaced retained per-step Pattern state with one 112-byte `step_on[7][16]`
bitmap per Scene and made Scene/Bank `pattern.pat` v3 seven literal hex rows;
v1 remains empty and v2 imports only bits. Reduced the float slider LUT to
1,024 entries with raw `>> 2` lookup and no LUT interpolation. Replaced all
fixed per-engine voice/pool allocation with six 1,176-byte tagged runtime slots
(7,056 B total), then moved the unchanged 26,460-B transient PCM table from
DTCM to application FLASH. The final ELF uses 12,280 B DTCM and 66,780 B
SRAM1; DTCM remainder is delay-line-only and SRAM1 remainder is Pattern-only,
with user acknowledgement mandatory before any RAM increase. Full transient
hardware stress remains pending.
- **Find here**: bitmap Pattern API/v3 persistence/Full Bank conversion,
  1,024-float slider LUT, tagged union lifecycle and retired globals,
  transient FLASH address and DTCM release, RAM reservation policy, current
  manifest, and [043_SESSION_HANDOFF_LOG.md](043_SESSION_HANDOFF_LOG.md)

### 044 — Boot Scene Activation And Runtime Bank Load Closure (2026-07-28)
Made cold boot construct tagged Instrument runtime members from initialized
Scene types, separated six-slot image application from all-source modulation
rebinding, and replayed the exact live Scene-switch worker after audio startup;
hardware confirmed the initial Scene, arbitrary Instrument ownership, and both
reported LFO destinations now apply correctly. Fixed top-level Load:Bank's
zero-mask admission defect by chaining Bank-index entry into its child preview,
then harmonized root Scene/Bank Load completion as payload/HCNAMES, DSP apply,
and a final read-only `.hcindex` reload while Saves alone retain physical
scan/index rebuilds. Accepted OK/OW operations now display `...`, suppress all
cursors, lock input through their true terminal work, and always return to the
bracketed type row. Four pre-audio SD timing holds were added after one
intermittent boot report; they did not establish a reproducible fix, and the
issue is left for non-perturbing localization if it recurs. The pre-existing
autosave implementation was explicitly rejected and is not a Session 044
outcome.
- **Find here**: SceneData-before-DSP ordering, tagged runtime type invariant,
  reset/image/all-source rebind lifecycle, boot LFO target activation,
  Load:Bank index-to-preview mask handoff, `menu_storageBusy` preview gate,
  read-only root-index reload versus Save-only rebuild, HCNAMES neutrality,
  completed Bank result lifetime, unified `...`/cursor command state, SD
  pre-init/ACMD41/post-mount/pre-Bank pacing, unresolved intermittent boot,
  zero retained-SRAM growth, rejected autosave scope, and
  [044_SESSION_HANDOFF_LOG.md](044_SESSION_HANDOFF_LOG.md)

### 045 — Autosave Baseline, Settings Persistence, And Failed Phase 2 Quarantine (2026-08-02)
Established and hardware-exercised the retained autosave foundation through
commit `326a8a1`: two CRC/commit-last hidden records, bounded asynchronous
parameter draining, one canonical mutation mask, and Phase 1 scalar mutation
hooks. Added version-1 settings persistence for AutoSave policy and sixteen
Scene-source values, a one-second background settings debounce, and the boot
splash ordering correction. Later Phase 2/whole-load work changed too many
ownership and scheduling boundaries, ultimately leaving both records unchanged
and even preventing pre-existing bits from draining; all of that later work was
rolled back and preserved only in `failed` reference files. Next work should
first verify `AUTOSAVE_SETTINGS.md` end to end, establish non-perturbing
autosave observability, rerun the retained Phase 1 matrix, and only then
re-audit Phase 2 one independently testable boundary at a time.
- **Find here**: exact 34,768-byte record geometry, CRC/generation/commit order,
  one-mask ownership, 1,536-get bounded drain, Phase 1 scalar hooks, Effect and
  copy/paste stubs, `settings.cfg` schema/provenance, AutoSave ON/OFF policy,
  boot logger mode separation, splash hold correction, hardware evidence,
  unverified areas, failed Phase 2 chronology, prohibited approaches, and
  [045_SESSION_HANDOFF_LOG.md](045_SESSION_HANDOFF_LOG.md)

### 046 — Boot/HCNAMES Hardening, Autosave Trace, And Rollback Reconciliation (2026-08-10)

Closed the session at rollback commit `c9807fa`. The retained source adds a
ten-second cooperative boot-filesystem watchdog with operation/substep logging,
explicitly propagates Kit quarantine and Bank-load failures instead of
misclassifying or acknowledging them, and guards every create-capable HCNAMES
path with a case-insensitive root absence proof so a failed read cannot silently
authorize a duplicate singleton. Phase 1 scalar AutoSave coverage was accepted
complete for all user-testable parameter owners, and the corrected
`D/S/A/V/M/C/P/T` lifecycle trace was hardware-exercised after fixing its first
append callback so it no longer strands the shared filesystem facade. Later
attempts to add generic 1 ms storage pacing, unify logs into `devlog.bin`, and
combine duplicate-log work with AutoSave changes caused major regressions,
including minute-scale Bank operations, persistent audio glitches, a boot
timeout, and a partial 32,768-byte `.hcprms2`; those firmware changes were reset.
Session 047 should start from the current source, chunk every AutoSave CRC path
without sleeps, preserve the active Scene during runtime Bank Load, restore and
verify settings persistence, then address SD/audio pressure one isolated
boundary at a time.

- **Find here**: [046_SESSION_HANDOFF_LOG.md](046_SESSION_HANDOFF_LOG.md),
  Session 045 deletion-safe consolidation, KITQUAR/BANKLOAD detail codes and
  non-masking failure rules, HCNAMES absence proof, accepted scalar-test scope,
  AutoSave trace layout and scheduler callback correction, hardware evidence,
  reverted pacing/unified-log failures, current `c9807fa` authority, and
  Session 047 reimplementation order

### 047 — Bounded AutoSave CRC, Trace Arbitration, And HCPRMS Capture (2026-08-10)

Bounded every AutoSave CRC path to a retained 128-byte-per-tick work budget,
then fixed the missing-A creation selector corruption exposed by the first
boot fixture. Kept the accepted one-second `settings.cfg` writer unchanged
after user retest, and prevented optional `asavetrc.bin` flushing from
competing with an active Load/Save page; repeated playing-time Full/LoadTst
loads and overwrites had no heard glitch. One initial-record B write stopped
at exactly 32 KiB and hit the real `ASENSURE` boot deadline; added a
logging-only 64-byte, E0..E7 AsyncFATFS/SD state capsule appended to the normal
boot token solely on recurrence. Later boots created both exact 34,768-byte
records and produced no bootlog, so the lower-layer cause is captured but not
claimed solved. Deferred correct native recursive delete for stale overwrite
folders, runtime Bank Load active-Scene preservation, and a future stable-log
converter.
- **Find here**: [047_SESSION_HANDOFF_LOG.md](047_SESSION_HANDOFF_LOG.md),
  bounded CRC/cursor contract, selector fix, trace facade guard, settings
  no-change result, 32 KiB evidence and capsule decoder, build modes/RAM,
  PA2ST1/PA2ST2-3 disposition, and Session 048 boundaries

### 048 — HCNAMES Source Authority And Instrument-Load AutoSave Acceptance (2026-08-11)

Moved resident source authority entirely into paired `/.hcnames` records and
removed Scene provenance from `settings.cfg`, then completed and hardware
accepted the first Phase-2 mutation boundaries: root Instrument Load marks
type/Normal/Morphable Morph at retained commit, while InstrumentMrp marks only
the compatible Morph endpoints. Corrected the normal Load/Save exit release so
the existing trace and writer schedulers can run, added compact `I`/`J`/`N`
diagnostics, and verified generation-2/3 A/B records from copied hardware SD
fixtures. Session 049 continues only with Kit, Scene-without-Pattern, and
selective Bank Load marking. The blank InstrumentMrp `kit` row is documented
as a deferred Morph-only temporary-snapshot UI bug.
- **Find here**: [048_SESSION_HANDOFF_LOG.md](048_SESSION_HANDOFF_LOG.md),
  HCNAMES paired source grammar/ownership, source-free settings migration,
  immediate Instrument/InstrumentMrp dirty rules, direct-callback facade
  acknowledgement, queued normal Load/Save exit, trace evidence and ring-wrap
  interpretation, current SRAM/build figures, deferred UI bug, and Session
  049 fixture order

### 049 — Kit/Scene AutoSave Completion And Bank-Load Failure Evidence (2026-08-12)

Completed the normal Kit, KitMrp, root Scene-without-Pattern, and selective
Bank write-on-load boundaries. Hardware testing persisted two morph-kit changes
and two root Scene loads in valid generation-5 `.hcprms` data. A subsequent
Bank load updated `.hcnames` to `Full 005` but left the autosave payload and
restore slot unchanged: the final `asavetrc.bin` whole-instrument markers had
valid bases but tracking disabled and zero published bytes. `settings.cfg`
also remained `active_bank=12`, so Bank identity and both restore authorities
diverged. Bank-load repair and reboot verification are deferred to Session 050.

- **Find here**: [049_SESSION_HANDOFF_LOG.md](049_SESSION_HANDOFF_LOG.md),
  [AUTOSAVE_WRITE_LOAD_OPERATIONS_COMPLETE.md](../../AUTOSAVE_WRITE_LOAD_OPERATIONS_COMPLETE.md),
  Kit/Scene implementation boundaries, hardware payload comparisons, trace
  flag decoding, stale Bank restore-slot evidence, and the Session 050 repair
  target

### 050 — Scene-Load Trace And AutoSave Publication (2026-08-16)

Diagnosed the actual root Scene/Bank Load publication blocker: the direct
callback after its final read-only `.hcindex` reload observed `FS_STATUS_DONE`
but did not call `filesystem_ack()`. The facade therefore remained terminal,
so both idle-only autonomous publishers were permanently denied even though
payload, HCNAMES Scene-row, and the correct Scene dirty marker had already
completed. The minimal in-path fix snapshots the terminal result and
acknowledges it before Menu teardown. Hardware loading root Scene 024
`SeaWaked` into resident Scene 15 then exiting Load produced `R`, nested Kit
and Scene `L`, command/page witnesses `F/W`, and the complete `A/V/M/C/P/T`
transaction; `.hcprms2` advanced from generation 5 to 6. The temporary
2,048-record logging ring, R/W/F/G diagnostic stages, and 1,000-pass
non-quiet Scene-apply bound remain active. A Scene completion now accumulates
the HCNAMES Kit-family mask, but the existing Menu exit predicate does not
flush it for Scene/Bank sessions: the Scene row was `SeaWaked/024` while the
embedded Kit/Instrument rows remained old. Bank persistence/restore and that
one existing family-exit boundary are deferred separately.

- **Find here**: [050_SESSION_HANDOFF_LOG.md](050_SESSION_HANDOFF_LOG.md),
  `AUTOSAVE.md`, `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`,
  `DEV_MODES.md`, and `SRAM_MANIFEST.md` for the durable contracts, the exact
  card evidence, temporary diagnostic RAM/configuration, and next-session
  boundaries.

### 051 — Scene Follow-up: HCNAMES Exit And InstrumentMrp Kit Restore (2026-08-17)

Completed the two scoped Scene-follow-up items. Root Scene Load now
accumulates its committed destination mask in Menu, and the physical Load/Save
exit flushes the embedded Kit plus six Instrument HCNAMES rows through the
existing one-shot writer; a Scene-to-Kit-family type boundary flushes first so
a later Kit payload cannot overwrite the operation-scoped identity block.
InstrumentMrp now displays the selected slot's HCNAMES name beside `kit`,
writes a Morph-only `.hctmp` projection, and restores only the Morphable Morph
endpoint cells. A post-build hardware pass caught the initial restore copying
the staged normal image into the Morph endpoints; `presetManager.c` now
selects a Morph-to-Morph staged commit when the morph-temporary origin flag is
set. Hardware verified the Scene Load HCNAMES rows and AutoSave publication,
and the repaired Mrp `kit` restore. Bank Load persistence is deferred to
Session 052.

- **Find here**: [051_SESSION_HANDOFF_LOG.md](051_SESSION_HANDOFF_LOG.md),
  `AUTOSAVE.md`, `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, and
  `SRAM_MANIFEST.md`.

### 052 — Bank Load Persistence And Deferred Refactor Targets (2026-08-18)

Made Bank Load durable in two ways: `settings.cfg` re-serializes `active_bank`
from the committed Bank restore slot after a successful Bank Load/Save, and the
AutoSave Bank `scene_present_mask` now equals the effective selected-child
union. The zero-mask root cause was the change-aware BankData setter being a
no-op against the boot-time mask; `bank_setScenePresentMask()` now reports
whether it changed, and Bank Load explicitly re-marks the two present-mask bytes
on a no-op. Added the logging-only `B` trace witness (commit and drain sites),
its decoder in `decode_devlogs.py`, and the read-only
`tools/verify_bank_autosave.py` validator. A rebuilt-image hardware pass
verified `settings.cfg active_bank=8`, both `.hcprms` records
`scene_present_mask=0xffff`, `B` trace commit/drain `0xffff`, and a validator
PASS. A first-boot `KQ019KST` Kit-quarantine hang and two follow-up refactor
targets (Bank Save present-mask union, boot settings-mark redundancy) are
deferred in `SCOPING_TARGETS.md`.

- **Find here**: [052_SESSION_HANDOFF_LOG.md](052_SESSION_HANDOFF_LOG.md),
  `SESSION_052_POST_ANALYSIS.md`, `SESSION_052_PRE_PLAN.md`, `AUTOSAVE.md`,
`FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `DEV_MODES.md`,
`SRAM_MANIFEST.md`, and the `SCOPING_TARGETS.md` Session 052 section.

### 053 — Recursive Delete Reimplementation And Boot/Overwrite/AutoSave Diagnosis (2026-08-19)

Reimplemented the AsyncFATFS recursive delete and overwrite path per the pinned
duplicate-slot target. `afatfs_deleteTree()` now copies a complete
`afatfsObjectInfo_t` identity (all physical LFN/SFN pointers), validates the
VFAT run, frees each cluster chain before retiring its name run, handles FAT16
root, and is bounded by a structural budget with one structured result
callback. The object iterator gained cross-sector LFN pointer capture and
shape/ordinal/checksum validation; remove/rename use structured results.
`filesystem.c` gained a singular delete-slot resolver and direct Bank Save
delete/recreate; `tmp*`/`old*` promotion and funlink/move/copy/replace stubs
were removed. ARM build text 379,660, data 396, bss 94,612 (no net SRAM
increase).

A follow-up boot stall traced to the new LFN shape validator rejecting valid
host long names padded with `0xffff` (no `0x0000` terminator); relaxing the
validator restored boot fallback and HCNAMES creation. Hardware passes then
surfaced: boot Bank Load still times out (`B012S09I`) even at 20 s; the boot
AutoSave Bank section stays empty (tracking enabled only after the boot Bank
Load, deferred for the AutoSave reader milestone); HCNAMES source provenance is
not updated on Save (reports the loaded slot, not the saved); Scene overwrite
errors `ScnS05` though slot 019 was replaced; Kit Save did not materialize a
library Kit; Kit Save menu was empty; and two hangs (Bank Save entry, boot
drain truncating `.hcprms2` at 32 KiB). All deferred in `SCOPING_TARGETS.md`.

- **Find here**: [053_SESSION_HANDOFF_LOG.md](053_SESSION_HANDOFF_LOG.md),
  `RECURSIVE_TREE_DELETE_REIMPLEMENT.md`, `KIT_PARSE_BOOTLOCK_RESOLVE.md`,
  `LOAD_SAVE_AUTO_ELEMENT_TEST_REPORT.md`, `ASYNCFATFS_REFERENCE.md`,
  `FILESYSTEM_SPEC.md`, and the `SCOPING_TARGETS.md` Session 053 sections.

### 054 — Recursive-Delete Root-Cause Repair, HCNAMES Source-on-Save, Scene-Pattern Desync (2026-08-20/21)

Fixed the two bugs left open by Session 053 (a delete-resolver completion gate
that converted its own diagnostic-only stall latch into a hard failure by
itself; HCNAMES source never staged on any of the four Save paths, with root
Instrument Save found to never reach any HCNAMES publish path at all), then
used the new diagnostics those fixes required to iteratively hunt the actual
`ScnS05` defect through five successive bugs. The real cause (#3/#4/#5): the
native delete traversal's descend/ascend path depends on
`file->directoryEntryPos` always identifying the directory currently open,
and two well-intentioned earlier fixes (removing an invalid resume-target
reconstruction; removing a redundant parent re-scan) each broke one half of
that invariant while fixing their own narrower symptom. Fixed by snapshotting
the child's identity and directory-entry pointer at descent
(`descendTarget`/`parentEntry`) and restoring both on ascend. Also fixed,
found during retest: a Scene-Pattern playback/UI desync (Bank Load never
realigned `seq_activePattern`/`menu_shownPattern` to its committed active
Scene) via new `seq_alignActivePatternToScene()`; a self-introduced IWDG
boot-hang regression, fixed and shipped disabled by default; and six
structurally-damaged root Scene folders repaired on the test card. Extensive
new, permanent trace diagnostics were added (`'X'` `PHASE_STALL`, `'O'`
`SAVE_LIFECYCLE`, `'E'` `OPERATION_ERROR`, a shared stall-detector helper, a
17-value native failure-site classification).

- **Find here**: [054_SESSION_HANDOFF_LOG.md](054_SESSION_HANDOFF_LOG.md),
  `ASYNCFATFS_REFERENCE.md`, `FILESYSTEM_SPEC.md`, `AUTOSAVE.md`,
  `DEV_MODES.md`, and the `SCOPING_TARGETS.md` Session 053-055 sections.

### 055 — Recursive-Delete Hardware Confirmation, Load-Menu Freeze, Instrument `kit`-Row Restore, Stale Bank Name (2026-08-21)

Hardware-confirmed Session 054's recursive-delete/HCNAMES fixes via a full
Kit/Instrument/Scene/Bank load-modify-save round trip, then investigated a
Load-menu freeze that same testing round surfaced. A first diagnosis (an
AutoSave-vs-Menu retry livelock) was real but not the freeze — self-recovers
in under a second, later confirmed by re-reading the same trace capture — and
its fix was kept but is not the closing one. The actual cause:
`menu_showFilesystemErrorOverlay()`, the shared terminal path for nearly
every failed Menu filesystem operation, never called `filesystem_ack()`, so
one failed read permanently parked the facade at `FS_STATUS_ERROR` — silently
killing both the AutoSave writer and the trace flush from that moment on,
which is why both freeze captures ended cleanly with no evidence of the
freeze itself. Two request helpers that self-deadlocked their own retry path
on refusal were fixed alongside it. Confirmed closed by the user. Also fixed:
a permanent (not merely delayed) failure to restore the Load: Instrument
`kit` row when scrolling back to it while a previewed pool file's apply was
still draining (fixed by tracking restore-owed-ness as slot state rather than
a call outcome); and a stale Bank/Scene/Kit name briefly shown with the
correct slot number on fresh Load/Save entry (an unconditional repaint racing
an async `.hcindex` reload it had just posted).

- **Find here**: [055_SESSION_HANDOFF_LOG.md](055_SESSION_HANDOFF_LOG.md),
  `AUTOSAVE.md`, `DEV_MODES.md`, and the `SCOPING_TARGETS.md` Session
  054-055 sections.

### 056 — AsyncFATFS Duplicate Fix, Cluster-Boundary File-Size Fix, Page-Exit Expedite (2026-08-24)

Fixed two independent AsyncFATFS bugs and added an autosave writer
optimization. The LFN duplicate-creation bug in `afatfs_createFileContinue()`
exited the directory scan early when a viable free-run of deleted entries was
found, creating a second directory entry for an existing file; fixed by
latching the first viable position and continuing the scan to directory
exhaustion. The cluster-boundary file-size bug in `afatfs_fseekAtomic()` never
called `afatfs_fileUpdateFilesize()`, leaving `logicalSize` at 0 for new files
so only the cluster-rounded `physicalSize` persisted to the FAT directory —
explaining the earlier 32,768-byte `.hcprms` captures. Both fixes
hardware-verified across a two-boot test: no duplicate files, all four
`.hcprms` files correct 34,768 bytes, clean autosave lifecycles. A page-exit
expedite was added to `filesystem.c`: `fs_autosave_page_suppressed` resets the
writer deadline to 250 ms after leaving the Load/Save page, eliminating wasted
5-second debounce time. This does not reduce the inherent two-cycle recovery
cost (~12 s) but removes the variable gap between cycles.

- **Find here**: [056_SESSION_HANDOFF_LOG.md](056_SESSION_HANDOFF_LOG.md),
  `ASYNCFATFS_REFERENCE.md`, `AUTOSAVE.md`, and `FILESYSTEM_SPEC.md`.

### 057 — AutoSave Writer Wrap-Up, Boot Kit-Sanitizer Refactor, And Bank Save Stall Root-Cause Fix (2026-08-28)

Closed out the AutoSave writer punch list from `S057_AUTOSAVE_WRITER_WRAP.md`,
then chased a user-reported Bank Save screen freeze through three escalating
diagnostic rounds to its actual root cause. Fixed Bank Save's present-mask
overwrite (unions instead of replacing, matching Bank Load — P1) and accepted
the redundant per-boot settings write as harmless now that the write itself is
safe (P2). Confirmed the AutoSave writer's Bank-identity-mismatch path already
landed correctly in an earlier commit this session: a valid winner whose Bank
identity differs from the resident Bank now gets a transformed copy-forward
(marks the whole Bank payload dirty, phase 50) instead of full regeneration
(phase 30), which is reserved for genuinely invalid records. Added a
`settings.cfg` safe write — temp file (`settings.tmp`) + `afatfs_sync()` +
remove-old/rename-promote, with a boot-time recovery prelude and a
self-checking `lines=N` terminator — closing the same power-loss class of bug
AutoSave's `.hcprms1/2` already guard against; hardware-verified with a
deliberate mid-promotion power-cut simulation. Added an empty-Scene/Bank
overwrite guard (`bank_hasResidentBank()` + `bank_scenePresentMask()`/
`bank_scenePresent()`) so an unloaded Scene can never overwrite occupied
Library data, gated on the P1 fix landing first. Replaced the boot-time
blocking Kit-quarantine scan (308 blocking file operations sharing one
10-second deadline on the 44-Kit test card — a live false-boot-failure risk as
the library grows) with lazy quarantine-on-failed-load: a Kit/Scene folder is
renamed `err...` only when an actual Load attempt proves its content invalid,
with a Kit-failure-cascades-to-owning-Scene rule for root Scene Load and a
never-fails-the-whole-operation partial-failure contract for Bank Load (one
bad child is excluded from the present mask and shown via the existing error
overlay; the operation still completes `FS_STATUS_DONE`, since a Bank-wide
`FS_STATUS_ERROR` here would fail the whole boot). Testing that refactor
surfaced `ErrS05`: a quarantined Bank-local Kit folder's rewritten LFN entries
broke `afatfs_deleteTree()`'s directory scan on the next Bank Save, so Bank
Save's old total-tree-delete-then-recreate was replaced with per-Scene
delete-then-write — which also fixes an independent, previously-undocumented
bug: a partial `Save:[Bank]` (subset mask) no longer silently deletes every
non-selected resident child. That work then uncovered a genuine screen freeze
during Bank Save. Ten new per-state-machine stall detectors and a
`DEV_STALL_DETECTION` compile toggle were added first as general hardening;
the freeze's actual cause, found only after a wrong first hypothesis
(AsyncFATFS handle exhaustion — built out into a full diagnostic build with
the handle pool bumped 5→8, then disproven by that same build's own trace
evidence), was a leftover total-duration watchdog counting `filesystem_tick()`
foreground polls and treating the count as elapsed milliseconds: at the
measured ~7,600 polls/second, its 300,000-poll limit fired at a fixed ~39.5s
regardless of Bank size, aborting mid-write and leaving provisional/corrupt
files (a 32,768-byte all-`0xFF` instrument file; trace bytes misdirected into
an orphaned Bank instrument file by a still-live callback after the abort).
Fix: removed the watchdog outright (not replaced with a corrected one), made
the two stall observers whose abort could fire mid-callback during a Bank
operation (`BkSt`, `ScSv`) trace-only, and reverted the diagnostic handle-pool
bump. Hardware-accepted: a full 16-Scene Bank Save now completes in
~2.5 minutes (~137s trace-measured) with a byte-identical, uncorrupted output
tree; that latency is a known, separately-deferred Session 058 target. Six
other per-state-machine stall detectors added the same session (`KtSv`,
`KtLd`, `ScLd`, `BkLd`, `StWr`, `Flsh`) were **not** reverted and still call
`filesystem_finish(FS_STATUS_ERROR)` on a 20-30k-poll stall — confirmed by
reading the current source, not assumed from the closeout document, which
names only `BkSt`/`ScSv`. A handle-census hard-abort at Bank Save's per-child
entry (`BkHd`) also remains live and unmentioned in the closeout. The Session
056 page-exit expedite, first item on this session's own priority list, was
never re-verified on hardware in any of this session's records.

- **Find here**: `S057_AUTOSAVE_WRITER_WRAP.md`, `S057_SETTINGS_WRITE_SAFE.md`,
  `S057_SCENE_OVERWRITE_SAFE.md`, `S057_BOOT_KIT_SANITIZE_REFACTOR.md`,
  `S057_TESTING.md`, `S057_BANK_STALL.md`, `S057_BANK_STALL_FIX.md`,
  [057_SESSION_HANDOFF_LOG.md](057_SESSION_HANDOFF_LOG.md), `FILESYSTEM_SPEC.md`,
  `AUTOSAVE.md`, `DEV_MODES.md`, `ASYNCFATFS_REFERENCE.md`, and
  `SCOPING_TARGETS.md`.

### 058 — Bank Save/Load Speedup, Stopped-Playback Load/Save, And SD Timeout Fix (2026-08-29/30)

Implemented and kept the Bank speedup work from
`S058_BANK_LOAD_SPEEDUP_PROPOSAL.md`: Option 1 removed Bank Load's O(n²)
per-child directory rescan (one-pass child-name capture into a 144-byte
`op_bank_child_display` table, successful-child-only parent-CWD retention via
`afatfs_chdirParent()`, a dedicated 1,161-byte HCNAMES mirror with a tri-state
validity gate, and a buffered text reader over the existing 512-byte staging
buffer at the unchanged 16-char/tick budget). Option 2 added session-scoped,
card-verified clean-Scene skipping for Bank Save: four volatile BankData bytes
plus two filesystem candidate bytes, published only by a completed Bank
Load/Save on the current boot+mount and invalidated by every Scene/Kit/
Instrument/Pattern mutation funnel; `preset_saveBank()` gained a `force_save`
selector. Option 3 (in-place retained-cluster rewrite) was implemented then
reverted because hardware showed it ~15 s slower (the canonical-proof scan +
reopen overhead dominated the cluster saving), and Option 3B was rejected as
useless on the fresh-boot first save. The static Option 1 review's five
findings were addressed except two deliberate open items: Save-side
`afatfs_chdirParent()` FAILURE is still masked to a root-return fallback
(Finding 4), and the SRAM-manifest/interface closeout deferred to this logging
pass. In parallel, the stopped-playback Load/Save feature (`S058_LOAD_SAVE_NOPLAYBACK.md`)
added codec suspend + a four-pass `afatfs_poll()` fast drain for eligible
stopped top-level commands (`audioCodec_isSuspended()`, `fs_fast_drain_active`,
Menu predicate/lifecycle, renderer early return). Hardware then exposed that a
stopped Bank Save livelocked because the SD shim's read-token/write-busy
"timeouts" were raw `sdcard_poll()` call counts; the fix repurposed
`retry_count` into a TIM6 `wait_started_tick` and switched both waits to
elapsed-millisecond deadlines (1,000 ms token / 5,000 ms busy), bumping the
HCPRMS boot capsule to schema 2 (`retry_count` → `wait_ms`, dual-schema
decoders). A hardware-accepted full stopped Bank Save (~30 s, byte-identical
slot 046 tree) closed the livelock. A final `menu_refreshBankChildProgress()`
fix made the `00.`..`15.` child counter repaint as the asynchronous cursor
advances. Final build `text=382,700 data=404 bss=96,160`; AsyncFATFS
directory-create inefficiency deferred to `S059_ASYNCFATFS_SPEEDUP.md`.

- **Find here**: `S058_BANK_LOAD_SPEEDUP_PROPOSAL.md`,
  `S058_BANK_SPEEDUP_REVIEW.md`, `S058_LOAD_SAVE_NOPLAYBACK.md`,
  `S058_SPEEDUP_FINAL_CHECK.md`,
  [058_SESSION_HANDOFF_LOG.md](058_SESSION_HANDOFF_LOG.md),
  `FILESYSTEM_SPEC.md`, `ASYNCFATFS_REFERENCE.md`, `DEV_MODES.md`,
  `SRAM_MANIFEST.md`, `MODULE_INTERCHANGE_SPEC.md`, and
  `S059_ASYNCFATFS_SPEEDUP.md`.

### 059 — AsyncFATFS Directory Speedup And Instrument Index Repair (2026-08-30/31)

Implemented shared `0x00`/`0xE5` directory-run reservation for short create,
LFN create, and same-parent rename, including logical-sector rollover,
target-before-tail persistence, and legacy no-terminator handling. Then changed
directory-cluster extension from full-cluster zero-fill to first-sector-only
initialization; later sectors remain hidden behind `0x00` and are cleared by
the reservation path before exposure. A stopped-playback Bank Save was observed
at about 10 seconds after Gate A. Phase Two passed source review and clean ARM
builds; its hardware/media matrix was deliberately deferred, with no defect
expected from the reviewed implementation.

The same session repaired Instrument Load metadata: reserved `.hctmp.<ext>` and
blank stems cannot enter typed indexes; typed rows are validated as compact,
sorted, unique keys; missing, empty, or corrupt indexes rebuild only the
selected type through the existing scan/write/sync chain; genuine FAT/SD errors
remain errors; Menu acknowledges the terminal result before releasing its
owner. A follow-up removed the redundant physical directory prescan so a valid
`.hcindex` is opened directly. The supplied failing card capture remains the
four-defect validator fixture. No Session 059 change added retained SRAM.

- **Find here**: [059_SESSION_HANDOFF_LOG.md](059_SESSION_HANDOFF_LOG.md),
  `S059_ASYNCFATFS_SPEEDUP.md`, `S059_ASYNCFATFS_PHASE_ONE.md`,
  `S059_INST_LOAD_FIX.md`, `S059_ASYNCFATFS_PHASE_TWO.md`,
  `ASYNCFATFS_REFERENCE.md`, `FILESYSTEM_SPEC.md`,
  `MODULE_INTERCHANGE_SPEC.md`, and `SRAM_MANIFEST.md`.

### 060 — AutoSave Writer Speedup, HCNAMES Safe-Write/Refreshed Flag, Source Fields, And Boot Instrument `.hcindex` Fix (2026-09-01/04)

Five-phase session preparing AutoSave for a future boot reader, plus one
independent boot-defect investigation and fix. **Phase A** added a
four-static winner cache so continuation drain cycles (250 ms apart within
one Bank session) skip dual-record CRC validation and the on-card mask
re-read entirely, since the writer itself just committed the last target and
SD removal while powered is not a product contract; combined with merging
the CRC and commit-byte reopens into one open/close/sync cycle,
steady-state drain time dropped from about 3.1 s to about 2.2 s. A
follow-up boot failure (`.hcnames` written by prior firmware in a 4-column
format) was root-caused and fixed by isolating the source token at the
second tab instead of rejecting the row outright. **Phase B** converted all
five `.hcnames` write paths (boot full-write, runtime targeted update, Bank
Load, Bank Save, and the new AutoSave drain post-commit convergence) to the
same atomic temp-file (`.hcnamtmp`) safe-write pattern `settings.cfg` and
`.hcprms1/2` already use, with a boot recovery prelude that validates or
discards a leftover temp file before any `.hcnames` read. **Phase B2** added
a per-row "refreshed" witness (bit 13 of `fs_resident_source[]`, serialized
as an optional `\tR` third column) that load/save completions set and the
AutoSave drain clears only after that row's object is fully captured in the
canonical dirty mask, narrowing `FS_RESIDENT_SOURCE_VALUE_MASK` from
`0x7fff` to `0x1fff` to make room. A post-implementation hardware pass found
and fixed a stale-`op_close_status` bug that made Bank Load's HCNAMES
safe-write abort (cascading into `HNkL01`/`HNsL01` on subsequent Kit/Scene
operations) and a settings-writer/Load-Save-command race that produced a
spurious `FsErr` after Bank Load, fixed with the same
`menu_isLoadSaveCommandActive()` guard the trace-flush scheduler already
carried. Both fixes were hardware-confirmed clean across three full test
passes. **Phase C** absorbed a 2-byte HCNAMES source field into each Scene,
Kit, and Instrument autosave record header from existing reserved padding
with zero record/mask growth, verified on hardware against `.hcnames`
side-by-side. **Phase D**'s parent-plan requirements (deferred re-dirty
mask, load/save re-dirtying, refreshed-flag lifecycle) were audited against
the already-landed Phase B2/C code and found fully satisfied by the
existing immediate-marking design; no code change was needed, only four
hardware verification tests remain outstanding. Separately, a five-SD-card-capture
investigation found that only `Instrument/Drum/.hcindex` was ever generated
at boot — the other three typed indexes failed silently because macOS
AppleDouble (`._<name>.<ext>`) resource-fork files broke the boot repair
step's fallback canonical-name builder. Fixed at the lowest layer:
`afatfs_findNextObject()` now filters `._`-prefixed objects system-wide, so
every directory consumer (repair, scan, index, save, load) is affected
automatically, with a narrower repair-step guard retained as
defense-in-depth. Two independent hygiene items (case-sensitivity
normalization, boot-index return-value check) were identified but
deliberately left unapplied this session.

- **Find here**: [060_SESSION_HANDOFF_LOG.md](060_SESSION_HANDOFF_LOG.md),
  `S060_AUTOSAVE_UPDATE_READER_PREP.md`, `S060PHASE_A_WRITER_SPEEDUP.md`,
  `S060PHASE_A_POST_FIXES.md`, `S060PHASE_B_B2_HCNAMES.md`,
  `S060PHASE_B_POST_FIX.md`, `S060PHASE_C_AUTOSAVE_SOURCE.md`,
  `S060PHASE_D_RE_DIRTY.md`, `S060_HCINDEX_FIXUP.md`, `AUTOSAVE.md`,
  `FILESYSTEM_SPEC.md`, and `ASYNCFATFS_REFERENCE.md`.

### 061 — Typed HCNAMES And AutoSave Boot Restore (2026-09-05/08)

Completed the AutoSave boot reader and the HCNAMES schema it needs. HCNAMES
now has a mandatory `#types\tdrm\tsnr\tcym\that` header, 129 fixed data rows,
and a mandatory `drm|snr|cym|hat` field on Instrument rows 33..128; every
writer, temp-file recovery path, parser, and verifier uses that contract. A
separate `Err BKKit14` investigation proved the firmware was correctly
rejecting fixture kitsets whose `file=` stems exceeded the canonical
eight-character contract; the SD corpus was renamed consistently rather than
weakening the Bank parser.

Boot stage 10b now validates the HCPR A/B pair and stage 11 selects among
three restore paths: the matching-winner reader, a narrowly gated
HCNAMES-authoritative reader for an all-refreshed register matching
`settings.cfg`, or the existing canonical Bank/Scene/Kit ladder. Both readers
apply Bank/Scene/Kit/Instrument scalar payloads, resolve refreshed rows with
single-level non-cascading loads, empty an entire Scene when any child cannot
be resolved, replay deferred dirty marks after tracking becomes live, and
show non-blocking post-boot notices. Pattern data is not in HCPR, so each
accepted Scene gets a best-effort `pattern.pat` library load; Effects remain
unimplemented. `Q` trace records expose Case 1 source mismatches, Case 2
loads, Case 3 invalidations, and the two 16-bit Scene summaries.

Several defects found by power-cycle fixtures were fixed: boot restore now
loads Patterns; a direct numeric Instrument source is rejected only when the
Instrument row itself supplied it (numeric sources inherited from Bank/Scene/
Kit are valid); Scene and Bank Load/Save publication now stages the complete
committed child identity/source/refreshed hierarchy; root `chdir(NULL)` waits
until the reset root handle is actually idle; and all 96 parsed Instrument
types survive the full reader traversal by aliasing the existing 144-byte
Bank-child scratch instead of the destructive payload-stage union. The final
change added no BSS and reduced text by 40 bytes. `SD_CARD_READER_9`, booted
from the Bank-plus-four-`Rollin`-Scene fixture with image SHA-256
`5732e821d256f521e48814d2cf255c895b1fbb7fdfa9f006b43f5ae293fb8c62`,
hardware-accepted the HCNAMES-authoritative path: 128 Case-2 successes,
`case2=0xffff`, `case3=0`, no `E`/`X`, correct Bank and all 16 Scenes, valid
generation-9/10 HCPR records, and zero HCNAMES-R/object-mask disagreements.
One bounded follow-up remains: reboot Reader 9 to exercise its mixed
matching-winner Case-1/Case-2 state.

The later Load/Save refactor backlog was consolidated into
`AUTOSAVE_TEST_CASES_LOAD_SAVE_REVISIONS.md`: Kit/Instrument HCNAMES
checkpoint timing, visible menu-exit stalls, blank-vs-`Empty` readiness,
uniform latest-selection preview scheduling, and the explicit AutoSave /
HCNAMES / `settings.cfg` edge-case matrix. Pattern storage is the next feature;
the refactor is intentionally deferred unless a blocker appears.

- **Find here**: [061_SESSION_HANDOFF_LOG.md](061_SESSION_HANDOFF_LOG.md),
  `AUTOSAVE_TEST_CASES_LOAD_SAVE_REVISIONS.md`, `AUTOSAVE.md`,
  `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`, `SRAM_MANIFEST.md`,
  `DEV_MODES.md`, `ASYNCFATFS_REFERENCE.md`, and `SD_CARD_READER_9/`.

### 062 — Phase 4 Dynamic Pattern Storage (2026-09-09/10)

Replaced the bitmap-only Pattern representation with a three-part per-Scene
dynamic storage system: a 1,792-byte static address array (896 × uint16_t),
an 8,192-byte event pool (PAT_STACK_SIZE=256 × 32-byte chunks), and a
512-byte free-tracking bitmap. Each 16-bit address entry encodes trigger
(bit 15), has-specials (bit 14), and a 14-bit pool byte offset (sentinel
0x3FFF). Pool blocks carry a 2-byte header (10-bit step-ID, 6-bit reserved
automation count), a 1-byte special-flags byte (bit 0 = note, bit 1 =
velocity, bit 2 = probability), and value bytes in ascending bit order.
Chunk sizing: 1 special → 1 chunk (4 bytes), 2–3 specials → 2 chunks
(8 bytes). The first-fit linear allocator is menu-paced with no
defragmentation.

Session 062 Step A designed the memory budget and architecture. Step B/B½
implemented the address array and pool structures, removed `PatternSet` from
`scene_t` (reducing `scenes` from 20,992 to 19,200 bytes), added the
permanent `pat_regions` symbol at 167,936 bytes, and retained a 112-byte
`filesystem_pattern_discard` for the disconnected v3 bridge. Step C
implemented the bitmap allocator internals (`pat_bitmapGet/Set/Clear`,
`pat_poolAlloc`, `pat_poolFree`), block read/write (`pat_blockChunks`,
`pat_blockWrite`, `pat_blockRead`), the public `pat_readStepSpecials()` API,
pool offset validation (`pat_poolOffsetValid`), and wired the step-edit menu
bridge (`pat_applyStepToMenu` reads real pool data, `pat_setStepNote/Volume/
Probability` do read-modify-write via `pat_writeSpecials`). Step D integrated
Sequencer playback: `seq_advanceTrackStep` reads `pat_readStepSpecials()` for
each triggered step, applies probability gating with `GetRngValue()` hardware
RNG (`(rng & 0x7FFF) * 127 / 32767`, suppress if rnd >= probability), and
triggers with the step's stored velocity and note. Roll triggers remain
independent fixed-note events.

The step-edit menu fix from prior context (Step B½) had two iterations:
first `menu_showStepEditPage()` was created to set the subpage and apply step
data, then a missing `menu_repaintAll()` call was added. Both were confirmed
working on hardware at the start of this session.

Hardware testing confirmed: note override, velocity override, probability
gating, multi-scene independence, value persistence across scene switches,
step erase/clear freeing pool blocks, and pool reuse after free. Copy
operations (pat_copyTrack, pat_copyPattern, pat_copyBar) remain deliberate
no-ops deferred to Phase 4.5. The filesystem bridge returns 0 on boot read
and writes an empty discard PatternSet on save; fan-out is disconnected.

Final link: text=408,220, data=404, bss=262,468. Image 408,640 bytes,
SHA-256 `412ca5b21509e1e2a787d7f82f15a4946f0c92489eb3ed0f422056c87f58eee9`.

- **Find here**: [062_SESSION_HANDOFF_LOG.md](062_SESSION_HANDOFF_LOG.md),
  `PATTERN_DYNAMIC_STACK.md`, `SRAM_MANIFEST.md`,
  `MODULE_INTERCHANGE_SPEC.md`.

### 063 — v4 Binary Pattern File Format And Pattern Load/Save Fixes (2026-09-12)

Implemented the v4 binary PAT4 Pattern file format (10,656 bytes: 160B header
+ 1,792B address array + 512B bitmap + 8,192B pool) with CRC32C integrity and
a generation counter. Introduced `pat_scene_region_t` as the packed per-Scene
SRAM struct (10,519 B × 16 = 168,304 B) combining address array, pool,
bitmap, and per-track params (track_length, track_scale, track_shuffle,
pattern_change_bar, pattern_next). Exposed these via Option B accessors
`pat_sceneRegion()` / `pat_sceneRegionMut()`. Fixed two Pattern Save/Load
defects: Pattern Save's HCNAMES update double-triggered the library index
rebuild chain by replacing the completion callback (removed the three
callback-replacement lines and the dead
`filesystem_patternHcnamesUpdateComplete()` function, matching Scene/Kit
Save's pending-flag-only approach); Pattern Load had two independent bugs —
the `PRESET_OP_PATTERN_LOAD` branch in `menu.c` never called
`menu_finishLoadSaveCommand()` (leaving `menu_loadSaveCommandActive = 1`
permanently, so every subsequent Load/Save repaint showed `...`) and
`preset_loadPattern()` lacked a scene-mask destination argument, always
targeting `scene_getActiveIndex()` regardless of the user's SEQ-button
selection. Added `filesystem_requestLoadPatternForScenes(slot, scene_mask,
cb)` with mask validation, first-set-bit stream target, and CRC-validated
fan-out `memcpy` of `pat_scene_region_t` to every other selected Scene.
Added `preset_loadPatternForScenes()` and menu-to-filesystem scene-mask
plumbing through `menu_kitLoadSceneMask`. HCNAMES expanded from 129 to 145
rows (Pattern rows 129-144, one per resident Scene, no type field, format
`name<TAB>source[<TAB>R]`). `filesystem_cacheCurrentResidentPatternName()`
now iterates `op_scene_load_scene_mask` for multi-row publication. Pattern
Save sets `op_scene_load_scene_mask` to its single `op_pattern_scene` bit
for compatibility. `AUTOSAVE_HCNAMES_ROW_COUNT` stays at 129 for S063;
expansion to 145 is an S064 breaking change. Created the S064 Pattern
AutoSave planning document: separate per-Scene A/B pair files
(`.pat00a`/`.pat00b` through `.pat15b`), 17th Scene snapshot region
(10,519 B) with TIM3-masked `memcpy` (~50 µs), whole-file drain with 16-bit
dirty mask. Build: `text=423996, data=416, bss=279372`.

- **Find here**: v4 PAT4 binary format spec, `pat_scene_region_t` struct,
  Pattern Save callback chain fix, Pattern Load dual-defect root cause (menu
  command lifecycle + scene mask), `filesystem_requestLoadPatternForScenes()`
  API, HCNAMES 145-row expansion, Pattern Load fan-out copy, S064 AutoSave
  plan, and [063_SESSION_HANDOFF_LOG.md](063_SESSION_HANDOFF_LOG.md)

### 064 — Dynamic Pattern AutoSave And Functional Closeout (2026-09-12/14)

Implemented separate per-Scene hidden PAT4 ping-pong files (`/.pat00a/b`
through `/.pat15a/b`) with generation/parity selection, exact-size and CRC32C
validation, a 16-bit Pattern dirty mask, one 10,519-byte snapshot, whole-file
background streaming, retry-on-error, and boot restore. Pattern identity now
uses HCNAMES rows 129..144 with the Pattern-only `@` source token; HCPR moved
to format v2 for the Pattern-aware 145-row HCNAMES contract without changing
its 34,768-byte scalar geometry; Pattern identity/payload remain outside HCPR.
Snapshot admission is deferred while sequencer
record or erase is active, and Pattern remains the lowest-priority background
claimant after settings, trace, and scalar AutoSave work.

Hardware testing closed the functional Pattern AutoSave feature PASS. The
full 16-Scene Card B capture contained 19 valid PAT4 candidates; every Scene's
winning Pattern differed from its seed, all Pattern HCNAMES rows were `@|R`,
both HCPR v2 records were valid, and all Scenes had scalar mutations. A Bank
Load identity-publication defect found during testing was fixed by caching the
Pattern row with the other Scene children. Deterministic mid-write power-loss
and record/erase admission tests remain deferred pending instrumentation/live
record readiness; they are not defects or prerequisites for this functional
closeout. Card A stopped because its generated fixture/instructions were
invalid, not because of a firmware `BKKit14` defect.

- **Find here**: [064_SESSION_HANDOFF_LOG.md](064_SESSION_HANDOFF_LOG.md),
  `AUTOSAVE.md`, `PATTERN_DYNAMIC_STACK.md`, `FILESYSTEM_SPEC.md`, and
  `SRAM_MANIFEST.md`.

### 066 — VOICE-Page Held-Step Automation Overlay (Method 2) (2026-09-15/16)

Implemented the complete VOICE-page held-step automation overlay system from
`S065_DYN_PAT_VOICE_PARAM_UX.md` (written as part of S065, implemented as
S066). This is Method 2 of the step automation editing workflow: while viewing
a VOICE parameter page, holding one or more SEQ step buttons and turning a pot
or encoder overlays the held steps' automation values onto the normal VOICE
display, with CGRAM-underlined characters indicating which parameters have
stored automation. The full implementation schedule is
`S066_IMPLEMENTATION_SCHEDULE.md` (12 steps, ~1720 lines of line-by-line
implementation detail).

**Overlay activation** (§1): configurable short long-press
(`BUTTON_HOLD_DELAY_MS = 100u` in `config.h`). `buttonHandler.c` arms a timer
on SEQ press during VOICE mode; if still held after 100ms and at least one step
is active, the overlay enters. `seqHeldMask()` (new export) returns the current
held-step bitmask. `visibleStep()` promoted to extern for inter-module use.
Wrap-safe 16-bit millisecond timing against `time_sysTick`.

**Four-slot bounded CGRAM underline cache** (§2): CGRAM slots 2..5 assigned to
the four visible VOICE-page parameters. Two marker tiers: **value bar** (5-pixel
bottom row, shows a step has automation for this exact parameter) and **assigned
dot** (center pixel, shows automation exists for this parameter on at least one
step in the track). Cache tracks which glyphs are loaded via `va_cgramValid`
bitmask. `lcd_fontIndex()` maps ASCII 0x20..0x7E to a 62-entry flash font table
(496 bytes); `lcd_underlineGlyph()` composites the ROM glyph with the marker
tier into a CGRAM-ready 8-byte pattern.

**Async track-wide automation search** (§5): polled state machine scanning all
128 steps of the current track, 4 steps per pass
(`VOICE_AUTOMATION_SCAN_STEPS_PER_PASS = 4u`), checking each step's pool block
for entries matching the four visible parameter targets. Populates the
"assigned" tier underlines. Self-invalidates on track change, page change, or
any automation write.

**Value display and resolution** (§3): per-parameter value-source resolution
walks the held mask newest-to-oldest, returns the first held step with an exact
target match. Display shows the resolved 8-bit value using dtype-aware
formatting (`va_formatValue3()`). When no held step has automation for a
parameter, the Scene image endpoint value is displayed instead.

**Step illumination** (§4): `led_updateAutomationStepView()` lights SEQ LEDs
for every step that has automation matching the focused parameter.

**Automation write** (§6): pot delta and encoder delta enter through
`va_writeAutomationFromKnob()`. Working-value cache (`va_workingValue[4]`)
breaks the lossy 8→7→8 round-trip by caching the clamped 8-bit result between
consecutive edits. Converts to 7-bit only at the `pat_writeStepAutomation()`
call. Nibble-split suppression byte: lower nibble = underline suppression
(clears on debounce), upper nibble = working value validity (persists until
held mask change or overlay exit).

**Debounced value-underline reapplication** (§7):
`VOICE_AUTOMATION_UNDERLINE_QUIET_MS = 100u`. After pot/encoder edits stop
for 100ms, the value-bar underline reappears. The underline is suppressed
during rapid edits to avoid CGRAM queue thrashing.

**Morph integration** (§8): held-step edits never mutate normal or Morph
endpoint values. The overlay reads/writes only automation storage. Endpoint
display values come from `morph_interpolation[]` (the runtime-interpolated
value accounting for current Morph position).

**State block**: 44 bytes total static SRAM (40 approved S066 + 4 approved
extension for working values), verified by `_Static_assert`. Includes
overlay-active flag, active-parameter index, async search state, CGRAM valid
mask, underline suppression/validity byte, working value cache, debounce
timestamp, and all associated tracking.

**LCD async queue preflight**: CGRAM/DDRAM transactions are preflight-checked
against the 128-entry SPSC ring's available capacity before committing.
Transaction cost formula: `stale * 2 + changed * 10 + diff * 2 + cursor`.
Fallback on insufficient space sets the retry bit and defers.

**Diff-based CGRAM transaction** (Fix 6): replaced the fixed 32-char full-frame
write with a diff against `currentDisplayBuffer`. Stale DDRAM references
(positions still showing old CGRAM slot codes) are restored to their ROM
characters and `currentDisplayBuffer` is synced before CGRAM redefinition and
the diff-write. Typical cost during scrolling: ~16-24 ops instead of ~112.

**Retry bit** (Fix 6): `VA_MARKER_RETRY_BIT` (bit 4 of `va_cgramValid`)
survives `sendDisplayBuffer()` clearing `menu_lcdRefreshPending`. When set,
`menu_serviceRuntimeWidgets()` checks for sufficient queue space (≥72 free) and
triggers a repaint to recover underlines after a queue-full burst.

**Six post-hardware-test fixes** (documented in `S066_DYN_P-LOCK_FOLLOW-UP.md`):

- **Fix 1 — Delta handling (Critical)**: CW pot rotation produced no visible
  change; CCW decremented by 2. Root cause: lossy 8→7→8 round-trip in
  `va_writeAutomationFromKnob()`. Fixed with `va_workingValue[4]` cache that
  breaks the feedback loop (+4 B SRAM, 40→44 total).
- **Fix 1b — editMode bit index (Minor)**: `va_applyVoiceMarkers()` editMode
  branch checked `va_underlineSuppressed & 0x01u` (always bit 0) instead of
  the bit for the actual `activeParameter`. Fixed to use
  `(1u << (activeParameter & 3u))`.
- **Fix 2 — Non-numeric parameter display (Important)**: parameters with
  non-numeric display types (waveform, filter type, on/off, ±63, note names)
  showed raw numbers. Added `va_formatValue3()` — dtype-aware formatter matching
  `menu_formatCellValue3()` but accepting an explicit value.
- **Fix 3 — Capital 'S' font glyph (Minor)**: underlined 'S' had hooked end
  pixels (serifs) that the WS0010 CGROM 'S' does not show. Fixed rows 1 and 5
  of `lcd_font_alpha_numeric[28]`.
- **Fix 4 — PM63 ±64 snap after debounce (Important)**: Fine tune and pan
  reached +64 (8-bit 127) during editing but snapped to +63 after the 100ms
  debounce quiet period. Root cause: working-value cache invalidated when
  underline suppression cleared. Fixed by splitting `va_underlineSuppressed`
  into two nibbles: lower = underline suppression (clears on debounce), upper =
  working-value validity (persists until held mask change or overlay exit).
- **Fix 5 — Overlay exit CGRAM ordering glitch (Important)**: releasing all held
  step buttons caused a one-frame CGRAM glitch (value-row underlined character
  appearing at the name-row position). Root cause: `menu_repaintAll()` filled
  `currentDisplayBuffer` with 0x7F, defeating stale-ref detection. Fixed by
  using `menu_repaint()` instead (preserves real LCD state).
- **Fix 6 — Fast encoder scroll underline disappearance (Important)**: rapidly
  scrolling the encoder caused all automation underlines to disappear and not
  recover. Two sub-issues: (A) excessive queue cost from full 32-char frame
  writes (~112 ops) vs 128-entry queue capacity, and (B) lost retry signal
  (`sendDisplayBuffer()` cleared `menu_lcdRefreshPending` after a fallback).
  Fixed with diff-based frame write (~16-24 ops typical) and a separate retry
  bit in `va_cgramValid`.

**Files changed:**

| File | Changes |
|------|---------|
| `config.h` | +3 constants: `BUTTON_HOLD_DELAY_MS`, `VOICE_AUTOMATION_UNDERLINE_QUIET_MS`, `VOICE_AUTOMATION_SCAN_STEPS_PER_PASS` |
| `lcd.c` | +496 B flash font table (62 glyphs), `lcd_fontIndex()`, `lcd_underlineGlyph()`, 'S' glyph fix |
| `lcd.h` | `lcd_underlineGlyph()` declaration |
| `menu.c` | ~660+ lines: 44-byte state block with `_Static_assert`, CGRAM cache helpers, async search agent, held-value resolution, overlay lifecycle, write intercepts, debounce service, context invalidation hooks, `va_formatValue3()`, all 6 fixes |
| `menu.h` | Four overlay bridge function declarations |
| `buttonHandler.c` | `BUTTON_TIMEOUT` alias, `seqHeldMask()` export, `visibleStep()` promoted to extern, wrap-safe tick comparison, VOICE branch in `armTimerActionStep`, overlay routing in SEQ press/release |
| `buttonHandler.h` | `seqHeldMask()` and `visibleStep()` declarations |
| `ledHandler.c` | `led_updateAutomationStepView()` implementation |
| `ledHandler.h` | `led_updateAutomationStepView()` declaration |
| `copyClearTools.c` | Two `menu_voiceAutoOverlayPatternDeleted()` calls |

**Build (after all 6 fixes):** `text=439,396`, `data=412`, `bss=290,852`,
`image=439,808`. Net text delta from S065: +5,360 (overlay + font table +
helpers). Net bss delta: +64 (44 B overlay state + 20 B buttonHandler state).

- **Find here**: [066_SESSION_HANDOFF_LOG.md](066_SESSION_HANDOFF_LOG.md),
  `S066_DYN_PAT_VOICE_PARAM_UX.md` (design spec, 803 lines),
  `S066_IMPLEMENTATION_SCHEDULE.md` (12-step implementation, 1720 lines),
  `S066_DYN_P-LOCK_FOLLOW-UP.md` (6 hardware-test fixes),
  `PATTERN_DYNAMIC_STACK.md`, `MODULE_INTERCHANGE_SPEC.md`.

### 067 — Pattern Stack Service + Dtype Offset Bug Fix (2026-09-18)
Session 067 delivered the Pattern Stack Service (the unified pool mutation dispatcher and defragmentation infrastructure) and fixed the dtype automation value offset bug. Two main parts plus a follow-up bug fix:

**Part B — Pool Usage Monitor.** `pat_poolUsagePercent()` in PatternData.c uses `memcpy`+`popcount` for packed-bitmap-safe access, returning a 0..99 occupancy percentage. A Settings-menu widget shows `pts:NN` format with compute-on-entry (retained static byte), visibility predicate gating it to the Global subpage, `MenuText.h` short/long names, `menuPages.h` Global subpage 2 position 7, and forward declarations. 0 lines of new RAM (retained byte is in `.bss`, counted in the existing menu state).

**Part A — Pattern Stack Service.** New `Core/Bank/Scene/Pattern/PatternStackService.c/h` (1225+106 lines, 2 new files). Unified dispatcher that serializes all pool-mutating operations through a single service tick, guaranteeing one mutation target at a time with instant playback switching. Architecture:

- **64-entry volatile `uint32_t` SPSC ring** (256 B) with PRIMASK-protected enqueue. Each entry packs operation code (3 bits), scene (4 bits), track (3 bits), step (7 bits), target (9 bits), value (7 bits) into 32 bits. Direct-when-idle admission with queued-when-busy fallback.
- **Service tick priority**: handover → queue drain → bulk barrier → Tier 1 gap → Tier 2 compaction.
- **Bounded bulk barriers** for track clear (128-step sweep) and pattern clear (7-track × 128-step sweep) with per-tick budgets of 16 steps.
- **Mutation-target handover state machine**: when filesystem replacement completes (e.g. Scene Load), the service switches its internal scene pointer to the newly loaded scene atomically.
- **Tier 1 trailing-gap maintenance**: linear scan after each freed block, merging adjacent free chunks up to 16 per tick.
- **Tier 2 paced compaction**: `PAT_COMPACT_INTERVAL_MS` (100 ms) throttled, `PAT_COMPACT_SCAN_PER_TICK` (16 chunks) budget, reactive compaction when head allocation fails. Relocates live blocks toward pool start, updating address entries under PRIMASK protection.
- **Elastic gap policy**: `PAT_GAP_REDUCE_THRESHOLD` (60%) triggers gap reduction to maintain contiguous free space at pool tail.
- **7 new PatternTrace stage codes**: `Q` (queue event), `C` (compaction), `F` (free/gap), `R` (relocation), `M` (mutation), `G` (gap scan), `X` (service state change).
- **15+ call sites migrated** from `pat_*` to `patSvc_*` across `menu.c`, `copyClearTools.c`, `EuklidGenerator.c`, `sequencer.c`.
- **Filesystem integration**: `patSvc_idle()` autosave guard in filesystem.c (5 filesystem replacement boundary points), `patSvc_tick()` after `endlessPots_tick()` in timebase.c, `patSvc_init()` in main.c after boot filesystem ladder.

**Gate 1 — Publication Ordering Fix.** Three paths in PatternData.c fixed:
- `pat_writeDynamic()`: write-new/PRIMASK-swap/free-old pattern with trigger-bit re-read; removed same-size in-place rewrite entirely (unsafe because even removal can compact automation bytes).
- `pat_eraseStep()`: detach-address-first before freeing pool block.
- `pat_releaseStepDynamic()` added for trigger-preserving detach+free.
- `pat_markPoolMutationDirty()` added for narrow dirty-marking boundary.
- `pat_tryAppendAutomation()` added for Gate 6 in-place growth.
- `pat_writeSpecials()` and raw setters changed from `void` to `uint8_t` return.

**Dtype Offset Bug Fix.** The MIDI CC-style `/2` (encode) and `*2` (decode) conversions applied to automation values were incorrect: automation targets are instrument descriptor parameters (range ≤127), not `parameter_values[]` entries (0..255). No `DTYPE_0B255` parameter is automatable. Fix: identity mapping (stored 7-bit value = parameter value directly) at four code sites:
- `va_expand7to8()` renamed to `va_storedToParam()` — identity function (3 call sites in menu.c).
- `va_writeAutomationFromKnob()` — removed halving, added defensive 127 saturation.
- `seq_drainPendingAutomation()` — removed doubling, simplified to single variable.
- `menu_stepAutomationAddDefault()` — removed halving on creation.
- Five comments updated removing "lossy 8→7→8" language; `va_formatValue3()` comment updated.

**Deviations from schedule** (all improvements): (1) shrink-in-place path removed entirely instead of PRIMASK-fixed; (2) inverted queued clear ordering (enqueue barrier first, then clear triggers) prevents orphaned dynamic blocks on full FIFO; (3) `pat_writeSpecials`/raw setters return success/failure; (4) `pat_releaseStepDynamic` added as a separate trigger-preserving detach; (5) `pat_markPoolMutationDirty` provides a narrow dirty-marking boundary; (6) `pat_tryAppendAutomation` supports Gate 6 in-place growth; (7) `osc2_mod_type=51` anomaly in T1S11 identified as pre-fix artifact.

**Build metrics post-service:** `text=447,644`, `data=412`, `bss=291,140`. Deltas from S066 baseline: +8,248 text, +288 bss. RAM budget: 289 actual vs 282 scheduled, within +300 approved ceiling. **Post-dtype-fix:** `text=447,580`, `data=412`, `bss=291,140` (dtype fix removed code, no RAM change).

**Hardware validation** (both parts):
- Post-service: 1,539 PatternTrace records (1,283 TIER1_GAP + 256 TIER2_RELOC, zero errors); 78,592 AutoSaveTrace records (zero errors); 3 PAT4 files structural integrity confirmed; relocation chains verified; 2 user-write blocks explained.
- Post-dtype-fix: 4,633 PatternTrace records (3,902 TIER1_GAP + 731 TIER2_RELOC, zero errors); 78,615 AutoSaveTrace records (zero errors); PAT4 integrity confirmed; automation values confirmed in identity domain.

**Files changed (20 files, ~2,113 insertions):**

| File | Changes |
|------|---------|
| `PatternStackService.c` | New: 1,225 lines — complete service dispatcher, queue, bulk barriers, handover, gap maintenance, compaction |
| `PatternStackService.h` | New: 106 lines — public API declarations |
| `PatternData.c` | `pat_poolUsagePercent()`, publication ordering fix, `pat_releaseStepDynamic()`, `pat_markPoolMutationDirty()`, `pat_tryAppendAutomation()`, `pat_writeSpecials` return type |
| `PatternData.h` | `pat_poolUsagePercent()` declaration |
| `PatternTrace.h` | 7 new trace stage codes (Q/C/F/R/M/G/X) |
| `menu.c` | Part B widget, dtype fix (va_storedToParam, halving removed, comment updates), 15+ caller migration to patSvc_* |
| `menu.h` | `TEXT_PAT_STORE_USE`, SHORT/LONG enum entries, `PAR_PAT_STORE_USE` sentinel (0xFFFD) |
| `MenuText.h` | "pts" short name, "PtrnStoreUse" long name |
| `menuPages.h` | Global subpage 2 position 7 |
| `sequencer.c` | Dtype fix, TIM3 live erase → queue event, per-track pattern array definition+init |
| `sequencer.h` | `extern seq_perTrackPattern[7]` |
| `copyClearTools.c` | 2 call sites migrated to patSvc_* |
| `EuklidGenerator.c` | 1 call site migrated to patSvc_* |
| `timebase.c` | `patSvc_tick()` call after `endlessPots_tick()` |
| `filesystem.c` | `patSvc_idle()` autosave guard, filesystem replacement boundary (5 points) |
| `main.c` | `patSvc_init()` after boot filesystem ladder |
| `Makefile` | Added PatternStackService.c |
| `config.h` | `PAT_GAP_REDUCE_THRESHOLD` (60u), `PAT_COMPACT_INTERVAL_MS` (100u), `PAT_COMPACT_SCAN_PER_TICK` (16u) |

- **Find here**: [067_SESSION_HANDOFF_LOG.md](067_SESSION_HANDOFF_LOG.md),
  `S067_STACK_SERVICE_DETAIL_PLAN.md` (962 lines, authoritative design plan),
  `S067_STACK_SERVICE_IMPLEMENTATION.md` (1826 lines, line-by-line code schedule and post-implementation assessment),
  `S067_DTYPE_OFFSET_BUG.md` (root cause analysis),
  `S067_DTYPE_BUG_IMPLEMENTATION.md` (588 lines, implementation schedule and hardware validation),
  `PATTERN_DYNAMIC_STACK.md`, `MODULE_INTERCHANGE_SPEC.md`, `SRAM_MANIFEST.md`.

---

### 068 — Front-Panel Event Ring, Chase-Light Mirror, and Track-Length Fixes (2026-09-19)
Session 068 closed three independent bugs, all hardware-accepted, and produced (but did not implement) a fourth planning document carried to Session 069.

**Pattern trigger assignment failure (VOICE-mode step taps silently not toggling).** Root-caused to the front-panel event delivery layer, not the Pattern storage/service system — an ordinary trigger toggle is a direct `pat_toggleStep()` XOR with no allocation or service admission path, and the supplied `pattrace.bin` (5,545 records, zero error stages) proved the Pattern Stack Service was healthy throughout. Three interacting defects in `buttonHandler.c`: (1) the 16-entry event ring's masked head/tail scheme left only 15 usable slots and `evt_push()` silently dropped an edge when full, with no counter/trace/recovery — a held 16-step release gesture can emit 16+ edges in one 500 Hz DIN scan, exceeding capacity; (2) two press/release pairing masks (`voiceSceneSeqPressedMask`, `loadSceneSeqPressedMask`) left a stale bit when a release was dropped, silently swallowing the *next* ordinary release for that button; (3) the single global hold timer (`buttonHandler_buttonTimerStepNr`) promoted to a completed hold gesture purely by deadline, without checking whether the initiating button was still physically held, so a delayed release could be misconsumed as a hold-gesture release. VOICE mode toggles on release (vulnerable); STEP+SHIFT toggles on press (not vulnerable to this exact path). Scan order (SEQ13-16, SEQ9-12, SEQ5-8, SEQ1-4) explains the reported "SEQ6-16 work, lower range doesn't" signature as a ring-overflow discard order, not a Pattern capacity boundary.

Fix (5 patches, `Core/Hardware/frontPanel/buttonHandler.c`, `Core/Bank/Scene/AutosaveTrace.h`, `config.h`, `main.c`): ring rebuilt to 64 entries with monotonic `evt_producer`/`evt_consumer` counters (all 64 usable, `(uint8_t)(producer-consumer) >= 64` full test, immune to overflow under the 41-button hardware maximum); an unconditional `evt_overflow_flag` plus `DEV_MODE_LOGGING`-only `evt_drop_count`, reconciled on the next `buttonHandler_processEvents()` call by clearing both pairing masks and resetting the hold timer to `NO_STEP_SELECTED` (accepted as a diagnostic signal, not hidden — may cause a visible unintended toggle, by design); `buttonHandler_tick()` now reverse-maps the timer's absolute step back to a physical `BUT_SEQ*` button via a file-scoped `seq_buttons[16]` table and checks `btn_held[]` before promoting, cancelling the timer (no `TIMER_ACTION_OCCURED`) if the button already released; a second `buttonHandler_processEvents()` call added in `main.c` after `buttonHandler_tick()` (separated by `audio_check_and_render()`), giving ~30 events drained per scan interval; a `DEV_MODE_LOGGING`-gated `K` trace record immediately before `pat_toggleStep()` in `buttonHandler_setRemoveStep()`, packing track/step/pattern/pre-toggle-trigger, to distinguish input-delivery failure from Pattern-mutation failure in future reports; `BUTTON_HOLD_DELAY_MS` 100→200ms; stale "TIM6 ISR" comments corrected to "foreground scan via `timebase_serviceFrontPanel`" throughout. RAM: +56 bytes SRAM1 `.bss` (measured; ~50 scheduled). Hardware acceptance (`SD_CARD_PAT_ASSIGN_BUG_OUTPUT`): zero `U` (overflow) records across the test session, 42 `K` witness records including every SEQ1-5 tap (the previously-dropped-first range), zero Pattern-service error records, all AutoSave lifecycle records completed clean.

**Missing chase-light after boot.** Boot Scene restore updates `scene_active_index`, `seq_activePattern`, and `menu_shownPattern` to the restored active Scene N, but never touches `menu_playedPattern` (BSS-zeroed), because the boot-safe `seq_alignActivePatternToScene()` deliberately omits `led_notifyPatternChanged()` (which also does follow-mode/PERF-repaint/MIDI side effects inappropriate pre-audio). The chase renderer only shows the chase LED when `menu_getViewedPattern() == menu_playedPattern`; with `menu_playedPattern` stuck at 0, any Bank booting into an active Scene != 0 has every chase update suppressed — until a PERF Scene switch calls the full `led_notifyPatternChanged()` and self-repairs, matching the reported intermittent/self-fixing symptom. Fix: new side-effect-free `menu_setPlayedPattern()` (`Core/Menu/menu.c`/`.h`), called immediately after `menu_setShownPattern()` at all three `filesystem.c` Scene/Bank realignment commit sites (Bank Load phase-20, HCPR matching-winner reader, HCPR all-refreshed reader). Zero RAM, zero side effects, no-op when Scene 0 (confirming it cannot regress the previously-working case). Hardware-accepted: chase-light appears immediately on boot across non-zero active Scenes on VOICE/STEP/EUKLID, follow OFF and ON; PERF still suppresses chase; no boot MIDI program change or all-notes-off.

**Track length ignored by playback.** `track_length`/`track_scale`/`track_shuffle` are stored per-track in `pat_scene_region_t`, fully editable through Menu and persisted through PAT4, but the sequencer never read any of the three — `seq_advanceTrackStep()` and `seq_realignActivePatternToMasterClock()` (`Core/Sequencer/sequencer.c`) both hardcoded the compile-time `NUM_STEPS_PER_BAR` (16) as every track's wrap boundary, so all tracks always played 16 steps regardless of the stored length. Fixed this session for **length only**: both functions now read `region->track_length[track]` (falling back to 16 for a zero/corrupt value), and the PatternData init default changed from `NUM_STEPS` (128) to 16 to match historic playback behavior; 35 PAT4 files on the test card were patched to `track_length=16` (297 legacy v1-v3 text files have no stored field and are unaffected). `seq_handleMasterBoundary()` intentionally stays fixed at `NUM_STEPS_PER_BAR` — it drives the master bar grid (pattern-change commit, beat LED, clock out), a separate bar-level concept from per-track loop length. Hardware-accepted: independent per-track lengths wrap correctly, shorter tracks loop independently, realignment after Scene/Bank switch places each track's cursor correctly via `seq_masterStepClock % len`, chase LED follows the active voice's own length. **Scale and shuffle remain deferred** — both are still stored/edited/persisted but have no playback effect (scale: all tracks share one global 24-PPQ-tick divisor with no per-track accumulator; shuffle: every step fires at a uniform tick boundary with no offset calculation); both need new ISR-static state and are tracked in `SCOPING_TARGETS.md`.

**Not implemented this session — carried to Session 069.** `S069_ATS_PAT_BOUNDED_CPU.md` is a completed *planning* document (explicitly "No Core/ product code is changed by this planning revision") diagnosing why Pattern Stack Service maintenance and two AutoSave clean-state full-bitmap scans manufacture continuous CPU work and Pattern AutoSave churn even at idle: Tier 2 proactive compaction removes the very trailing gap Tier 1 just created, and every successful relocation (physically identical bytes, new pool offset) currently calls `pat_markPoolMutationDirty()`, turning a layout optimization into a spurious Pattern-AutoSave-triggering semantic edit. The plan's implementation order (separate physical relocation from semantic dirtiness; replace the Tier1/Tier2 loop with owned-slack repair plus reactive-only compaction; remove the two O(n) clean-state recounts with incremental counters; add one elapsed-time CPU budget; add Pattern AutoSave quiet-window/max-latency scheduling; only then retest AutoSave OFF-to-ON convergence) is unimplemented. `S068_AUTOSAVE_REENABLE.md` (assessment only, no fix needed — the suspected "OFF-to-ON never rearms" defect was not found in current source; the apparent non-convergence is explained by the same Pattern-maintenance churn) and `S069_GENERAL_FITNESS_AGENDA.md` (Gate 0-2 backlog ordering: this session closed Gate 0 items 1-2 of 4) remain open reference documents, not part of this closeout.

- **Find here**: [068_SESSION_HANDOFF_LOG.md](068_SESSION_HANDOFF_LOG.md), `PATTERN_DYNAMIC_STACK.md`, `DEV_MODES.md`, `SRAM_MANIFEST.md`, `MODULE_INTERCHANGE_SPEC.md`, `SCOPING_TARGETS.md` § Session 068 deferred items.

---

### 069 — Pattern Stack Service Bounded CPU Convergence (2026-09-20)
Session 069 implemented the seven-phase bounded-CPU convergence plan from `S069_ATS_PAT_BOUNDED_CLAUDE.md`, replacing the perpetual Tier 1/Tier 2 self-chasing defragmentation loop and clean-state full-bitmap scans with a finite repair epoch, owned trailing-slack reservation, reactive-only compaction, and elapsed-time CPU budgeting. Work order: Non-Semantic Plan → Non-Semantic Implementation → Slack/Reactive Plan → Slack/Reactive Implementation → Bounded CPU Plan → Pass 1 Implementation → Pass 2 Implementation.

**Non-semantic Pattern maintenance restriction.** Physical pool relocation decoupled from semantic AutoSave dirtiness. `pat_markPoolMutationDirty()` retired as the service's dirty-marking path; replaced by `autosave_markNonSemanticPatternDirty()` writing to a separate 16-bit non-semantic mask (`autosave_nonsemantic_pattern_dirty_mask`). New lowest-priority scheduler rung in `filesystem.c` with arm/due-tick debounce: the non-semantic scheduler arms only after the semantic Pattern scheduler has no pending work, uses a separate `fs_nonsemantic_pattern_due_tick` with configurable delay, and selects a non-active-first Scene for background write ordering. Total RAM: 5 bytes SRAM1 `.bss` (2-byte mask + 1-byte arm flag + 2-byte due tick). Hardware-accepted.

**Owned trailing-slack reservation.** A 512-byte bit-packed reservation image (`reservation_image[]` in PatternStackService.c) with the same geometry as the occupancy bitmap. The repair pass creates reservations by marking the chunk immediately following each occupied block as reserved trailing slack. The Gate-6 in-place growth path (`pat_tryAppendAutomation`) consumes reservations when appending automation entries. Reactive recovery reclaims surplus reservations under allocation pressure when the density latch is inactive. Density hysteresis: reservations are disabled at or above `PAT_RESERVATION_REDUCE_THRESHOLD` (70% occupancy) and re-enabled below `PAT_RESERVATION_RESTORE_THRESHOLD` (50%). The image is not persisted in PAT4 payloads and is cleared/lazily rebuilt at init, handover completion, and filesystem replacement. RAM: 512 bytes reservation image + small policy/rebuild flags. Hardware-accepted.

**Reactive-only compaction.** Periodic Tier 2 sweep deleted entirely. Compaction is now reactive: triggered only by a blocked allocation (fragmentation failure at `patSvc_submit()` direct path or queue drain). Two-pass search: first pass respects reservations (will not reclaim reserved trailing-slack chunks); second pass reclaims surplus reservations only when the density latch is inactive. The former elastic-gap policy is retired; `PAT_COMPACT_SCAN_PER_TICK` (16 address entries) is retained only as the reactive-recovery scan bound. Hardware-accepted.

**Finite bounded repair epoch.** Replaces the perpetual Tier 1/Tier 2 loop. The repair cursor sleeps at `PATSVC_ADDRESS_COUNT` (the sentinel above the valid address range) between epochs. It wakes only on: mutation, reservation consumed, density restore crossing, handover, or filesystem replacement. Adaptive per-tick budget: `PAT_REPAIR_SCAN_IDLE=16` address entries when no AutoSave work is pending, `PAT_REPAIR_SCAN_BUSY=4` under AutoSave I/O pressure. Once the cursor completes a full pass and returns to `PATSVC_ADDRESS_COUNT`, no further repair work runs until a wake event. Occupancy is reconciled at mutation/lifecycle boundaries and cached during clean idle ticks; the service does not rescan the unchanged bitmap on every pass. Hardware-accepted.

**O(1) scalar dirty predicate.** `autosave_dirty_count` (`uint16_t`) maintained atomically alongside the 3,856-byte scalar dirty mask. `autosave_maskByteOr()` increments the count by the popcount of fresh bits (bits not already set), using a 256-byte ROM lookup table `popcount8_lut` in `.rodata`. `autosave_maskBitTake()` decrements the count. `autosave_maskHasDirty()` becomes `count != 0` instead of a full-mask scan. DEV audit: every 1,000th `autosave_maskByteOr` call computes a brute-force popcount of the entire mask and compares; mismatch emits a `Z` AutosaveTrace stage record. The only idle-tick `patSvc_countUsed()` call (the clean-occupancy recount) was removed; all mutation-path recounts retained. `patSvc_countUsed()` itself optimized from a 2,048-bit loop to 64-word `__builtin_popcount`. RAM: 2 bytes count + 256 bytes ROM LUT + ancillary state. Hardware-accepted (Pass 1, 2026-09-20).

**Pattern AutoSave quiet window.** 250ms `AUTOSAVE_PATTERN_QUIET_WINDOW_MS` silence after the last semantic mutation before the Pattern scheduler admits a Scene. 5,000ms `AUTOSAVE_PATTERN_MAX_LATENCY_MS` hard ceiling: if a Scene has been dirty longer than this, it is admitted regardless of continued editing. Rotating Scene cursor (`fs_pattern_scene_cursor`) for fairness across 16 Scenes. Global timestamp via `timebase_tim2Now()` captured in `autosave_markPatternDirty()` and stored in `autosave_last_pattern_semantic_us`. The scheduler uses `fs_pattern_first_dirty_us` per-Scene for the max-latency decision. Hardware-accepted (Pass 1).

**Background CPU budget.** Shared elapsed-time budget across three consumer classes: repair (`patSvc_tick()`), scalar AutoSave drain, and Pattern AutoSave drain. Budget: 2.5% during playback (25µs per ms of wall time), 5% when stopped (50µs per ms). Signed credit primitive with overshoot tracking: `filesystem_backgroundBudgetRefill()` adds credit capped at one millisecond of accumulated time (prevents idle accumulation), `filesystem_backgroundBudgetCharge()` subtracts elapsed work, `filesystem_backgroundBudgetAvailable()` returns `credit > 0`. The repair section in `patSvc_tick()` checks budget availability before proceeding. DEV-only per-class elapsed-time accounting with `H` AutosaveTrace reports every ~5 seconds (approximately 5,000 ticks at 1 kHz). RAM: 36 bytes total (8 bytes always-on budget state + 28 bytes DEV accounting). Hardware: Pass 2 PENDING.

**Load/Save repair gate.** The repair section of `patSvc_tick()` (the bounded while-loop at PatternStackService.c) is suppressed when `menu_activePage == LOAD_PAGE || menu_activePage == SAVE_PAGE`. Queue drain and handover continue; only repair is suppressed. This complements the filesystem.c AutoSave/trace schedulers that already suppress themselves on Load/Save pages. Hardware: Pass 2 PENDING.

**Direct-path parity fix.** `patSvc_submit()` direct branch now classifies fragmentation failures (allocation attempt returns 0 but free space exists) separately from capacity failures and retains the failed event for reactive recovery instead of silently dropping it. New `D` PatternTrace stage for direct-path retained events. Hardware-accepted (tested alongside slack/reactive changes).

**New PatternTrace stages:** `V` (repair created in-place trailing reservation), `L` (repair relocated a block to create a reservation), `D` (direct-path mutation retained for reactive recovery). **New AutosaveTrace stages:** `Z` (dirty count mismatch DEV audit), `H` (budget report DEV accounting).

**Examined but unused plans.** `S069_ATS_PROBLEMS.md` diagnosed AutoSave CPU spikes during playback; root cause (perpetual Tier 1/Tier 2 chasing and layout-only dirty marking) was solved by the non-semantic restriction and reactive-only compaction. `S069_ATS_PAT_BOUNDED_CPU.md` was an earlier bounded-CPU planning draft superseded by the authoritative `S069_ATS_PAT_BOUNDED_CLAUDE.md` master plan. Neither contributed implementation code.

**Build metrics (final Pass 2):** `text=450,140`, `data=416`, `bss=291,756`; image 450,572 bytes. Deltas from S068 baseline: +312 text (budget primitive + repair gate + trace stages), +32 bss (budget state). Cumulative S069 RAM growth: non-semantic 5 B + reservation image 512 B + Pass 1 ~11 B + 256 B ROM LUT + Pass 2 36 B.

**Hardware validation:**
- Non-semantic restriction: PASS. Verified physical relocations no longer trigger semantic Pattern AutoSave dirty events; non-semantic scheduler drains layout-only changes at lowest priority.
- Slack/reactive compaction: PASS. Verified reservation creation, consumption by Gate-6 growth, reactive recovery under blocked allocation, density hysteresis behavior.
- Pass 1 (O(1) dirty, quiet window, popcount optimization): PASS (2026-09-20). Zero `Z` audit mismatches. Pattern AutoSave converges to idle within quiet window after last edit. `patSvc_countUsed()` matches brute-force recount at lifecycle boundaries.
- Pass 2 (CPU budget, Load/Save gate): PASS (2026-09-22).

**Files changed (across all phases, ~15 files):**

| File | Changes |
|------|---------|
| `PatternStackService.c` | Reservation image, repair epoch rewrite (sleep/wake cursor, adaptive budget, finite pass), reactive-only compaction (two-pass search, reservation-respecting), density hysteresis, `patSvc_countUsed()` popcount optimization, idle tick-tail recount removed, direct-path parity fix, Load/Save repair gate, budget query integration |
| `PatternStackService.h` | `patSvc_isChunkReserved()`, `patSvc_consumeReservation()` declarations |
| `PatternData.c` | `pat_tryAppendAutomation()` reservation consumption call, `pat_markPoolMutationDirty()` retired from service path |
| `Autosave.c` | `autosave_markNonSemanticPatternDirty()`, `autosave_dirty_count`, `popcount8_lut[256]`, `autosave_maskByteOr()` popcount increment, `autosave_maskBitTake()` decrement, `autosave_maskHasDirty()` O(1), DEV `Z` audit, `autosave_last_pattern_semantic_us` timestamp |
| `Autosave.h` | New function declarations, `AUTOSAVE_PATTERN_QUIET_WINDOW_MS`, `AUTOSAVE_PATTERN_MAX_LATENCY_MS` |
| `filesystem.c` | Non-semantic Pattern scheduler rung, quiet window/max latency scheduling, rotating Scene cursor, budget primitive (refill/charge/query), budget integration into scalar/pattern drain schedulers, `H` trace reports |
| `PatternTrace.h` | `V`, `L`, `D` stage codes |
| `AutosaveTrace.h` | `Z`, `H` stage codes |
| `config.h` | `PAT_REPAIR_SCAN_IDLE`, `PAT_REPAIR_SCAN_BUSY`, `PAT_RESERVATION_REDUCE_THRESHOLD`, `PAT_RESERVATION_RESTORE_THRESHOLD`, quiet window/max latency constants |
| `timebase.c` | No change (existing `patSvc_tick()` call site) |

**Deferred items carried to Session 070:**
- ~~Pass 2 hardware validation~~ — completed 2026-09-22, PASS.
- Background CPU budget module extraction from `filesystem.c` to dedicated `BackgroundBudget.c` — deferred review-only, not needed now.
- AutoSave OFF-to-ON re-enable convergence test matrix (`S070_AUTOSAVE_REENABLE.md`).
- Gate 1-4 items from `S070_GENERAL_FITNESS_AGENDA.md` not resolved in S069.
- Per-track scale/shuffle sequencer consumption (S068 deferred).

- **Find here**: [069_SESSION_HANDOFF_LOG.md](069_SESSION_HANDOFF_LOG.md), `PATTERN_DYNAMIC_STACK.md` §12, `AUTOSAVE.md`, `SRAM_MANIFEST.md`, `MODULE_INTERCHANGE_SPEC.md`, `SCOPING_TARGETS.md` § Session 069 deferred refactor target.

### 070 — Systems Fitness Pass: Load/Save Revision, Scene Automation, LED Consolidation, Runtime Overlay (2026-09-22/25)

Session 070 executed a four-phase bounded systems-level fitness pass before Phase 5 Effects development, beginning from the Session 069 hardware-accepted baseline at commit `9627f70` (text=450,140, data=416, bss=291,756; image 450,572 bytes) and closing at commit `e3ae961` (text=455,804, data=416, bss=291,820; image 456,236 bytes).

**Phase 1 — Engineering hygiene.** Makefile gained `-MMD -MP` and `-include $(OBJS:.o=.d)` for automatic header dependency tracking; the longstanding `make clean` footgun after header edits is resolved. `DEV_MODE_LOGGING=1` confirmed as default (config.h:88). `DEV_LOGGING_IWDG` stays inactive (config.h:200).

**Phase 2 — Load/Save revision (LSR-01 through LSR-04).** Four-item selection-coordinate architecture: (1) mark-and-flush HCNAMES checkpoint at browser domain transitions (Kit↔Instrument, type switches, VOICE button, Pot-1 entries, Instrument exit) with destination-state-before-flush ordering and optimistic repaint for immediate visual feedback; (2) deferred HCNAMES write via new scheduler rung in `filesystem_tick()` between PatternTrace flush and budget refill, with page-exit browser teardown and retained dirty mask for deferred completion; (3) blank=not-ready / `Empty`=proved-absence display semantics with OK disabled while unresolved, plus domain-mismatch check on all four `filesystem_*SlotName()` accessors; (4) single `uint8_t` generation counter (`menu_selectionGeneration`) with snapshot comparison in callbacks — mismatch is stale discard, Kit/KitMrp/Instrument loads no longer gate via `menu_storageBusy`, and OK commit increments generation to freeze display. Four files changed: menu.c +300 lines, filesystem.c +64, menu.h +14, filesystem.h +19. RAM: 2 bytes. Hardware-tested with SD_CARD_LSR01-FINAL trace (54,972 records, zero failures).

**Phase 3 — Feature behavior.** Three items: (3.1) Probability gating corrected — `seq_evaluateStepCondition()` reads specials before trigger-active check, `step_allowed` gates both trigger and automation, erase is independent. Initially implemented wrong (automation inside step-active block), remediated in `S070_PHASE3_FUCKUP_REMEDIATION.md`. (3.2) Scene automation targets 384–403 — 12 new Scene mod target entries (AUDIO_OUT 392–397, FX_SEND 398–403), `seq_applySceneAutomation()` static function with Voice Morph 7→8 bit expansion, `SCENE_MOD_TARGET_USE_AUTOMATION` flag, step-edit VOI cycles through 8 categories (voices 1–6, scn, fx), D17 category change defaults to `PAT_AUTOMATION_TARGET_OFF` sentinel, `va_scanService()` progressive scan for Scene target underlines (`va_searchSceneMask` 1 byte), `menu_sceneLiveRefreshService()` at 8 Hz during playback. (3.3) LED consolidation — `led_activeLayers[41]` per-LED bitmap, priority pulse > flash > blink/chase > base, `led_renderFromStack()` replaces blind `led_reset()` in all expiry paths, chase at blink priority. Build: 455,980 bytes at Phase 3 closeout (commit `e1a3223`).

**Phase 4 — Testing closeout.** Six findings, three test sets, three architectural decisions resolved. F1: `decode_devlogs.py` offsets shifted (SCENE_PARAMS_OFF 8→10, KIT_PARAMS_OFF 8→10, INST_NORMAL_OFF 11→13, INST_MORPH_OFF 83→85). Q1: `seq_applySceneAutomation()` replaced with runtime-only overlay architecture — `morph_step_override[6]` in presetMorphEngine.c, `slot6_track7_decay_step_active/value` in InstrumentManager.c, `preset_applyVoiceAudioOutRuntime()` in presetManager.c, `seq_scene_automation_dirty` (uint32_t) bitmap with `seq_restoreAllSceneAutomation()` walk from retained SceneData. LFO+step interaction: Morph LFO modulates around step override; decimation last-writer-wins; slot6 decay step>LFO>retained. FX_SEND skipped (no bus). Q2: Pattern generation fix — removed `fs_pattern_generation[si] = 0u` at 3 sites, boot reader seeds from `winner_generation`, renamed `filesystem_resetPatternAutosaveGeneration` → `filesystem_patternAutosaveOnLoad`. Q3: Transport restart automation restore — `seq_restoreAllAutomation()` walks all 6 slots' dirty bitmaps and restores from `morph_interpolation[]`, called from `seq_setStepIndexToStart()` before `seq_clearAutomationDirty()`; `seq_setRunning()` restructured for stop-first/start-last. Tests: T1 PASS (AutoSave OFF→ON), T2a PASS after Q2 fix, T2b PASS, T2c PASS, T3 PASS (automation restart). Q1 hardware verification PASS (160,129 records, zero E/X errors). Final build: 456,236 bytes at commit `e3ae961`.

**S071 carry-over plan:** Part A (per-Scene voice-edit mask A1–A10), Part B (base-independent LFO voice-morph contribution B1–B4), Part C (live Scene display C1, held-step underline C2, boot-state cleanup C3). Open questions Q-C1 and Q-C3 documented.

- **Find here**: [070_SESSION_HANDOFF_LOG.md](070_SESSION_HANDOFF_LOG.md), `PATTERN_DYNAMIC_STACK.md`, `AUTOSAVE.md`, `MODULE_INTERCHANGE_SPEC.md`, `BANK_PRESET_ARCHITECTURE.md`.

### 071 — Voice Morph Automation/Modulation Cleanup, LED Chase Defect, LFO Target Voice Handler Fix (2026-09-25/26)

Session 071 completed three planned feature items and two defect fixes on `dev-ph5-effects`, advancing from commit `7341d3b` (text=455,804, data=416, bss=291,820; image 456,236 bytes) to the final build at text=456,748, data=416, bss=291,900; image ~457,180 bytes.

**Part A — Per-Scene voice-edit mask (A1–A24).** Replaced the single global `bank_scene_mask_voice_edit` scalar with a 16-entry `uint16_t` array, one per Scene, each defaulting to self-only `(1u << i)`. Autosave Bank region expanded from 2 to 32 bytes (offsets 13..44). `bankset.bcg` parser reads both legacy single-key and new per-Scene `scene_mask_voice_edit_NN` keys; writer emits 16 per-Scene lines. All four filesystem load sites and one save site loop over 16 Scenes. Scene switch now queues `presetMorph_rebuildScene()` for immediate morph convergence. Resolves Q-C3 boot-state stale-bit bug.

**Part B — Base-independent LFO voice-morph contribution (B1–B8).** Reinterpreted the existing 144-byte `morph_lfo_contributions` table from `active+amount` to `direction+depth` (`PresetMorphLfoDirection` enum: NONE/MAIN/MORPH). Resolver computes signed deltas from the current effective base at resolution time, eliminating the stale-base bug when step automation changes the base between LFO sample and resolve. InstrumentManager encodes polarity to direction+depth without reading the morph base. New `presetMorph_effectiveVoiceBase()` helper consolidates base selection across all morph-engine paths. Zero additional SRAM.

**Part C — Scene superpage live display (C1–C11).** Added step-override tables for audio-out (6 bytes) and FX-send (6 bytes) in presetManager.c, with set/clear/get APIs and `preset_init()` clearing. Sequencer FX_SEND case now falls through to dirty-bit tracking. `menu_cellDisplayValue()` reads effective values (step override when active, else retained) for voice morph, audio out, and FX send on the Scene superpage. Immediate underline on held-step Scene-target automation write via `va_sceneSearchBitForCell()`. +12 bytes audio-out overlay, +12 bytes FX-send overlay.

**LED chase defect (Fix 1A/1B/2).** Root cause: spurious `LED_LAYER_CHASE` inversion installed at boot via `seq_realignActivePatternToMasterClock()` unconditionally queuing `SEQ_LED_DIRTY_CHASE` without testing `seq_running`. Three defect paths: boot, transport stop (chase persists), PERF Scene change while stopped. Fix 1A: drain-side chase guard in `led_processSeqLedState()` — branch on `seq_isRunning()`, clear chase when stopped. Fix 1B: `seq_setRunning(0)` queues `SEQ_LED_DIRTY_CHASE` so drain clears the layer. Fix 2: legacy `bankset.bcg` single-key mask migration now expands to `(1u << scene_i)` self-only defaults.

**T12 morph assignment defect.** Root cause: `INSTRUMENT_BIND_LFO_TARGET_VOICE` handler was store-only — changing the voice cell from "scn" left stale `morph_lfo_contributions` active. Fix: voice cell handler now reads sibling param token via `instrumentManager_descriptorIndexForBinding()` and calls `instrumentManager_installLfoModulationTarget()`, clearing stale contributions through the existing restore path.

All 24 tests PASS on hardware. SRAM growth: +86 bytes total (+30 BankData mask, +32 `op_bankset_state` staging, +12 audio-out overlay, +12 FX-send overlay). Parts B and T12 are zero-growth.

- **Find here**: [071_SESSION_HANDOFF_LOG.md](071_SESSION_HANDOFF_LOG.md), `BANK_PRESET_ARCHITECTURE.md`, `MODULE_INTERCHANGE_SPEC.md`, `SRAM_MANIFEST.md`.

### 072 — Phase 5 Effects Bus (2026-09-27/28)

Session 072 implemented `EFFECTS_BUS_FEATURE_PLAN.md` Steps 1–11 on
`dev-ph5-effects`, from the S071 close (text 456,748; flash headroom
34,356 B) to text 483,024 / data 416 / bss 426,336 (flash payload 483,440 B;
headroom 8,080 B).

- **Steps 1–2:** the sine table moved to flash, and the rest of DTCM became
  the 126,624 B `.dtcm_fxbuf` arena with the `FxBuffer` API and handoff
  record. Voice volume moved out of the engines into the mixer. This also
  fixed Snare/Cymbal/HiHat applying `vol` before distortion.
- **Steps 3–5:**
  - a 420 B `effect_record_t` in every Scene, and Effect Morph as Scene
    parameter 40;
  - `EffectsManager` with the `off`/`flt` registry and per-block
    resolution; the float SVF;
  - the FX bus: pre-volume sends, `pre`/`pst`/`fx` fader modes, and a
    routed return with balance/pan.
- **Step 6:** `.fx` v2 files, HCNAMES 145 → 161 rows, AutoSave v3 with the
  Effect region and boot readers, and an atomic Scene+Kit+Effect staging.
- **Steps 7–8:** the SHIFT+PERF Effect page (`menuEffects.c`; Euklid
  compiled out). The FX sequencer adds a TIM3 latch, `fwd/rev/pip/rnd/sel`,
  lock editing and page-owned LEDs. The shared StepScale table is also used
  by the track-scale UI.
- **Step 9:**
  - `fx` step-automation category (IDs 448..510), with end-of-automation
    markers and a reset latch;
  - live `fxm` (404);
  - LFO `fx` namespace (8) with base-independent entries.
- **Step 10:** the VOICE edit-mask layout gate, re-validation, and Effect
  edit fan-out.
- **Step 11:** `EFFECTS_BUS_REFERENCE.md`, spec and comment closeout
  (byte-identical build).

Hardware: Step 1/2/5 production checks and the Step 8 test points (with
`flt`) passed. The Step 6–10 acceptance matrices are pending; see the
checklist in the log.

- **Find here**: [072_SESSION_HANDOFF_LOG.md](072_SESSION_HANDOFF_LOG.md),
  `EFFECTS_BUS_REFERENCE.md`, `EFFECTS_BUS_FEATURE_PLAN.md`, `AUTOSAVE.md`,
  `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`,
  `BANK_PRESET_ARCHITECTURE.md`, `PATTERN_DYNAMIC_STACK.md`,
  `SRAM_MANIFEST.md`, `DEV_MODES.md`, `S073_SESSION_STARTUP.md`.

### 073 — Program Flash Expansion, Load Samples Restore, DSP CPU Refactor (2026-09-28/29)

Session 073 ran on `dev-ph5-effects` from the S072 close (`05bbd83`; text
483,024, payload 483,440 B, 8,080 B free in 480 KiB) to HEAD `692abf8` plus
uncommitted closeout edits (text 486,688, data 416, bss 426,336; payload
487,104 B of 753,664; ITCM 4,168 B).

- **Flash expansion.** The bootloader study and probe tests were skipped by
  user decision. Sector 6 moved from samples to the application (736 KiB
  window, samples from sector 7), `Reset_Handler` is linked first, and every
  boot checks a stamped per-sector CRC32. The image boots on hardware. The
  bootloader stays unproven past `0x08080000`.
- **Post-flash bugfixes.** Load:[Samples] had been missing from the Load
  whitelist since July; restored with a wait-for-idle, hardware PASS. Slow
  Load type switching was analysed and deferred (trace logger stays on).
  The unrequested growth-drill knob was removed.
- **DSP CPU refactor** under the new constant-CPU rule: batched ZDF filter
  divisions (S1), string-free descriptor writer tags, word-store DMA pack with
  a Normal non-cacheable MPU region, fused voice post-chains, one-pass mixer
  dry + send, and an octave edge table instead of `log2f()` (all S0 except
  the approved S1/edge cases). Silence gating and a software noise PRNG were
  rejected. Hardware: about 10 % less CPU on the worst-case Scene with the
  stereo filter Effect.
- **Tools and docs.** `tools/dsp_test/` host bench (`DSP_TEST.md`); new
  `INSTRUMENTS_DSP_REFERENCE.md` and `EFFECTS_MIXER_DSP_REFERENCE.md`;
  `SRAM_MANIFEST.md` renamed `STORAGE_SRAM_MANIFEST.md` with the flash
  material.

- **Find here**: [073_SESSION_HANDOFF_LOG.md](073_SESSION_HANDOFF_LOG.md),
  `STORAGE_SRAM_MANIFEST.md`, `INSTRUMENTS_DSP_REFERENCE.md`,
  `EFFECTS_MIXER_DSP_REFERENCE.md`, `CPU_USE_DSP_AUDIT.md`,
  `tools/dsp_test/DSP_TEST.md`,
  `knowledge_files/drafts/MENU_LOAD_SPEEDUP_SMOOTHNESS.md`,
  `S074_EFFECT_BUGS_BUFFER_USE.md`.

### 074 — Effect Underlines, CrumpBit, Bus Compressor, `xfd` Fader, AutoSave Torn-Record Fix (2026-09-29/30)

Session 074 ran on `dev-ph5-effects` from the S073 close (`692abf8`; text
486,688, payload 487,104 B) to HEAD `50610dd` (text 502,512, data 416, bss
426,392; payload 502,928 B of 753,664; ITCM 4,168 B; DTCM statics 4,480 B;
FX arena 126,592 B). Every item below is committed and accepted on hardware
by the user. **Phase 5 (Effects bus, initial pass) is largely complete.**

- **Effect-page automation underlines.** Parameter names are underlined for
  any stored Pattern automation (all 7 tracks of the viewed Pattern) or FX
  lock (any of the 16 steps). The VOICE search state is reused (0 B RAM). A
  follow-up fixed the underline flash on SEQ hold/release
  (`MENU_FX_ACT_HOLD_REPAINT`).
- **Image script fold.** `tools/build_lxrv2_img.py` now stamps the boot image
  check. `stamp_image_check.py` is deleted, `lxr02.bin` stays unstamped, and
  the `.img` SHA-256 is the one to record.
- **CrumpBit (`cbt`, registry id 2).** The first buffer-using Effect: an
  8-bit offset-binary ADC → data-line bit masks (off/invert) → DAC → 10 Hz AC
  coupling, feeding a mono 8-bit tape-style delay (20 ms–1.60 s, 150 ms
  glide, tempo Sync) in 70,592 B of the arena.
  - The Effect-page framework gained type-painted rows, value-format hooks,
    SELECT-LED ownership and a home screen.
  - It closed the three arena gaps: the same-type handoff refresh, the return
    ramp while `off`, and the `fxbuf_init()` order.
  - The runtime is 56 B inside the unchanged 76 B union.
  - It is the first image past `0x08080000`: the bootloader writes sector 6.
- **Master bus compressor (`cmp cam ctm csc`).** A Scene-owned, LA-2A-like
  soft-knee RMS optical compressor on St1 or St2, with a velocity³ trigger
  sidechain. It is not an Effect type.
  - It has tuning revision 1, then band-split saturation (a 2 kHz one-pole
    split, α 0.25, a C1 knee to full scale).
  - Storage: AutoSave Scene params 41–44, four `sceneset.scg` keys, +64 B
    SRAM1 and 32 B DTCM.
  - The settings page is always last (cues `^`/`+`, BC18 diagnostic check).
- **Fourth fader mode `xfd` (3).** Dry = vol × fader; send = send × the
  mirrored fader, using a closed-form taper inverse with one division.
  Stored values are 0..3; older firmware rejects `3`.
- **AutoSave torn-record fix.** A publication cut by power loss left
  `.hcprms1` at AsyncFATFS's cluster-rounded 65,536 B.
  - The validators read the tail one byte per poll; the DEV stall observer
    aborted every drain, so nothing published from then on (663 drains over
    10 boots) and the boot reloaded the whole Bank.
  - Fix: a one-byte EOF probe shared by both validators, `V` flag bits 4..5,
    and a progress-aware drain observer. No UI, per user policy.
  - Hardware: the card repaired itself (generations 101 → 144, boot reader
    1,383 ms).

- **Find here**: [074_SESSION_HANDOFF_LOG.md](074_SESSION_HANDOFF_LOG.md),
  `dsp_instruments_effects/EFFECTS_BUS_REFERENCE.md`,
  `dsp_instruments_effects/EFFECTS_MIXER_DSP_REFERENCE.md`,
  `dsp_instruments_effects/CPU_USE_DSP_AUDIT.md`, `AUTOSAVE.md`,
  `DEV_MODES.md`, `ASYNCFATFS_REFERENCE.md`, `STORAGE_SRAM_MANIFEST.md`,
  `FILESYSTEM_SPEC.md`, `MODULE_INTERCHANGE_SPEC.md`,
  `S075_PH6_COPY_CLEAR.md`.

### 075 — Phase 6 Copy/Clear, `srt` Retired, F1/F2 Follow-ups, Copy/Clear Trace, Automation Priority Fix (2026-10-01/03)

Session 075 ran on `dev-ph6-copyclear` from the S074 close (`50610dd` /
`b33c94e`; text 502,512, bss 426,392) to HEAD `76aef20` (text 532,408, data
416, bss 426,712; payload 532,824 B of 753,664, headroom 220,840 B; ITCM
4,168 B; DTCM statics 4,472 B; FX arena 126,592 B; `.img` SHA-256
`d1c0aac2…9ceb`). The user tested the first pass, F1 and F2 on hardware and
fed back each round; F3 "seems ok". **Phase 6 has started.**

- **Copy/clear (`Core/Menu/CopyClear/`, four file pairs; replaces
  `copyClearTools`).** COPY held + an object copies; SHIFT + COPY clears.
  - Sources: step, step range, bar, bar range (STEP), track, Scene (PERF),
    FX step/range (EFFECTS). Menus: `step|bar -> repl/merge`,
    `auto -> repl/merge`, `track`/`instrument`, Scene
    `scene/settings/kit/effect/pattern`, FX `step`.
  - Clears: step/bar/track (`… auto`, `… notes`, `send` in EFFECTS), PERF
    Scene clears, EFFECTS SEQ clear, endless-pot clears of automation
    (8-entry register).
  - Background service: queue of 4, per-Scene exclusive Pattern boundary,
    permanent 132 B swap block per pool (8,060 B usable), raw block API,
    sliding compaction, automation retargeting, early trigger bits with
    drop-restore, 0.1 % trickle governor, lazy 9 kB name-buffer loan, one
    HCNAMES rewrite (`HNcU`). AutoSave/maintenance suspended per operation.
  - Scene children fan out through the edit mask; Pattern data never does.
- **Global `srt` retired;** PERF `fxm` (Effect Morph) takes its cell. AutoSave
  Scene cell 7 reserved (written 127); Scene target 390 a placeholder.
- **F1:** source blink removed, menu on first row press, bar 2–8 range bug
  (4-bit press stack) fixed, kept clear selection per button group, `Copy`
  indicator at column 9, `notes` keeps probability, `auto -> repl` carries
  probability; DEV stage-`c` trace.
- **F2:** St1 route and compressor off/0/0/off defaults, `Copy`/`Clear`
  header, Effect full views long-name only (`copyField` overread fix), one
  pan rule (stored 63 = centre = `0`), CrumpBit defaults and `snc`,
  morphable FX send (`fx_send_morph[6]`, AutoSave cells 45..50), VOICE
  hold-SHIFT Morph view, Effect-page SHIFT+TRACK voice-mix overlay (last
  TRACK pressed, no mutes while held), `verify_bank_autosave.py` rebuilt.
- **F3 automation priority fix:** a menu edit no longer resets automated
  parameters mid-note. Automation always wins until the voice's next trigger
  (`seq_automationHoldsParameter()` guard on every Morph-base write); a menu
  edit applies only that parameter's interpolation; external MIDI CC/NRPN is
  lowest priority (stores the clamped Normal endpoint, Morph sweep applies).
- RAM (all approved): F2 +101 B; F1 net +124 B; base pass +92 B net; DEV
  trace +24 B.

- **Find here**: [075_SESSION_HANDOFF_LOG.md](075_SESSION_HANDOFF_LOG.md),
  `COPYCLEAR_UTILITIES.md`, `PATTERN_DYNAMIC_STACK.md` (§3, §6, §12.17),
  `MODULE_INTERCHANGE_SPEC.md`, `BANK_PRESET_ARCHITECTURE.md`,
  `AUTOSAVE.md`, `FILESYSTEM_SPEC.md`, `DEV_MODES.md`,
  `STORAGE_SRAM_MANIFEST.md`, `dsp_instruments_effects/EFFECTS_BUS_REFERENCE.md`,
  `dsp_instruments_effects/INSTRUMENTS_DSP_REFERENCE.md`.

### 076 — Override Clear Rules, LFO Scene Retrigger, Morph Copy/Reset, Reload Scene, Bar Chaselight, Pattern Length (2026-10-06)

Session 076 ran on `dev-ph6-cleanup` from the S075 close (`76aef20`; text 532,408, bss 426,712) to uncommitted (text 535,976, data 416, bss 426,744; payload 536,392 B of 753,664, headroom 217,272 B). Four parts implemented:

- **P1 override clear rules:** Rule A (a non-automation write to a parameter clears its step override) and Rule B (Scene activation clears all five override families — instrument, Scene target, voice audio-out, slot-6 track-7 decay, and Effect). 7 files, 16 inline additions.
- **P2 LFO retrigger `scn` + phase offset fix:** LFO retrigger value 7 (`scn`) performs Scene-change phase handoff via a per-slot `lfo_scene_handoff` struct (+32 B BSS); the LFO phase offset scaling fix converts the raw byte through `IM_SPECIAL_LFO_OFFSET` to full 32-bit phase. 9+1 files.
- **P3 morph reset/copy:** `reset morph` (track and Scene), `reset fx morph`, `copy morph` (track and Scene). `CC_CLEAR_SEND` moved from value 4 to 5. 8 files, +2,848 B flash.
- **P4 reload scene / bar chaselight / pattern length:** `reload scene` in the PERF clear menu (fire-and-forget Scene reload from HCNAMES source); bar chaselight on SELECT LEDs in STEP mode; SHIFT+SELECT sets per-track pattern length. 5 files, +792 B flash.

- **Find here**: [076_SESSION_HANDOFF_LOG.md](076_SESSION_HANDOFF_LOG.md),
  `COPYCLEAR_UTILITIES.md`, `BANK_PRESET_ARCHITECTURE.md`.

### 077 — Background Scene Region, Per-Track Scene Playback, Blank Menu Fix, Scene Morph Fan-Out, Bar-to-Step Copy, PERF Morph Underline (2026-10-08)

Session 077 ran on `dev-ph6-cleanup` from the S076 close (text 535,976, bss 426,744) through six parts to final build text=538,416, data=416, bss=427,008 (payload 538,832 B of 753,664, headroom 214,832 B). BSS +264 B from S076 (256 B static paste table + 8 B alignment).

- **P1 background Scene region (17th `pat_background_region`):** replaced `pat_autosave_snapshot` with an identical-type `pat_background_region` (10,519 B, same as one Scene). `pat_snapshotScene()` / `pat_autosaveSnapshot()` now operate on it; new `pat_backgroundPoolMut()` returns the background pool for copy/clear overlap pastes. `copyClearService.c` gained a static `ccSvc_snapTable[128]` (256 B BSS) for the paste source table, no longer stored in the 9 kB name buffer. `CC_SNAP_OFFSET` widened from `0x07FFu` to `0x0FFFu`. New `filesystem_patternSnapshotInUse()` returns nonzero during autosave drain phases 2–6. Overlap path waits on the filesystem gate instead of the retired `ccSvc_ensureScratch()`.
- **P2 per-track Scene playback (50 changes across 16 files):** `seq_perTrackPattern[7]` for independent track-to-Scene mapping; `seq_perTrackActive` flag; `seq_setTrackPlayedScene()` / `seq_clearPerTrackOverrides()` / `seq_getTrackPlayedScene()` APIs. Sequencer ISR reads played Scene per track for region/specials/automation/erase. `preset_startSingleVoiceApply()` / `preset_tickSingleVoiceApply()` factor single-voice instrument apply from the drumset worker. PERF hold-VOICE+press-SEQ gesture assigns tracks to Scenes; double-click detector (`dblclick_onPress()`, `DOUBLE_CLICK_TIMEOUT 300u`). Live mixer reads from played Scene via `preset_getSlotPlayedScene()`. PERF LED refresh with tempo pulse and viewed-scene blink. Bug found and fixed: `dblclick_onPress()` timing comparison inverted (fast double-clicks treated as two singles).
- **P3 blank menu after Scene Load fix:** root cause was background `.hcnames` rewrite raising `menu_storageBusy` for ~3 s, locking mode switches/encoder/pots/widgets/copy-clear. Fixed with new lightweight `menu_residentNameDeferredFlushComplete()` callback that never touches `menu_storageBusy`. A1 fix: `menu_endResidentNameScratchSession()` guard — if `filesystem_status() == FS_STATUS_BUSY`, return 0 with no overlay (prevents spurious FsErr). Hardware verified: primary symptom confirmed fixed.
- **P4 Scene morph fan-out correction:** `ccCopy_runSceneMorph()` and `ccClear_runResetSceneMorph()` rewritten with `bank_sceneFanoutMask()` loop and per-member Effect type check, matching the fan-out model of `copy kit`/`clear fx`. Labels corrected: `"morph"` → `"inst -> morph"`, `"scene morph"` → `"scene -> morph"`. Pre-existing §13 error in `clear reset fx morph` row corrected.
- **P5 bar-to-step copy:** new `CC_KIND_BAR_TO_STEP` (6); `cc_copySeq()` routes bar source to step destination via `ccCopy_requestBarToStep()`; `ccSvc_pasteGeometry()` new case uses bar source coords (src×16) with step destination coords (job->start directly). No identical-paste check (cross-kind is never identical).
- **P6 PERF mode morph automation underline:** new `va_searchPerfMorphMask` (7-bit mask: bits 0–5 per-voice morph, bit 6 effect morph). `va_scanService()` PERF branch classifies morph automation. New `menu_applyPerfMarkers()` walks 4 visible compact-view cells and applies underline markers. Extensions to `menu_repaintGeneric()`, `menu_serviceRuntimeWidgets()`, CGRAM retry guard, `menu_patternContentChanged()`, `menu_switchPage()` PERF entry, and `menu_automationTargetCleared()`.

- **Find here**: [077_SESSION_HANDOFF_LOG.md](077_SESSION_HANDOFF_LOG.md),
  `COPYCLEAR_UTILITIES.md`, `PATTERN_DYNAMIC_STACK.md`, `STORAGE_SRAM_MANIFEST.md`,
  `BANK_PRESET_ARCHITECTURE.md`, `AUTOSAVE.md`.

### 078 — Continuous Per-Track Step Scale, Shuffle, Run Modes, Track Morph/Automation, STEP Held-Step Editing, Run-Mode Remediation (2026-10-08/10)

Session 078 ran on `dev-ph6-cleanup` from the S077 close (`8c123fb`; text 538,416, bss 427,008) through `0c23def` (P1) and `b537e6f` (P2+P3) to uncommitted P4 (text 539,856, data 416, bss 427,616; payload 540,272 B of 753,664, headroom 213,392 B). Four parts:

- **P1 track settings expansion:** 128-position continuous log step scale (0.25×..8×, 14 nudged musical stops, default CC 76 = 1/16) with a Q8.8 LUT and per-track DDA accumulators (drift-free fractional timing; seed `interval − 256`); FX sequencer on the same curve (DDA + step counter; `.fx` tokens map to CCs); per-track shuffle on the 1/16 grid (`shuffle × 24 / 256` ticks, odd steps); per-track run modes fwd/rev/pip/rnd/onc/1fr (`track_play_mode[7]`, PAT4 track byte 3, once-mode retrigger rules); morphable length/scale/shuffle (Scene endpoints `track_morph_*[7]`, AutoSave cells 51..71, `sceneset.scg` lines, effective cache `seq_effectiveTrack*[]` per played Scene, voice Morph amount drives its tracks); Scene automation targets 405..425; STEP SHIFT Morph view; `tools/convert_scene_scale.py`. RAM +608 B bss (76 B ISR-static, 24 B overrides, 336 B Scene endpoints, 112 B region).
- **P2 STEP multi-step editing:** held steps broadcast velocity/note/probability; held steps + TRACK opens a held-step track-automation overlay (`len`/`scl`/`shf` written to held steps; SHIFT+COPY + pot clears held steps only; `copyClear_isClearMode()`).
- **P3 underline/clear fix:** STEP-page Pattern search (`VA_SEARCH_SCENE_TRACK_BIT`, `va_seqTrackSearchBit()`), name underline with or without held steps, editor/Scene/copy-clear restarts, `menu_knobClearTarget()` STEP arm for pot clears; dead presence byte removed. Hardware 14/14 PASS.
- **P4 run-mode remediation:** STEP Morph view gated on physical SHIFT (fixes stuck view after SHIFT+mode button, busy page refusal, dropped release); **rule: any SHIFT Morph view shows/edits Normal for non-morphable parameters**; label `run`/`Track`/`RunMode`. Hardware PASS.
- **Hardware:** P1, P2, P3 and P4 all PASS (user, 2026-10-10).
- **Retest:** S076 P4, S077 P1 and S077 P2 checklist sections all PASS; 3.10/3.14/3.15 and C1–C6 open. Open finding: STEP marker retry gap (`menu.c` ~13329).

- **Find here**: [078_SESSION_HANDOFF_LOG.md](078_SESSION_HANDOFF_LOG.md),
  `PATTERN_DYNAMIC_STACK.md` (§6.4), `BANK_PRESET_ARCHITECTURE.md`,
  `MODULE_INTERCHANGE_SPEC.md`, `FILESYSTEM_SPEC.md`, `AUTOSAVE.md`,
  `COPYCLEAR_UTILITIES.md`, `STORAGE_SRAM_MANIFEST.md`,
  `dsp_instruments_effects/EFFECTS_BUS_REFERENCE.md`.

### 079 — Step Trigger Conditions, Per-Step Roll/Rhythm/Fill, Micro-Timing, P2 Remediation (2026-10-10)

Session 079 ran on `dev-ph6-cleanup` from the S078 close (text 539,856, bss 427,616) through two parts to final build text=544,072, data=408, bss=427,776 (payload 544,480 B of 753,664, headroom 209,184 B). BSS +160 B from S078 (P1 +80 B: ~67 B sequencer condition/roll ISR state + 13 B alignment; P2 +80 B: InstrumentManager gate arrays 54 B padded to 56 B + sequencer duck arrays 21 B padded to 24 B). Two implementation parts plus SD_CARD conversion and a P1 addendum:

- **P1 step trigger conditions, roll, and micro-timing (design + implementation):** expanded the dynamic pool block from 3 specials (note/velocity/probability) to 7 specials (note/velocity/condition/roll/timing/rhythm/fill) using flag bits 0–6. `PAT_SPECIAL_PROB_BIT` → `PAT_SPECIAL_COND_BIT`; four new bit definitions (`ROLL`, `TIMING`, `RHYTHM`, `FILL`). `PAT_SPECIAL_FLAGS_MASK` = `0x7Fu`. `pat_step_specials_t` widened to 8 fields; `PAT_RAW_BLOCK_MAX` 132 → 136, `PAT_POOL_SWAP_CHUNKS` 33 → 34. `pat_rawEncode()` signature widened from 3 positional values to `const pat_step_specials_t *`. Four new setters (`pat_setStepRoll/Timing/Rhythm/Fill`); `pat_setStepProbability` → `pat_setStepCondition`. PatternStackService: 5 new ops, service setters. Sequencer: `seq_evaluateStepCondition()` — full 39-entry dispatch (10 probability, 10 repeat-count X:Y, fill/!fill, last/!last, 14 mute/!mute across 7 tracks); self-mute bypass on muted tracks (reads address bit 14, pool condition byte, evaluates if self-mute); `seq_trackRepeatCount[7]`, `seq_trackLastConditionFired[7]`, `seq_fillActive`; per-step roll retrigger engine with rhythm-modified velocity, fill gate, and carry-over across matching steps; micro-timing merged with shuffle deferral. STEP page: 2 step-special subpages (sub 1 = vel/not/cdn/tim, sub 2 = rol/rtm/rfl), with scroll chain sub 1 → sub 2 → automations. PERF fill mode: `seq_fillActive` arm/disarm on hold past `DOUBLE_CLICK_TIMEOUT`. PAT4 version 1 → 2; `tools/convert_pattern_specials.py` (offline probability → condition converter, new). 16 files changed.
- **P1 addendum (3 post-testing fixes):** (a) subpage 2 unreachable — chained sub 1 → sub 2 → automations in `menu_moveToMenuItem()`, changed `menu_stepAutomationPageActive()` predicate to `== 2u`; (b) display text corrections — `con` → `cdn`, `dly` → `tim`, `Conditn` → `Conditin`, `MicTimng` → `% Delay`; (c) 7th-track mute condition — extended condition table from 37 to 39 entries (added `7mu`/`!7m` at indices 37/38), modulus 6 → 7, boundary 30 → 31, clamp 36 → 38.
- **P2 remediation (4 hardware-testing fixes, design + implementation + assessment):** (1) step-button re-press toggle — `menu_toggleStepEditSubpage()` flips SEQ sub 1 ↔ sub 2; routed in `buttonHandler_seqButtonPressed()` SELECT_MODE_STEP arm. (2) `>` scroll marker on roll subpage — `checkScrollSign()` subpage-2 arm, positions 0–2. (3) rhythm label/category/order — `rrt` → `rtm`, `RlRhythm` → `Rhythm`, `CAT_STEP` → `CAT_VELOCITY`; decoder `off` for byte 0/cycle<2/full≥cycle; `stepRollRhythmBytes[21]` ordered list (off + 10 halve + 10 double, cycles 2–5, equal pairs excluded); `menu_rollRhythmStep()` stepper called from encoder and endless-pot hooks; clamp snaps to list. (4) roll fill duck — removed `instrumentManager_applyTriggerGateDecay()`, `voiceControl_noteOnGated()`, `seq_triggerVoiceGated()`; added per-slot `gateFade[6]`/`gateFadeStep[6]`/`gateDuck[6]` in InstrumentManager, `ROLL_FILL_FADE_MS 5u` in config.h, `instrumentManager_requestGateDuck()`/`instrumentManager_gateGain()` APIs; mixer folds gate gain into dry + send; sequencer `seq_rollDuckDelta/Delay/Active[7]` with `seq_rollArmDuck()`. Roll + duck resets at all four sequencer reset sites. DSP classification: S0 bit-identical when no duck active, S4 audible by design when active, constant cost. Post-implementation assessment: all 5 schedule steps PASS, 0 issues.
- **SD_CARD conversion:** `tools/convert_pattern_specials.py` converted 194 PAT4 v1 files → v2 across 3 banks (Bank 000, 002, 003).

- **Find here**: [079_SESSION_HANDOFF_LOG.md](079_SESSION_HANDOFF_LOG.md),
  `PATTERN_DYNAMIC_STACK.md`, `MODULE_INTERCHANGE_SPEC.md`,
  `STORAGE_SRAM_MANIFEST.md`.

### 080 — PERF Performance Surface: Looper, BAR Overlay, SHIFT+REC Menu, Scene Queue/Change Division, Scene Chaining, Loopable Tracks (2026-10-10/11)

Session 080 ran on `dev-ph6-cleanup` from the S079 close (`efcdbe1`; text 544,072, data 408, bss 427,776) through `8c5946d` (P1 code + plan), `e621884` (P2 plan) and `4869a98` (P2 implementation, hardware OK) to final DEV link text=556,008, data=412, bss=427,976 (payload 556,420 B of 753,664, headroom 197,244 B). BSS +200 B. Two parts:

- **P1 plan + implementation (phases A–F of 8):** PERF page split to two sub-pages (`mrp fxm 1VM 2VM` / `3VM..6VM`) with the cursor reset on entry; trigger conditions `lop`/`!lp` inserted at 23–24 (41 entries; mute groups now 27–33 / 34–40; pre-existing S079 mute-label order bug fixed); SELECT1..8 performance looper (1 bar .. 1/128; BAR1 triplet, BAR2 dot); BAR `<`/`>` VOICE-trigger overlay (12 types: vmx v10 v64 v32 flm fls r/8 r16 r32 r64 r6t 128; note `def`/0..127; 1 ms foreground repeat timer); SHIFT+REC settings menu (RECORDING_PAGE: overlay sub-page 0, `qnt` sub-page 1; cross-sub-page encoder step); scene change division `scd`, queued change `qcd`, queue action `qac` with ISR boundary detection → foreground executor. Phases G (chaining) / H (AutoSave) deferred, D partly done.
- **P2 defect remediation + Phase G (16 items):** first P2 attempt rolled back after hardware test (looper out of sync on individual tracks, queued-scene blink not continuous, chain menu snapping back, scene restarts from bar 0). Root causes traced; redesign: **master-clock-anchored looper** (per-track anchor tick + pre-advance snapshot; wrap before the DDA advance when `(elapsed−anchor) % L == 0`; loop start = start of the fastest looped track's current step or last `qnt` boundary, found by rewinding; resume by projecting the snapshot forward; scene change keeps anchors and re-snapshots the incoming Scene at the same master tick — **spec correction**, user; resetting change rebases to tick 0; all publishes under PRIMASK); loop sustained by any SELECT / looped VOICE / BAR; VOICE release drops its track; SEQ always a full change while looping; per-track `lop` (Loopable) flag (region `track_loop_exclude`, PAT4 track header byte 4, no version bump); queued-scene double-rate flash on a new `LED_LAYER_FAST`; latched SHIFT+REC and chain-editor menus (SHIFT release ignored, SHIFT press closes, its release consumed); duplicate `pcr` removed (one PC reset = `PAR_BAR_RESET_MODE`, direct + chain changes); queue actions `nrm mut mrp res u+r o+r mmr rld r+r` with the queued change's own reset (reload deferred); instant/stopped queue fires at once; mute LED mirror sync; no SELECT LED in PERF unless looping; **Phase G scene chaining** (per-Scene `cn1 nx1 cn2 nx2`, 79 conditions / 44 next values, TIM3 evaluation at bar/repetition ends, `stp` freeze, `slf` repeat, SHIFT+PLAY+SEQ editor on PATTERN_SETTINGS_PAGE, sceneset keys, AutoSave Scene cells 72–75 in reserved space); AutoSave restore `return`→`continue` fix. Follow-up: compressor alone on global sub-page 3 (`^` after `qac`, `+` on cmp page), `qcd` gains 5b..9b 12b 15b 16b.
- **Hardware:** P1 tested (defects → P2 plan); final P2 "seems ok so far" (user); Step 14 follow-up PASS (2026-10-11). Full T-row matrix not run row-by-row.

- **Find here**: [080_SESSION_HANDOFF_LOG.md](080_SESSION_HANDOFF_LOG.md),
  `MODULE_INTERCHANGE_SPEC.md` (PERF performance surface),
  `PATTERN_DYNAMIC_STACK.md` (§6.5 looper, §6.6 scene change/queue/chain,
  §1/§7 loop exclude), `BANK_PRESET_ARCHITECTURE.md`, `AUTOSAVE.md`,
  `FILESYSTEM_SPEC.md`, `STORAGE_SRAM_MANIFEST.md`, `COPYCLEAR_UTILITIES.md`.

### 081 — Live Record, Live Erase, Automation Ramps (`asm`), Loop While Record, VOICE Bar Pulse (2026-10-12/16)

Session 081 ran on `dev-ph6-cleanup` from the S080 close (`02553df`; text 556,008, data 412, bss 427,976) through the commits `96a403b` and `0a35d8d` (plan and schedule), `a6c96a0` (plan amendments), `d21e245` (P1 code), `b6c7b86` (P1B, P1C and P2 code), `4d5c2c5` (first-change follow-up) and `2a0fd86` (P3, P4 and G-1). PR #7 merged it. The final DEV link is text=573,296, data=416, bss=429,112 (payload 573,712 B of 753,664 B, headroom 179,952 B): bss +1,136 B and data +4 B. **This log was written after S082 landed.** S082 branched from `2a0fd86` and did not change LiveRecord. Four parts:

- **P1 live record (R1–R19; Q1–Q22, F-A..F-S, L1–L3), with fix rounds P1B and P1C:**
  - **New module `Core/Sequencer/LiveRecord.c/.h`.**
    - Modes: OFF, LATCH (REC tap, toggles on release), OVERDUB (REC held past 300 ms) and ERASE (SHIFT+CLEAR while armed).
    - `rtk` is the recording track: it follows the active track, and SHIFT+REC sub-page 2 can override it.
    - The target Scene is T = P(rtk). Writes go through a Pattern Stack Service target override, and ownership rules apply.
    - State: latch, dirty and erase bitmaps of 512 bits each.
    - TIM3 feeds a step-boundary ring of 16 × u16 entries (step, track, fired, and the jump bit added in P3).
    - Automation is written only on real changes (L3).
  - **Triggers:** overlay hits are placed on the track's live cursor:
    - un-quantised, as a micro-timing delay from the nominal step start (shuffle applies only at playback);
    - `qnt` 1/8..1/64: snapped on the master grid;
    - the new `qnt trk`: snapped to the track's step grid.
    - Flams and rolls follow §8.7–§8.8. Echo marks with a deadline stop the live hit from doubling. `fil` is written while PERF is held.
  - **Live erase:**
    - knob: the target joins the erase bitmap;
    - SEQ hold: the active track's triggers and specials, or the FX sequence in FX mode;
    - TRACK hold: the whole track.
    - FX-sequence erase fans out to linked Scenes.
  - **Prerequisite behaviour changes:**
    - **§5.8 step reset rule:** Instrument automation resets once per step, at its first trigger. A per-voice pending-reset mask carries the reset. Deferred steps queue their automation at fire time. Rolls honour shuffle and micro-timing, and run their own length (F-R).
    - **R12:** a menu edit beats Instrument automation until the voice's next trigger (`seq_menuOverride`). This amends S075 F3. Per-target Scene clears were added.
    - **R13:** Effect parameters resolve menuHold > FX lock > track overlay > menu. The step markers and owner state are removed, and the FX Morph lane holds for one step only. Realign also realigns the FX sequence.
    - **Step roll table:** now 96 PPQ, `off 1/8 8tr 16 16t 32 32t 64 64t 128`. Rolls were 4× fast; `48` was dropped. `PAR_ROLL` is retired.
    - **Overlay fixes (R19).**
  - **Reviews:** P1 must-fix 1–13 and should-fix 14–28 were fixed in P1B. The P1B review (must-fix 1–5, minor 6–14) plus items 15/16 were fixed in P1C. P1C review C-1 was fixed with `liveRec_syncRing()`. Shuffle was removed from placement (user). Hardware fix 1 underlines recorded automation.
- **P2 linear automation ramps (D1–D12):**
  - Per-track Pattern setting `asm` (`Automtn`, STEP cell 7, PAT4 track-header byte 5, version 2 kept; `tools/convert_pattern_autosmooth.py`).
  - Instrument parameters with numeric dtypes ramp linearly between two consecutively played steps that both hold the parameter.
  - TIM3 predicts B (rnd never ramps; B's condition must be predictable).
  - Up to 64 ramps (`seq_ramps`, 10 B each) are written by `seq_rampService()` every third DSP block, only when the value changes (D11).
  - Ramps end at the next played step. A trigger restore skips ramped parameters. Nothing ramps across a loop wrap.
  - **D12 follow-up:** live record writes a parameter's **first change** in a step at once (`LIVEREC_AUTOMATION_FIRST_CHANGE` 1 in `config.h`; 0 = the P1 value at step end).
- **P3 loop while record (L-2, Q1–Q6, FQ1–FQ7):**
  - The looper lockout is removed: REC, OVERDUB and erase run while looping.
  - The loop holds while any SELECT, VOICE or BAR is held. While looping, VOICE is looper-only, and a press with no SELECT held adds its track.
  - A held overlay roll ends at engage and becomes a TRACK hold.
  - Ring jump entries are pushed at mid-step wraps and resumes. Each step ends with its own fired bit (FQ4 fixed the P1 off-by-one).
  - Loop-aware placement (`seq_placeLoopImage()`) was verified with 0 mismatches against a TIM3 simulation.
  - PERF Morph cells `1VM`..`6VM` and `fxm` are recorded.
  - **G-1 (+7 B):** the master morph `mrp` is never recorded. Individual Morph edits are captured in `liveRec_morphValue[7]`, so a global change cannot leak into a pending write.
- **P4 VOICE bar pulse:**
  - In VOICE mode the SELECT LED of the active track's new bar pulses once. There is no pulse for a single-bar track, `rnd`, or a return to the same bar (`led_updateVoiceBarPulse()`, 2 B).
  - Pulse and flash expiry are now wrap-safe (`led_timeReached()`). This fixes pulses lost near the 16-bit `time_sysTick` wrap.
- **Hardware:** mostly untested.
  - P1 "Hardware fix 1" came from use on the device.
  - Untested: the P1B F6, P1C C5, P2 Phase E (including the 64-ramp CPU measurement), P3-C rows 1–15, P4 rows 1–10 and G-1 checks 1–4.
  - Open: P3 A-1, P4 B-1/B-2, and the stale previous step when REC is armed while running. P1 item 29 (FX realign on Scene changes with `pcr` off) was decided at the close-out: correct as implemented.

- **Find here**: [081_SESSION_HANDOFF_LOG.md](081_SESSION_HANDOFF_LOG.md),
  `PATTERN_DYNAMIC_STACK.md` (§6.1 step reset rule, §6.2a R12, §6.2b ramps,
  §6.7 live record, §6.5 looping while recording, §12 service ops/target
  override/stage `W`), `EFFECTS_BUS_REFERENCE.md` (§6/§10/§11 R13),
  `MODULE_INTERCHANGE_SPEC.md` (LiveRecord, Sequencer live-record and ramp
  services, PERF surface, LED bar pulse), `STORAGE_SRAM_MANIFEST.md`,
  `FILESYSTEM_SPEC.md` (PAT4 byte 5, `quantisation` 5), `MEMORY.md`.

### 082 — Load/Save Cleanup: Bank Replace/Merge, Instrument `chg`, Name Editing, Background Bank Load (Scene 17), Audio During Load, Work While Loading (2026-10-16/20)

Session 082 ran on `dev-ph6-midi` from the S081 code commit (`2a0fd86`; S081 was closed out afterwards, see the 081 entry) through the planning commits `8206a73`, `8b1b647`, `45846b7`, the P0–P2 code commit `b25ffbe` and the P3 code commit `8a83df0`. The final DEV link is `text=598,120`, `data=420`, `bss=430,928` (payload 598,540 B of 753,664 B, **headroom 155,124 B**). The S083 MIDI plan was written first; the background Bank load it needs grew into this session. There were four parts (P0–P3), each a plan, an implementation schedule, an implementation and an assessment:

- **P0 Load/Save menu cleanup (S1–S25):**
  - **Bank pages:**
    - Bank Load/Save take explicit **act/empty masks**: Replace (the default) acts on all 16 Scenes, Merge (COPY tap) only on selected Scenes with pattern content;
    - COPY hold peeks at the other view (200 ms threshold);
    - labels `ok`/`mr`/`OW`/`MR`;
    - SEQ LEDs show pattern content from a new Bank child **content probe** (PAT4 address-array scan).
  - **Load semantics:**
    - shared empty-Scene primitive;
    - Bank Save deletes empty-mask children;
    - present mask **assigned**, not OR-ed;
    - Merge Save reads the slot's old `bankset.bcg`;
    - edit masks mutually exclusive after partial operations;
    - new HCNAMES Scene-row tokens `bNNN`/`x`.
  - **The active and viewed Scene never change** because of a load or save; the manifest `active_scene` is boot-only. This closes the "Bank Load switches the playing Scene" bug.
  - **Instrument Load `chg` row** for a type change.
  - **Name editing:** Load/Save pots repaint through the coalesced 20 ms knob path; BAR2 moves without blanking.
  - **First-boot freeze review (F1–F9 fixed):**
    - Scene 17 is built only when needed;
    - Load/Save pots obey the storage gate;
    - busy-owner restore;
    - preview probe EOF/stall observer `BkPv`;
    - nested Instrument retry dispatch;
    - explicit Merge flag;
    - HCNAMES register reset only after a request is accepted.
  - **Still open:** F5, the Scene 2 Case-3 invalidation; `h`/`Q` 0x08 instrumentation was added for it.
- **P1 background Bank load and Scene 17 (D1–D39):**
  - **Scene 17** (`scene_background`, `pat_background_region`) is an exact copy of what plays (per-track aware, T1→T7 fit), switched to seamlessly; a rebuild in place moves only affected tracks (D30/D31).
  - **Scene-index audit:** every index-16 site has a rule; edit fan-out to 17 is 17 only (32-bit masks).
  - **Names:** a 90 B name capture (`fs_background_name`) lets a Scene, Kit, Instrument or Pattern be saved from 17. Nothing loads into 17; every load targets the home Scene.
  - **Origin and MIDI:** the MIDI-origin entry closes everything. A MIDI Bank request is deferred while anything is busy and dropped during a load. While a load runs, MIDI other than realtime, notes and CC (CC0/CC32 excluded) is dropped. The result byte gives CC0 TX its answer.
  - **AutoSave** is aborted at once through an allow-list of callback-free phases.
  - **Panel:** input is dropped during a load (R7); waits are bounded to 20 s.
  - **Assessment A1–A8 fixed**, including the identity-block ownership fix A3, which can otherwise empty the home Scene at boot.
  - **Bank slot scrolling fix:** the preview never holds `menu_storageBusy`, is cancellable, and the Bank name is captured at request. This became a binding policy in `MEMORY.md`.
- **P2 audio during a background load** (hardware report: volume jump, slow load, end glitch):
  - `effects_rebindSourceScene()`: the Effect's cached Scene index follows playback onto 17;
  - whole-Scene AutoSave marks became one contiguous mask range with one `L` witness;
  - `filesystem_tickUncounted()` idle-time servicing (200 µs while both render slots are full).

  The user confirmed on hardware that this works.
- **P3 work while a background load runs (W1–W5, D40–D53):**
  - **Unlock:** from phase 5 of a Scene 17 or running direct load, the panel is free; Load/Save shows a frozen Bank screen with live 1-based `NN.` and PERF-style SEQ LEDs, and `LED_MODE4` fast-blinks elsewhere (second fast-blink slot).
  - **Availability:** BankData's `bank_load_unavailable_mask` drives availability; a progressive Bank Load sets each child's present bit as it lands, merges edit masks before the first child, and strips only failed children at the end.
  - **Scene changes:** manual Scene changes go to available Scenes only; chains are suspended during any load.
  - **Copy/clear** is allowed: jobs on pending Scenes drop with `LOAD_PENDING`, and name publication waits for the command to end.
  - **Completion:** off-page completion is quiet, with no double activation.
  - **Assessment:** the implementation conforms; A1 (queued action parts on a dropped target) and A2 (frozen-screen blink loss) remain low-severity open items.
- **RAM:**
  - Scene 17 1,658 B;
  - P0 16 B;
  - P1 93 B (91 BSS + 2 `.data`);
  - P3 4 B;
  - DEV-only diagnostics.
- **Hardware:**
  - P0 first boot: a freeze, not reproduced;
  - P1 report led to P2;
  - P2 confirmed working by the user;
  - P0/P1 matrices and all of P3 are untested.

- **Find here**: [082_SESSION_HANDOFF_LOG.md](082_SESSION_HANDOFF_LOG.md),
  `FILESYSTEM_SPEC.md` (Bank Load/Save, preview probe, HCNAMES tokens,
  background/progressive load), `MODULE_INTERCHANGE_SPEC.md` (S082 APIs,
  Load/Save UI, background Bank load), `BANK_PRESET_ARCHITECTURE.md`
  (availability, edit masks, `active_scene`), `AUTOSAVE.md`,
  `COPYCLEAR_UTILITIES.md`, `PATTERN_DYNAMIC_STACK.md`, `DEV_MODES.md`,
  `MIDI_SPEC.md`, `STORAGE_SRAM_MANIFEST.md`.

### 083 — MIDI Implementation: `Core/MIDI/` Rebuild, Note Map, NRPN/Learn, Transport, Transmit; Track `ch`/`nte` `off`, `midilrn.cfg`, CC2 = BAR Overlay, `pv<`/`pv>` (2026-10-21/22)

Session 083 ran on `dev-ph6-midi`: planning commit `f9aaeec`, the implementation commit `d007027`, and `bbea23f` (assessment fixes, all follow-ups and the first close-out drafts); the final close-out document edits followed. The final DEV link is `text=608,744`, `data=424`, `bss=430,112` (payload 608,848 B of 753,664 B, **headroom 144,816 B**). The work was the S082-planned MIDI rework (`SCOPING_TARGETS.md` Phase 6 §6.1, A20): plan revision 5 (Q1–Q13), a full code schedule, implementation in phases A–H, an assessment with fixes, and three rounds of hardware follow-ups.

- **Rebuild (Q7):** `Core/MIDI/` was replaced by single-role modules:
  - `MidiDefs.h`, `MidiBuffer`, `MidiDin`, `MidiIn`, `MidiTransport`;
  - `MidiNoteMap` (stateless, host-tested in `tools/midi_test/`);
  - `MidiNotes`, `MidiControl`, `MidiLearn`, `MidiProgram`, `MidiOut`, `MidiPitch.h`;
  - `MidiVoiceControl` kept.

  `MidiParser`, `FIFO`, `Uart`, `MidiRealtime`, `MidiMessages.h` and `MidiNoteNumbers.h` were deleted, and `valueShaper.h` moved to `Core/DSPAudio/`.
- **Receive:**
  - consume-then-route, with the new MRT list `off UtD DtD DtU bth DtA AtD all`; the S082 Bank-load drop filter is kept;
  - SPP and Song Select are framed, and USB packets use the correct CIN;
  - the USB ring is 128 × 6 B and drops the newest message when full;
  - G can be `off`.
- **Notes:**
  - N1–N5 note map: a stripe on G, splits on other channels, assigned ranges, root = default pitch 63;
  - TX goes through the inverse map only inside the track's own range (Q4);
  - per-track overlay executor shared by panel and MIDI (Q5, rolls run together);
  - arrival stamps place MIDI hits in LiveRecord (Q6).
- **Control:**
  - **A MIDI write is a menu edit (Q1):** one commit (`menu_commitTargetEdit()`) with R12/R13, Scene-target clears, edit-mask fan-out, recording and an LCD repaint by target ID;
  - NRPN = the 9-bit target ID;
  - CC1 is global Morph on G (never recorded) and per-voice Morph on a voice channel;
  - **MIDI Learn:** 128 type-tagged rows; SHIFT+PLAY+REC, `LRN`/`FUL`.
- **PC/CC0/transport:**
  - PC 0..15 on G is a whole-Scene change; PC on a voice channel moves that channel's tracks;
  - CC0 requests the S082 background Bank load;
  - the S082 A1 queued-action fix (Q2);
  - Continue resumes, SPP applies while stopped, and both are gated by `snc` (Q11).
- **Transmit:** per-track note-off record; parameter TX as the learned CC, else NRPN, coalesced and throttled; no echo of MIDI-originated changes (Q9).
- **Assessment fixes F-1..F-7:** Continue no longer replays a tick; note record under PRIMASK; 7-bit TX mask; Learn cancelled by CC0 on Load/Save; stamp read order; the HiHat pair moves together.
- **Follow-ups (hardware):**
  - **Track `ch`/`nte`:** `ch` gains `off` (stored 17); `nte` gains `off` (stored 128); `def` became `on`; `asm` became `rmp` (Automtn, Ramp).
  - **Learn persistence:** a formatter length bug lost every row. Rows now live in `midilrn.cfg`, safely rewritten after every Learn, with a boot `.tmp` recovery and trace stage `m`.
  - **Global Morph** sets FX Morph (not recorded).
  - **SHIFT+REC:** page 2 is `pv< pv> qnt rtk`; `pv<`/`pv>` set the overlay roll velocity rhythm (`settings.cfg` `lines=26`).
  - **CC2 on G** sets the PERF BAR overlay itself (state and LEDs; last action wins).
  - **Decoder:** op-list drift fixed.
- **RAM:**
  - net about −800 B (the old USB ring was 2,048 B);
  - new: Learn 518 B, overlay table 56 B, NRPN 48 B, DIN stamps 128 B, TX 22 B, `midilrn.cfg` flag 1 B;
  - CC2 state retired.
- **Hardware:** the user tested the P1 build ("seems ok", which led to the follow-ups) and the final build ("hardware checks out").

- **Find here**: [083_SESSION_HANDOFF_LOG.md](083_SESSION_HANDOFF_LOG.md),
  `MIDI_SPEC.md` (complete use and code reference), `MODULE_INTERCHANGE_SPEC.md`
  (Core/MIDI modules, overlay entry points, SHIFT+REC page), `FILESYSTEM_SPEC.md`
  (`settings.cfg`, `midilrn.cfg`, `sceneset.scg` rows 4/5), `PATTERN_DYNAMIC_STACK.md`,
  `BANK_PRESET_ARCHITECTURE.md`, `DEV_MODES.md` (stage `m`),
  `STORAGE_SRAM_MANIFEST.md`, `MEMORY.md`.

### 084 — Roll Fix-up: Time-Window Roll Engine, Master-Tick PERF/MIDI Overlay Rolls, One Roll List, Per-Track Recorded Spans, External Clock Interpolation; LXR1/LXR-02 Import Tools Closed (2026-10-22..26)

Session 084 ran in two attempts. The first (2026-10-24..26, `dev-ph6-midi`) implemented the roll fix-up and then the S084 voice expansions (P1–P5) on one tree; that tree went over the voice CPU budget and froze on hardware, so it was rolled back whole (spike commit `26fb7c3`, kept next to the repository as `../Helicase-dev-ph7-spike/`, reference only; `S084_POST-MORTEM.md` there). The roll fix-up was re-implemented alone on `dev-ph7-voice_expansion` from `91265e9c` (pre-implementation commit, code = `59406a4`); the implementation is uncommitted at close. Final DEV link `text=609,288`, `data=424`, `bss=430,200` (payload 609,712 B of 753,664 B, **headroom 143,952 B**; `bss` +88 B vs S083, approved +87 B plus alignment). Not hardware-tested.

- **Problem (user):** the PERF roll list did not match the STEP list; a recorded roll did not play back at the played rate; roll rate must follow the master clock, not the track's step scale.
- **Findings F1–F8:** PERF had 6 of 9 rates (F1); a carried roll step lost its boundary hit and started a roll period late, so recorded rolls fell to about one hit per step (F2, root cause); a recorded roll's end step restarted the roll (F3); overlay rolls ran on a 1 ms foreground timer from `PAR_BPM` (2–7 % fast, no external sync) (F4); LiveRecord had one roll slot for 7 concurrent tracks (F5); slow rolls were recorded hit by hit and lost their rate under `qnt` (F6); `pv` rhythm not recorded (F7); a take boundary left the recorded roll open (F8).
- **P1 step engine:** a roll's length is a master-tick window (`seq_rollWindow[7]`, interval × fill from the step's or deferred fire); a carry fires no hit and keeps phase; fill-100 rolls park at the window end; carry needs the same rate and rhythm and is refused after a fill < 100 step (user Q4); duck arrays folded into the window; `seq_rollClearTrack()`.
- **P2 live engine:** PERF/MIDI overlay rolls and flam mains fire in TIM3 (`seq_live*`, `seq_processLiveTicks()` first in the scheduler tick, before the running gate); per-track mailbox drained by `buttonHandler_overlayDrain()` with TIM2 age; `bh_overlay[7]` 8 → 4 B; ms timers retired.
- **P3:** PERF `pb<`/`pb>` = 15 types: `vmx v10 v64 v32 flm fls` + the nine STEP rates (index = type − 5); no migration (user Q2).
- **P4 recording:** every held roll is a per-track span at any rate (user Q7, `liveRec_roll[7]`); the `pv` rhythm is stored in `rtm` (Q8); a take boundary ends rolls with no end write.
- **Assessment fixes:** A1 external clock ticks interpolated between edges (`seq_extClockTicks()`, `seq_extTicksOwed`); A2 slow-roll early release keeps spans covered; A3 drain before an overlay switch; B1 reconfigure drains before judging a held entry (no unreleasable MIDI roll); doc nits A4/B2.
- **Checks:** host check H1 (real roll functions, old vs new) reproduces F2 on the base and passes on the new code; hardware V1–V7 carried.
- **Import tools (host only, logged here):** `tools/lxr1_converters/` (LXR1 `.snd`/`.pat`/`.all`/`.prf`, 2026-10-22, `efea1bf`) and `tools/lxr2_converters/` (LXR-02 kits, patterns, projects, songs, 2026-10-23, `59406a4`).

- **Find here**: [084_SESSION_HANDOFF_LOG.md](084_SESSION_HANDOFF_LOG.md),
  `PATTERN_DYNAMIC_STACK.md` (§6 roll engine, live engine, external clock,
  §6.7.4 roll recording), `MODULE_INTERCHANGE_SPEC.md` (PERF overlay
  engine, `seq_live*`, LiveRecord rows), `MIDI_SPEC.md` (overlay types,
  clock, buttonHandler integration), `FILESYSTEM_SPEC.md` (`perf_btn_*`,
  import tools), `STORAGE_SRAM_MANIFEST.md`, `BANK_PRESET_ARCHITECTURE.md`,
  `tools/lxr1_converters/LXR1_CONVERTERS.md`,
  `tools/lxr2_converters/LXR2_CONVERTERS.md`, `MEMORY.md`.

### 085 — Drum Osc2 Mod Modes `snc` (Hard Sync) and `rng` (Ring) Under a No-CPU-Increase Rule; Mod Envelope and `rng` Depth Ramp; S086 Type-Expansion Plan (2026-10-27)

Session 085 restarted the oscillator work after a second failed attempt. The first S085 tree (the full cherry-pick of oscillator types, run modes and the render pool from the S084 spike) drove the device to 100 % CPU with `pwm` on every instrument and was rolled back. It is kept at `Helicase-dev-ph7-voice-pwm-spike/` in the repository root (`4ad2f850`, post-mortems `ef7d5445`), reference only; the original spike `Helicase-dev-ph7-spike/` (`26fb7c3`) also moved into the root.

S085 P1 then added only the Drum `mod` values `snc` and `rng`, under the user rule **"absolutely no increase in CPU cycles overall"**. Commits: planning `1ea234ea`, pre-implementation `b450d76a`, implementation `8812bffd`. The mod-envelope and ramp follow-ups and the close-out documents are uncommitted. Final DEV link `text=613,536`, `data=424`, `bss=430,296`; payload 613,960 B (**headroom 139,704 B**); ITCM 7,792 / 16,384 B. P1 passed on hardware; the ramp re-test was not reported before the close.

- **Gate (Q1 (a)):** the dearest setting of a voice in any mode ≤ today's dearest Drum `fm` (user samples: ≈ 90 standalone, ≈ 92 linked). Per-same-wave comparisons are reported only. Measured by `fpseq` (standalone and linked) plus the device `cpu` widget; no cycle probe (Q2).
- **`osc2_mod_type` (`mixOscs` → `modMode`):** 0 `fm`, 1 `mix`, 2 `snc`, 3 `rng`; any other byte plays `fm`. `fm`/`mix` keep their calls and compiled loops (`elf_osc_check`: 0 changed).
- **`snc`:**
  - The FM-page oscillator is not rendered. A dedicated `DrumVoice.syncClock` (D2; not `modOsc.phase`, to avoid a one-shot-sample over-read) runs at the FM-page frequency (`osc_syncClockInc()`, `<< 5` for crash and user samples: they act as noise).
  - A per-block reset list (`osc_buildSyncList()`, `OSC_SYNC_NONE`) drives sync copies of the Sin/Tri/Saw/Rec/Crash loops. Noise and user samples render unsynced.
  - The reset lands on i + 1 at overshoot × ratio (Q4), pulled by the depth (Q10, Q30); only the slave is heard.
- **`rng`:** carrier × (1 − d) + carrier × modulator × d, folded into per-waveform carrier copies (D1; a separate pass was measured at 7.5–9 and failed the gate). Every waveform supported.
- **Follow-ups:**
  - `snc`/`rng` depth d = amt² × env (`Drum_modEnvDepth()`, the `fm` response, D9);
  - the `rng` depth ramped per sample (`ringDepthQ15`) and snapped after a trigger (`ringSnap`) after the user heard crunch (D10). Dearest `rng` ≈ 90–91 vs `fm` ≈ 92 linked (narrowest margin).
- **Implementation deviations:** new ITCM code in `.itcm.s085` (D7); `osc_renderPlainWave()` and `noinline` dispatchers to keep the baseline LTO clones (D8).
- **Tooling:** `snapshot85.sh`/`frozen85/`, `elf_symdump.py` (`elf_osc_baseline/check`), `test_osc_mod.c` (R1–R3, S1–S7, M1, with break proofs), `oscmod_identity`, `armcheck-oscmod`.
- **Menu:** `mixFmNames` (`fm mix snc rng`) via `menu_getMixFmName()`; clamp and automation max 3; MIDI 3–127 → `rng`.
- **RAM:** `DrumVoice` 588 → 596 B (`runtime_slots` +96 B); stack +128 B in `snc`; ITCM +3,624 B. Approved (plan r3).
- **Decisions:**
  - the trigger is unchanged (Drum `modOsc` never resets, Q6b);
  - crash as master = noise; crash slave syncs;
  - plan §12 (future sample/wavetable sync: the optimizer-flagged zero-crossing bitmap; otherwise one-shot = noise, loop resets at the loop, wavetable at the frame wrap).
- **S086 plan written:** `S086_P1_OSC_TYPE_EXPANSION.md` (stock waves, samples, wavetables, optimizer, then `pwm`; `pos` = `Oscilltr Position` as the fourth cell of the oscillator screen; `typ` on screen 2).

- **Find here**: [085_SESSION_HANDOFF_LOG.md](085_SESSION_HANDOFF_LOG.md),
  `INSTRUMENTS_DSP_REFERENCE.md` (§5.1 Drum mod modes, §6.1 sync/ring
  oscillator support, §8 costs, §9.3 adding an oscillator mode or type,
  §10 pitfalls), `CPU_USE_DSP_AUDIT.md` (items 36–39),
  `STORAGE_SRAM_MANIFEST.md`, `MIDI_SPEC.md` §5.5, `FILESYSTEM_SPEC.md`
  (`osc2_mod_type`), `tools/dsp_test/DSP_TEST.md`,
  `S086_P1_OSC_TYPE_EXPANSION.md`, `MEMORY.md`.

### 086 — Stock Table Waves `Re3`/`Sw3`; Continuous Oscillator `pos` (Phase Offset, Cym Sample Position); Mixer Hot-Loop Gate; S087 Sample/Wavetable Plan (2026-10-27/28)

Session 086 began stage S1 of the S086 oscillator type-expansion plan, on `dev-ph7-voice_expansion`, under the S085 "no CPU increase" rule. Commits: `703941cb` (P2 + P3 plans), `e67879e2` (P3/P4 implementation); the assessment fixes and close-out documents are uncommitted. Final DEV link `text=658,872`, `data=424`, `bss=430,296`; payload 659,296 B (**headroom 94,368 B**); ITCM 8,512 / 16,384 B. Everything passed on hardware (2026-10-28).

- **P2, stock waves:**
  - A first attempt generated the S084 spike's five 303/analog waves at **Load:[Samples]** into sample flash. The user rejected it: not the same mechanism as Tri/Saw/Rec. It was reverted.
  - **Redone as `const int16_t [11][1024]` program-flash tables**, played by the existing table loops. **Only `Re3` (`SQ3`) and `Sw3` (`SW3`)**, `wav` 6–7, +45,056 B; `ReA`/`TrA`/`SwA` deferred.
  - **Generator:** `tools/gen_stock_tables.py` turns the spike's harmonic CSV into the tables, with a band limit **measured from `sawTable`**. Only the saw matched; Rec/Tri use a looser taper. Plot tools copied to `tools/plots/`.
  - **Dispatch:** `osc_stockTables[]` with one variable-pointer case per dispatcher.
  - **Fixes and moves:** `osc_syncClockInc()` no longer treats the stock waves as sample clocks. `OSC_SAMPLE_START` 6 → 8: user samples moved, no migration.
  - **Cost:** the same loops (24 / 35 / sync / ring); ITCM +720 B.
- **P3/P4, `pos` (`osc1_position`, `Oscilltr Position`):**
  - **Placement:** cell 4 of the first oscillator screen on all four instruments; Snare becomes `coa fin wav pos` / `noi mix`.
  - **Behaviour:** continuous, `pos`/128 of a cycle.
    - **At the hit:** start phase + `pos << 25`.
    - **While playing:** each change is spread over one 32-sample block by bending `phaseInc` (`osc_positionBendApply/Restore`). The circular difference makes 127 → 0 one step; the cap constant is off. Drum `snc` consumes the change without bending.
  - **Storage:** `OscInfo.position`/`positionApplied`/`positionBendStep` in existing padding (no RAM).
  - **`Cym` (P4):** the crash sample is one full 2³² phase, so `pos`/128 is a sample position. A 32,769th guard byte was added.
  - **Not affected:** noise and v1 samples.
- **Assessment findings, fixed:**
  - **F1:** a local variable live across the renders LTO inlines into `mixer_calcNextSampleBlock()` added reloads to two inlined per-sample loops. Fixed by keeping the step in `OscInfo`; new gate `elf86_mixer_check` (`elf_hotloops.py`).
  - **F3:** the host test now compiles the header's constants.
  - **F2:** the host test was strengthened (P1–P8).
- **Tooling:** `snapshot86.sh`/`frozen86/`, `elf_loopdump.py`, `elf_hotloops.py`, `test_osc_stock.c`, `test_osc_pos.c`, `extract.py --object` for declarators; targets `stock_tables osc_stock osc_pos osc86_identity engine86_identity elf86_*`.
- **Next:** `S087_P0_OSC_TYPE_SAMPLES_WAVETABLES.md`: the step-automation order fix, the `typ` rows, catalogue v2, `smp`/`slp` with `pos` decisions D1–D10, `wtb`.

- **Find here**: [086_SESSION_HANDOFF_LOG.md](086_SESSION_HANDOFF_LOG.md),
  `INSTRUMENTS_DSP_REFERENCE.md` (§5 engines, §6.1 oscillator: stock waves
  and `pos`, §8 costs, §9.3, §10 pitfalls, §11), `CPU_USE_DSP_AUDIT.md`
  (items 41–44), `STORAGE_SRAM_MANIFEST.md`, `FILESYSTEM_SPEC.md`
  (`osc1_position`, descriptor counts, `wav` values), `MIDI_SPEC.md` §5.5,
  `OSC_INTERP_AUDIT.md`, `tools/dsp_test/DSP_TEST.md`,
  `tools/plots/README.md`, `S087_P0_OSC_TYPE_SAMPLES_WAVETABLES.md`,
  `MEMORY.md`.

### 087 — Oscillator Type System (`typ`), Sample Flash Catalogue v2, Q20.12 Sample and Wavetable Readers, Step-Automation Order Fix, Modulator Sample/Wavetable Entries, One-Shot Mod Oscillators, Transient Click Samples, Display Corrections, MEMORY.md Refactor (2026-10-28/29)

Session 087 implemented the full oscillator type expansion on `dev-ph7-voice_expansion` (base `0e2d61dd`, `f3805478` after P0+P1, uncommitted P2+P3). Five stages (A–E) plus three follow-up passes (P1–P3). Final DEV link `text=670,628`, `data=420`, `bss=412,392`; payload 670,628 B (**headroom 83,036 B**); ITCM 12,640 / 16,384 B; DTCM statics 4,344 B; FX arena margin 3,840 B. P2 hardware checks pending at session close.

- **Stage A (D6), step-automation order:**
  - A step's own automation now lands before its trigger fires. New order: pop triggers under PRIMASK + mark automation queue → prepare (deferred Scene apply, restore) → `seq_drainPendingAutomationTo(limit)` → fire triggers. `seq_drainPendingAutomation()` renamed to `seq_drainPendingAutomationTo(uint8_t limit)` with a drain cursor (`seq_pending_automation_done`). `voiceControl_processPending()` split into `voiceControl_prepareTrigger()` / `voiceControl_fireTrigger()` with a batch pop under one PRIMASK section.
  - Host tests: `stepauto_order` (5 laws + break proof) and `drain_cursor` (4 laws + break proof).
  - RAM: +1 B SRAM1 (drain cursor, R-A1); +128 B stack (trigger batch, R-A2).

- **Stage B, the `osc1_type` row:**
  - New `osc1_type` parameter per instrument (descriptor index 40; Snare 39). Values `wav`/`smp`/`slp`/`wtb` (0–3). Selector row: not morphable, stored single-ended, applied before the Morph image (`INSTRUMENT_PARAM_FLAG_SELECTOR` 0x08). `DTYPE_MENU` with free id 4 (`MENU_OSC_TYPE`) to avoid ramp eligibility.
  - Step-automatable with no ramp and one value per step. `osc_setType()` clears the `wav` interpolation slot stamp when the type changes. The formatter reads the stored `typ` from the same image as the cell value.
  - `OscInfo.oscType` at byte 34 (existing padding); `OscInfo.interpStamp` at byte 35 (existing padding). No RAM increase.
  - Host test: `osc_type` (2 laws + 2 break proofs).

- **Stage C, sample flash catalogue v2 + installer:**
  - 8 KB at `0x081FE000`. 32 B header (`magic "LXC2"` programmed last). 128 × 28 B sample entries (`loop_start`, `loop_end`, `gain_code`, `flags` bit 0 = loop). 128 × 20 B wavetable entries (`frame_len`, `frame_count`, `bits`, `flags`).
  - Items from `0x080C0000` upward (stock-wave flash block not needed: S086 moved them to program flash).
  - Install walker: `samples/` and `wavetables/` folders, natural order (`storage_naturalCompare()`), depth limit 3. Wavetables: each folder is one table (any frame length, at most 128 frames). Gain code per sample: 2^(code/24), peak within 0.25 dB of full scale. One unreadable file skips the item, not the install.
  - P1 fix: header programmed only by `sampleInstall_commit()` (magic last); abort never rewinds cursor onto programmed flash; 128-frame cap keeps advancing; third folder level no longer writes out of bounds.
  - Boot notice: `Samples invalid` / `reload samples` when v1 detected.
  - RAM: −13,441 B (`sample_manifest[120]` + count); −5,040 B (caches); +560 B (installer walker state). Net ≈ −18 KB.
  - Host tests: `catalogue` (flash-accurate stub, F1/F2 laws), `wav_install`, `natural_order`, `sampleoptimize`.

- **Stage D, `smp`/`slp` readers + `pos` on samples:**
  - Q20.12 phase (`OSC_SAMPLE_PHASE_SHIFT` 12), ≤ 2²⁰ points per sample. Eight loops: smp/slp × {plain, FM, sync, ring}. Separate copies per type × use (rule 2). All in `.itcm.s087`, `noinline, noclone`.
  - Install-time zero padding (2 frames after every sample) removes the played-out select. Fixed loop region (`smpl` points or whole sample). Per-block step conversion for backward glides (`osc_slpBlockInc()`).
  - `pos` on samples: linear difference (D3), one-shot edges clamped at 0 / past end = ended (D4), time-based 4× speed cap (D5), fixed loop region (D2), re-anchor on type change (D7). Sync reset target = `pos` start point (D9).
  - Modulator `wav` list expansion (A21/A22): stock waves 0–7, then `s01…sNN` (one-shot), `l01…lNN` (looped), `w01…wNN` (wavetable first frame). 127-entry limit. Modulators get no `typ` or `pos` rows.
  - v1 sample loops and dormant `wav` interpolation (`osc_interp_a/b`, `osc_syncWaveform()`, v1 cache, four dispatcher entries) removed.
  - P1 fixes: backward `slp` glide, `slp` FM absolute read, modulator `w` increment law, wavetable blend fractional frames (`osc_wtbPlanBlock()`/`osc_wtbFramePos()`), 8-bit wavetable rebind, per-step sample change bind, slot stamp collision (1..255 never 0), type-change stamp release, loop sync builder after master kind change, `slp` sync reset target past `smpl` loop end, modulator `wav` clamp past list end, ring-law depth add timing.
  - RAM: −128 B DTCM (`osc_interp_a/b` R-D1 released).
  - CPU: all section worst cases stay below their frozen ceilings. Drum `fm` with `slp` on both oscillators: 77 against 92. Cymbal/HiHat: 104 against 131. Per-slot blend cost +10..+13 over one frame, against ≈ +66 today.

- **Stage E, `wtb` reader:**
  - Any frame length (UMULL indexing, A16). One-frame base loop. Frame blending through two interpolation slots (sticky claims, stamps 1..255 never 0). `osc_wtbPlanBlock()` splits at frame crossings. Power-of-two not required.
  - `pos` = frame position, read every block. Without a slot: nearest frame. Four blend copies (plain/FM/ring/sync).
  - RAM: +2 B (`modNode_interpReserved`, `modNode_interpLastStamp`; R-E1).

- **P2, display and naming corrections:**
  - `wav` cell now shows `sNN`/`lNN`/`wNN` under typed oscillators (was showing stock names `sin`, `tri`, …). Compact cells and value overlays route `MENU_WAVEFORM` through `menu_formatWaveValue3()` built on `menu_formatWaveCell()`.
  - Modulator list shows `s01 l01 w01` (was `s01 s02 s03`). 16-bit list arithmetic to avoid uint8 wrap at 128 samples.
  - NUL write past 8-char buffer in the automation formatter: the catalogue getters write a terminating NUL at byte 8; the helper now owns a 9-byte local and copies 8 characters out.
  - Name rule changed to first 4 + last 4 for names over 8 chars (`storage_displayNameFromLfn()`). Takes effect on next Sample upload.
  - Sample level investigation (P2-5): no attenuation found; the peak is within 0.25 dB of full scale. Louder playback would need a new rule (RMS normalisation or a level row).
  - Build: Flash 670,628 (headroom 83,036).

- **P3, one-shot sample mod oscillators + transient click samples:**
  - `osc_modulatorTrigger()` in `Oscillator.c/.h`: restarts the modulator's sample at its start on every hit when its `wav` selects an `s` entry. Binds the current selection first. Stock waves and `l`/`w` entries return immediately. Called from Drum and HiHat triggers.
  - Transient click sample list: Snp, Ofs, 12 built-in clicks, then one entry per installed sample (`s01`, `s02`, …). One-shots only. New sample loop 20 instructions/sample; built-in click loop stays at 22.
  - `frq` = speed (1.0 = file rate). `vol` on top of install normalisation. Silent at end until next hit. After reinstall: stored value past installed samples → last sample; no samples → last built-in click with one silent block first.
  - CPU: no worst-case increase. One extra call per hit from Drum/HiHat (returns immediately for stock waves).

- **MEMORY.md refactor:**
  - Reduced from 2,773 to 525 lines. Session history deleted, specification content moved to reference documents, binding rules compressed, open items consolidated, agent mandates reviewed, stale volatile deleted.
  - Created `REPOSITORY_LAYOUT.md`. Updated `HARDWARE_MAP.md`, `EFFECTS_MIXER_DSP_REFERENCE.md`, `MODULE_INTERCHANGE_SPEC.md`.
  - Deleted `S070_WORKING_NOTES.md`, `S076_WORKING_NOTES.md`.

- **Find here**: [087_SESSION_HANDOFF_LOG.md](087_SESSION_HANDOFF_LOG.md),
  `INSTRUMENTS_DSP_REFERENCE.md` (oscillator types, sample/wavetable readers,
  costs, modulator wav list), `CPU_USE_DSP_AUDIT.md` (S087 items),
  `STORAGE_SRAM_MANIFEST.md` (catalogue v2, RAM changes),
  `FILESYSTEM_SPEC.md` (catalogue v2, installer, `osc1_type`, wav values),
  `MODULE_INTERCHANGE_SPEC.md` (stage A sequencer changes),
  `PATTERN_DYNAMIC_STACK.md` (automation order),
  `BANK_PRESET_ARCHITECTURE.md` (selector flag).

### 090 — Load/Save Speed-Up: RAM Snapshot, Mirror-Served Reads, Index Reuse, Type-Step Cancel, AutoSave Settle Stage, AutoSave Drop on Load/Save Entry, Defect Corrections (Save Names, Input Lock, Scene Save Freeze, Directory Tail Trim), Batch Ticking, Runtime Watchdog (2026-10-31/11-01)

Session 090 addressed Load/Save performance across five phases on `dev-ph7-voice_expansion` (base `7f8b5d07`, all uncommitted atop the S089 tree). The user reported blank file-name rows for many seconds after entering Load/Save while playing; the root cause was one 16-byte SD burst per main-loop pass (~460 passes/s while playing) combined with multi-second blocking operations (`.hctmp` temp file writes, `.hcnames` register reads, recovery drains, and per-row/per-entry-per-pass iteration). Each hardware test (SD_CARD_TEST_2 through SD_CARD_TEST_6) revealed the next layer. Final DEV link `text=690,120`, `data=420`, `bss=413,028`; image 690,556 B (**headroom 63,108 B**); ITCM/DTCM/FXBUF unchanged. Hardware test of the final P5 build pending at session close.

- **P1, speed-up (plan `S090_P1_LOAD_SAVE_SPEEDUP.md`, schedule `S090_P1_IMPLEMENTATION.md`):**
  - **S1 — Instrument kit snapshot (129 B, `pm_instrument_snapshot[]` in `presetManager.c`):** replaces the `.hctmp.<ext>` hidden file write+read cycle at Load/Save entry with a single `memcpy` from the live preset. The old temp file API (`presetManager_startInstrumentTemp/Load/Remove()`) and the `storageTypes.c` Morph helper projection removed.
  - **S2 — Mirror-served reads:** when the `hcnames_name_mirror` RAM mirror is VALID, `.hcnames` reads (Load/Save entry, `kit` row restore, copy/clear remap) return from memory in one tick. VALID means the mirror has been loaded or written since boot and no unfinished write is in progress. Invalid states: boot before the first read, a write interrupted by Load/Save drop, or a convergence cut at safe phases (70/77/72).
  - **S4 — Index reuse:** re-entering Load/Save on the same type skips the index read when `fs_list_cache_valid` and the type match. Any cache-invalidating operation (a Save, a scan, a type change) clears the flag.
  - **S5 — Type-step cancel:** changing the Load/Save type while an index read runs cancels the old read (phase 9). The encoder type row, cursor moves and clicks are admitted during reads; number turns on types that trigger loads (Kit/KitMrp Load, nested Instrument Load) are refused until complete.
  - User decisions U1–U21 (verbatim in the plan): no idle pump (U19, underrun risk), no index pool (U7), no boot index preload, page display unchanged (U18), shared caches not modified beyond what the speedup needs (U12).
  - RAM: +129 B snapshot + 1 B stale flag (all builds), +196 B stack during restore.

- **P2, AutoSave settle and drop (plan `S090_P2_LOAD_SAVE_ATS_DROP_PRE-BOOT_WORK.md`, schedule `S090_P2_IMPLEMENTATION.md`):**
  - **Change A — Boot settle stage (stage 13):** `filesystem_settleAutosaveBlocking()` runs before `audioCodec_init()`, synchronously draining all start-up AutoSave work (scalar convergence, Pattern convergence, `settings.cfg`, `/.hcnames` publish, trace flushes) at full CPU. Budget lifted to `FS_PREAUDIO_BATCH_BUDGET_US` = 500 µs. Bounds: 30 s no-progress, 120 s overall. A failed settle sets `autosave_boot_hold` (1 B), which blocks all three AutoSave schedulers until the first user-caused mutation.
  - **Change B — Load/Save drops AutoSave:** entering the Load/Save page fires the existing safe abort. The HCNAMES convergence is cut only at phases 70/77/72 (NOT 74 — a temp at 74 has 161 rows and would be promoted by boot). Restart 250 ms after exit, only if still needed.
  - `bank_revalidateVoiceEditMasks()` moved before the settle stage; `preset_startDrumsetApply()` stays after `audioCodec_init()`.
  - Trace stage `s` (START/END records, logging builds only). No LCD boot notice (D4).
  - RAM: +1 B (`autosave_boot_hold`, landed in alignment padding — `.bss` unchanged).

- **P3, defect correction (report `S090_P3_LOAD_SAVE_DEFECT_CORRECTION.md`):**
  - **D1 — Save-page names:** the index completion now copies the current slot's name into `preset_currentName` on Save:Scene/Bank/Pattern, as it already did for Kit Load.
  - **D2 — Input lock during index read:** clicks, cursor moves between type/number rows, and non-loading number turns are now admitted while an index read runs (P1 encoder gate loosened).
  - **D3 — Scene Save freeze:** root cause was 922 trailing deleted directory entries with no end marker in the SD card's root directory. Every FAT lookup that missed early read all 64 sectors at 16 bytes per main-loop pass. The HCNAMES update after a Scene Save took 8,296 polls (~18 s) instead of 1,187.
  - **C3 fix — Boot-time directory tail trim:** `asyncfatfs_trimDirectoryTail()` scans root, `/Scene`, `/Kit`, `/Bank`, `/Pattern`, `/Instrument` and every `/Instrument/` subdirectory at boot. It writes an end-of-directory marker after the last live entry when trailing deleted entries exceed a threshold. One-time repair; subsequent boots skip clean directories.
  - **C3-1 — Stall bound:** 50,000-poll stall detector for HCNAMES and Flush Finish operations (DEV builds; fires before the watchdog).
  - **C3-2 — Stall snapshot:** `filesystem_recordStallSnapshot(site)` records the open AsyncFATFS handle count (`afatfsStallSnapshot_t.open_files`), cache-slot pressure, SD state and wait time.

- **P4/P5, batch ticking and watchdog (analysis `S090_P4_STILL_NOT_FIXED.md`, implementation `S090_P5_IMPLEMENTATION.md`):**
  - **F1 — Batch ticking:** every row/line/directory-entry loop now iterates within a single tick: library index read (1,000 rows), instrument index read, list write after Save, HCNAMES read/write (161 rows), all text save files, and library scans. Each loop stops at the first SD wait, end-of-file, error, or when `filesystem_batchHasTime()` exceeds the budget. Budget: `FS_LOADSAVE_BATCH_BUDGET_US` = 15 µs while playing, `FS_PREAUDIO_BATCH_BUDGET_US` = 500 µs before audio.
  - **F2 — Full-queue Load/Save window:** `main_serviceBackgroundLoadIdle()` also runs while a Load/Save page is open or a command is active (`LOADSAVE_IDLE_FS_BUDGET_US` = 300 µs), reusing the S082 rules (only while both render slots are full; re-test before each step).
  - **F3 not built:** CPU widget at 99–100%, no free render time for extra SD polls.
  - **F4 — Runtime watchdog (every build):** `filesystem_loadSaveWatchdog()` in `filesystem_tick()`. Covers all Load/Save-chained operations (Flush Finish, both index writers, HCNAMES, all Saves, all scans). One-byte progress signature folding owner, phase, offsets, stream index, line index, cache count and SD block. Trip at `FS_LOADSAVE_WATCHDOG_MS` = 12 s (no signature change), timed in 64 ms units. On trip: 4× snapshot records (logging), close open files, set `fs_error_code` = `W` + prefix + phase hex (e.g. `WScnSc04`), `filesystem_finish(FS_STATUS_ERROR)`. RAM: 2 B (signature + mark).
  - **F5 — Trace stage `w`:** one record per facade owner change (logging builds). Transitions to/from uncounted operations (trace flush, AutoSave, Flush Finish) are not written — a defect in the first P5 build wrote `FLUSH_FINISH -> idle` transitions, which caused an infinite trace-flush loop that froze boot (SD_CARD_TEST_6, §9). Fixed by `filesystem_traceOwnerCounted()`: only transitions with a watchdog-covered owner on either side are recorded.
  - **Not covered by watchdog:** AutoSave drains, trace flushes, loads that apply runtime state, settings/MIDI Learn writes, boot work.
  - **Carried:** M1 (pot 1 Load/Save type list), C3-3 (Scene Save hang root-cause fix, awaiting watchdog error code from hardware).

- **Find here**: [090_SESSION_HANDOFF_LOG.md](090_SESSION_HANDOFF_LOG.md),
  `FILESYSTEM_SPEC.md` (batch ticking, mirror reads, index reuse, type-step cancel, watchdog, AutoSave settle/drop, directory trim, stall snapshot),
  `STORAGE_SRAM_MANIFEST.md` (S090 RAM entries),
  `MODULE_INTERCHANGE_SPEC.md` (boot stage 13, edit-mask move),
  `DEV_MODES.md` (trace stages `s`/`w`/`d`, sites 11/12).

### 091 — CrumpBit Effect Expansion: CPU Reductions, Elastic Delay on Full Arena, DC Blocker / Tone Tilt / Cubic Soft Knee / Stereo TPT SVF Output Filter, Five Sub-Types (dly/cmb/pit/grn/rvb), Per-Sub-Type Lane Maps, Granular Rework (Flat-Top Windows, Density/Length/Freeze, Voice Stealing, Overwrite Clamp), Efficiency Pass to 170-Instruction Cap, Parameter Cleanup (Labels Hook, dly Delay Time Curve, grn Low Rows and Tap Fade) (2026-11-04/11-06)

Session 091 expanded CrumpBit from a single tape-delay effect into a five sub-type multi-engine across six phases on `dev-ph7-voice_expansion` (base `5c9a92f9`, all uncommitted atop the S090 tree). The existing delay grew elastic on the entire FxBuffer arena (up to 126,656 B), gained a DC blocker, tone tilt, cubic soft-knee saturation, and a stereo resonant TPT SVF output filter. Four new sub-types (`cmb` comb/resonator/flanger, `pit` pitch shifter, `grn` granular, `rvb` lo-fi FDN reverb) were added behind a per-block sub-type dispatch with shared dry, mix, and output-filter stages. The granular engine was then redesigned with flat-top windows, absolute pitches, voice stealing, a Density/Length control model, freeze with anchor, and overwrite clamping. An efficiency pass brought every sub-type under the 170-instruction/frame cap. A final parameter cleanup added a labels hook (replacing `name3`), a new 128-step delay time curve for `dly`, and grain refinements (below /64 rows, tap fade on time changes). CrumpBitRuntime grew from 56 B to 100 B (within the user-approved +32 B over 76 B). Final CPU: dly 157.6, cmb 153.8, pit 154.1, grn 165.3, rvb 163.9 instructions/frame (worst 165.3 ≤ 170 cap). Flash 712,684 B (headroom 40,980 B). All hardware-tested and passed.

- **P1, CPU reductions (plan `S091_P1_CrumpBit_Expansion.md`, schedule `S091_P1_Reductions_Implementation.md`):**
  - R1: Binary-search Sync walk replaces linear scan (rateLimit → tableLimit, 101 → 63 instructions, −38/call). R2: Saturating ADC with `__USAT` (single instruction, −4 in stage 1). R3: Hoisted `io->frames` to local. R4: AC coupling on integer code differences (cheaper path). Stage-2 loop 126 → 111, per-frame 173 → 155, measured on hardware as a 3–4 % CPU reduction. Bit-identical to the pre-P1 output confirmed by host test (CB4).
  - Flash: 694,156 → 693,504 B (−652 B). No RAM change.

- **P2, CrumpBit expansion (plan `S091_P2_CrumpBit_Expanded_Plan.md`, schedule `S091_P2_Implementation.md`):**
  - Elastic delay uses the whole FxBuffer arena (up to 126,688 B at the time; shrinks when voice units are claimed). Feedback raised to 1.20 (was 0.98). New signal chain: AC-coupling stage → tape delay loop → DC blocker → tone tilt → cubic soft-knee saturation → feedback → mix stage → stereo resonant TPT SVF output filter. Runtime grew 56 → 76 B (20 B of the approved +32 B). Stage-2 loop 126 instructions; output filter loop 31; whole Effect worst ≈172–176/frame. New host laws CB7–CB9, 5 break builds. New tables: `filterG[128]`, `filterR[128]`, `filterPan[128]`.
  - Flash: 693,504 → 694,156 B (+652 B). Arena 126,688 B.

- **P3, sub-type expansions (plan `S091_P3_CrumpBit_SubType_Expansions.md`, schedule `S091_P3_Implementation.md`):**
  - Five sub-types (`dly` 0, `cmb` 1, `pit` 2, `grn` 3, `rvb` 4) behind a per-block `switch` in `crumpBit_process()`. Each engine a `static CRUMPBIT_NOINLINE void` function. Shared stages: stage 1 (ADC/AC), mix, and output filter (TPT SVF). Per-sub-type seven-lane pool on top of nine shared lanes; `sub` row is Pattern-automatable only, never LFO or Morph. Runtime reorganised: 56 B shared + 32 B union (grn largest) = 88 B. New per-sub-type row names via `name3` hook, per-sub-type layouts, per-sub-type Rate value text. 6 new tables (comb, pitchWindow, semitoneRatio, grainFraction, reverbSize, reverbDecay). New host laws CB10–CB15, 9 break builds. Engine worst/frame: dly 171.8, cmb 167.8, pit 181.2, grn 191.5, rvb 192.4.
  - Flash: 694,156 → 707,020 B (+12,864 B). Runtime 76 → 88 B. Arena retuned to 126,656 B.

- **P4, grn rework (plan `S091_P4_GRN_TWEAKS.md`, schedule `S091_P4_IMPLEMENTATION.md`):**
  - Grain engine replaced: flat-top windows (128-frame fade), absolute pitches (P1/P2/P3 rows with spread-weighted selection and +/−1 st detune), Density/Length control model (random and rhythmic modes, 16 stops from /64 to 1br), voice stealing with 128-frame crossfade, freeze with write-head anchor, overwrite clamp (no read past recorded audio). New `countdown`, `age_a/b`, `end_a/b`, `anchor`, `pending` fields; `amp` removed. `filter_bal` (balance) added to shared output filter: per-channel TPT SVF cutoff offset. Delay line gets own time curve (`grainTime[128]`, 6–384 ticks in 96-PPQ). Runtime 88 → 100 B (used 24 of approved 32 B over 76 B base). Arena 126,656 B. grn worst ≈201/frame, triggering P5 efficiency pass. New host law CB16 (balance). 12 break builds.
  - Flash: 707,020 → 709,860 B (+2,840 B).

- **P5, efficiency pass — 170 cap (plan `S091_P5_SUBTYPE_EFFICIENCIES.md`, schedule `S091_P5_IMPLEMENTATION.md`):**
  - B: Integer Q14 fixed-point tap read replaces float interpolation (−10 loop instructions in dly/cmb). P1: pit drop-sample heads without interpolation. R1: rvb damping LP-only (no high shelf). S1: feedback/pan gains stepped per block instead of per frame. X2: `bof`/`biv` 256-byte lookup table replaces per-sample branch. G3: grain window without lower clamp. G4: grn echo plain feedback (no tone on delay return). G6: Position fit cached per block. F1: one-pole output filter for grn/rvb (31 → 16 loop instructions; `res` shows `---`). ELF checks: CB17–CB20 added, elf_looppath `--q14` mode. Post-P5 costs: dly 158.3→160.0, cmb 152.2→153.8, pit 151.6→153.6, grn 167.5→166.5, rvb 163.1→163.9 (all ≤ 170).
  - Flash: 709,860 → 710,240 B (+380 B). `.bss` unchanged.

- **P6, parameter cleanup (plan `S091_P6_PARAM_CLEANUP.md`):**
  - Labels hook replaces `name3` in EffectsManager registry (`effect_ui_hooks.labels`). `dpn` renamed to `spn` ("SubPan"). `snc` removed from `dly` sub-type lanes. New 128-step dly delay time table (`crumpBit_dlyTime[128]`) with tempo-relative curve and 13 stops (/64 through 2br); replaces the old Sync binary-search path and `rateLimit` call. `pit` interval labelled "pit"/"Shift"/"SemiPtch". grn below-/64 rows (4 positions below the lowest stop, showing their row number). Tap fade: one-block linear fade on time-parameter changes in grn via `tap_d`/`tap_on` state. New host law CB23, breaks 23–25, `runGrain` gate 114. Final CPU: dly 157.6, cmb 153.8, pit 154.1, grn 165.3, rvb 163.9 (worst 165.3 ≤ 170 cap). Flash 712,684 B (headroom 40,980 B). RAM unchanged from P5.

- **Find here**: [091_SESSION_HANDOFF_LOG.md](091_SESSION_HANDOFF_LOG.md),
  `EFFECTS_MIXER_DSP_REFERENCE.md` (CrumpBit DSP §4.4/§4.4a, arena §5.1, costs §6.2a),
  `EFFECTS_BUS_REFERENCE.md` (labels hook §4.2a, CrumpBit page §8.6, pitfall §15),
  `CPU_USE_DSP_AUDIT.md` (S091 items 65–70),
  `STORAGE_SRAM_MANIFEST.md` (S091 flash/runtime entries).

### 092 — Alkaline (TB-303) Pre-Implementation: Circuit Modelling, DSP Equations, and Instrument Plan (2026-11-07/08)

Session 092 defined the Alkaline instrument — a TB-303 emulation — through seven documents (P0 plan, P1–P4 circuit models, P4 end-to-end run, P6 DSP equations) without changing any firmware code. Branch `dev-ph7-voice_expansion`, HEAD `3abaece5`.

The session began with the instrument plan (P0), which assessed the CPU budget (worst-case Drum ≈ 257 instructions/sample as the ceiling), determined that the existing `Re3`/`Sw3` stock waves are filtered output captures unsuitable as a VCO source, and proposed a new four-pole nonlinear diode-ladder ZDF filter as the central DSP element. It laid out parameter rows, trigger semantics (accent at velocity ≥ 101, slide latched from the previous note, gate 3.5/6 of a step), a gate timer (the sequencer has no native gate), and a six-phase implementation plan with host-test laws AL1–AL9.

Four SPICE circuit models followed, each built from the Roland TB-303 Service Notes (first edition, 19 Feb 1982) with ngspice 47:

- **P1 (VCO):** the saw core (C33/Q26/Q28) is straight to 0.5 % bow; `sawTable` confirmed as a match. The Q8 square shaper produces a pitch-dependent pulse (51 % on-time at C1, 23 % at C5) whose level rises with pitch (−2.5 dB to +3.2 dB against the saw). D8 encodes these per octave level. The VCF input network (R62 220 kΩ, C17 1 µF) divides by 101; corner 0.72 Hz (inaudible).
- **P2 (VCF):** the diode ladder (C18 0.018 µF bottom, C19/C24/C26 0.033 µF) with R110 = **22 kΩ** (not the printed 2.2 kΩ; the only value the x0xb0x KiCad schematic disagrees on, and the only value that gives a resonance matching the [SN] p7 calibration). Loop gain 18.7 against a threshold of 19.1 at Res full, 98 % of oscillation. Resonance frequency ≈ 12× the ladder's −3 dB point. A high-pass inside the loop (C27/C25 into Q21, 60–120 Hz) causes low-cutoff resonance loss and a lightly damped lower peak at 7–9 Hz (Stinchcombe's "very real" peak).
- **P3 (VCA):** VEG with 12 V gate (decided); attack 2.5–3 ms (trigger width 0.65–0.75 ms); decay τ 1.5 s with offset (−6 dB at 1.0 s, silent at 4.5 s); accent +5.9/+11.4 dB; release under 1 µs. The VCA input's high-pass corner moves from 66 Hz (Res 0) to 127 Hz (Res full), raising the level by 10 dB. The OTA is linear at the 303's levels. Roland constants chosen over [XB]'s x0xb0x-derived values (D10).
- **P4 (Control network + end-to-end run):** the Cutoff/Env Mod/expo converter (Q9/Q10/Q11, TM3 calibrates to 153 kΩ), the MEG (decay 173 ms to 2.54 s), and the accent sweep (C13/R46/VR4b second gang). An 8-step pattern through all four models confirmed slide (τ 22 ms, legato), accent behaviour (Resonance-dependent: sharp spike at low Res, smooth swell at high Res with accumulation over consecutive accents), the VEG as a state not a restart, and the accent tail past gate-off.

The DSP equations phase (P6) translated the SPICE models into a real-time DSP form:

- The ladder equations with four spread-pole stages, secant-linearised nonlinearities (the "mystran" method), and a tridiagonal ZDF solve closed through the whole linear network.
- The network around the ladder (eight capacitors: C14, C15, C16, C17, C21, C22, C22F, C23) solved as a state-space system and split by speed: two fast eigenmodes and two one-pole asymptotes per sample, the slow remainder per block.
- Control-rate equations: expo converter (three fixed-point passes), MEG (RC with a diode-stack floor), accent network (5 × 5 nodal solve of both VR7 branches together, because separate solves put the first accent 27 % high), VEG (C42 state with a fitted current table), and TPT prewarp.
- Two solver options validated against SPICE: A_rt (linear rungs, ≈ 145 total) and B_rt (all nonlinearities, ≈ 230 total). At the 303's own drive both match SPICE within 0.1 dB per step; B follows the reference under drive (LSD 0.22 dB at ×8) and A does not (0.78 dB).

Eleven user decisions were recorded (D1–D11, D8), covering accent threshold (velocity 101), filter choice (B2R, decided in S093), flash trade-off, SRR, tuning range (±700 cents), gate length (3.5/6), VEG constants (Roland), release (one-block ramp), and extras (E1–E4).

- **Find here**: [092_SESSION_HANDOFF_LOG.md](092_SESSION_HANDOFF_LOG.md),
  `ALKALINE_MODELLING_REFERENCE.md` (circuit models, SPICE validation, DSP equations),
  `ALKALINE_MODULE_REFERENCE.md` (firmware module design and signal path),
  `INSTRUMENTS_DSP_REFERENCE.md` (§5.5 Alkaline, §9.2 add-a-type checklist).

### 093 — Alkaline (TB-303) Firmware Implementation: C Engine, Overhead Reductions, Firmware Integration, Parameter Tweaks, Wavetable Reassessment (2026-11-08/10)

Session 093 took the Alkaline instrument from DSP equations (S092) through full firmware integration, parameter expansion, and wavetable support. Branch `dev-ph7-alkaline`, HEAD `1ea13d41`. Device-tested and passing.

**P0 — C engine from DSP model.** Translated S092's DSP equations into C files: `DiodeLadder.c/.h` (the diode-ladder filter), `AlkalineControl.c/.h` (expo converter, MEG, accent network, VEG, prewarp), `AlkalineVoice.c/.h` (voice struct 508 B, init, trigger, async, sync block), `AlkalineTables.h/.c` (generated constant tables), `AlkalineSquareTable.c` (per-octave Q8 square table, 22,528 B flash). Two kernel variants: A-R (linear rungs, ≈ 145+3 VDIV) and B-R (all rungs nonlinear, ≈ 230+3 VDIV). Signal chain: table wave → driveGain → B2R ladder → OTA (iAbc × makeup) → int16.

**P1 — Overhead reductions.** B-R = `B_n1rq_ota32` at 230+3 VDIV. Network form N1: block-rate network with per-sample asymptote one-poles at 50 Hz (loop) and 120 Hz (VCA), replacing per-sample fast modes. Drive fixes (input-pair tail current, 7 V output clip). Linear Q21 approximation. [3/2] Padé rungs. Decision: B-R under Drum as Basic.

**P2 — Pre-implementation brief, B2R chosen.** B2R (rungs 0–1 nonlinear, rungs 2–3 linear) at 209+3 VDIV. Tier 1+2 control-path reductions (fast maths: `alk_log2f`/`exp2f`/`tanf`, written-out accent network, one-Newton MEG, warm-started expo, direct pitch from note number, `osc_setTableFreq()`). Per-block 3,010 → ≈ 1,005 projected. 28 parameter rows. Integration plan with 19 dispatch sites.

**P3 — Kernel + control prep, Re3/Sw3 removal.** Drum ceiling frozen at 261.3 instructions/sample. `Re3`/`Sw3` stock table waves removed from firmware: `OSC_SAMPLE_START` 8 → 6, 45 KB flash freed. B2R loop 197 per sample. Control path 3,010 → 1,476 → 1,393 through Tier 1/2 reductions. Round 2 optimisation: T2-3 (two-block split) accepted, T2-4 (four-block) rejected; fused oscillator read (AL-X: −9 per sample, the table wave read inside the B2R loop, bit-identical); r6 adopted (6-state reduced-order network on one balanced basis common to every Res point, −3.3 per sample, inaudible); division batching. Final B2R ≈ 256.5 (≈ 253 with r6). **Gate tools created:** `control_cost.py --elf` (linked per-block cost), `elf_loopsrc.py` (source-attributed loop comparison).

**P4 — Firmware integration phase 1.** r6 applied. Trigger with platform calls and `seq_trackStepSamples()` (gate = 7/12 step). `AlkalineParameters.h/.c` (26 rows, 7 sub-pages). `MenuText.h` additions (`ONOFF_TAG_ALK_WAVE`, `alkWaveNames`). `check_special_tags.py` expanded. `InstrumentManager` wired: enum `INSTRUMENT_TYPE_ALK`, registry row (Basic, `alk`, `.alk`, `Alkaline`), union member, 11 dispatch-site cases. `Makefile` and `storageTypes` updated. Findings: F1 `init.alk` required for first load; F2 `ToText` driven from registry; F3 Instrument Load page = SELECT button; F4 fresh slot defaults. Registry invariants and guards with `check_special_tags.py registry_check()`.

**P5 — Firmware integration phase 2 (storage verification, gates, tools).** Storage items S1–S14 verified. Gates G1–G8 all passed: G1 49,412 B headroom; G3 214/3 VDIV per-sample; G4 1,218/9 VDIV per block; G5 252.1 per sample; G6 0 mixer loops grew; G7 93/93 exact oscillator loops; G8 14,552 B ITCM. AutoSave header fix (K11: leading-part header accepted, types appended only). B1 fix (`elf_loopsrc.py --compare` by cyclic cost multisets). B3 doc corrections. Records moved to `tools/dsp_test/baselines/`.

**P6 — Parameter tweaks.** Attack: CPU trigger width 0.70 → 0.55 ms; SPICE-fitted current table (108 B flash); `alk_attack` row, 0..127 (0 = 0.70 ms, 127 = 0.55 ms); `AlkalineVoice` 540 → 548 B (+8 for `AlkVeg.keep` + `attack`). Decay: −20 %/+50 % range via fitted constants. Resonance: wiper transformer model, ×1.5 (`ALK_RES_KMAX` 1.5), self-oscillation allowed, 13 Res points (+4 over P4's 9; +1,152 B flash); self-oscillation pitch within 0.35 % of golden. Drive: 16^drive curve (x1..x16). `pos`: start phase on Saw/Sqr, 0 = free-running, 1..127 = pos/128 of cycle. Menu reorganised: OSC (coa tun wav pos), AEG (atk dec), mod (dst amt sld), click (acc), FILTER (cut res env drv), LFO, MIX (vol pan). Descriptor count 26 → 28 (appended `alk_attack` and `osc1_position`). Per block 1,218 → 1,230 (P6 image). Res ×1.5 costs 0 per sample (64-sample network absorbs it). Flash: +1,280 B tables + code.

**P7 — FAILED: wavetable and samples implementation.** Fused sample/wavetable reader loops measured 217–262 per sample (plan 214–218). Per-block typed control path +537 (estimated +115). All typed modes exceeded the ceiling. Decision P7-D1 recommended Advanced class. Marked as failed/discarded; the attempt informed P8.

**P8 — Wavetable reassessment: catalogue v3, 8-bit removal, blend with interpolation slot.** Wavetables only (no samples/loops for Alkaline; D7). Storage: one 1,024-point 16-bit copy per frame shared by every instrument (D1′); source frames resampled by an H=32 band-limited periodic resampler at install time. 8-bit support removed throughout (D9/D10): the 8-bit reader loops removed from all ten ITCM wavetable functions; an 8-bit WAV file is skipped during install. Catalogue v3: magic `LXC3`, version 3; v2 cards read STALE and must be reinstalled. Name-cache loan (D8): `fs_list_cache_name` (9,000 B) borrowed as install buffer during the modal install, no new RAM. Installer counts source points (fixes S4 bug: `ak_hvox` stored 56 of 104 frames because frame counter incremented per call not per frame). All readers use the fixed 1,024-point table read (`ph >> 22`, mask `0x3FF`), the cheapest form measured. Revision 3 (D12): Alkaline wavetable frame blending with an interpolation slot, claimed in `Alkaline_calcVoiceAsync()` (never in the sync render — a claim there moved mixer hot loops, item 79). Blend loop 228, no-slot 213, per block 1,391, whole voice 256.5 (no slot) / 271.5 (slot held). D13: the over-budget 271.5 accepted. Results: flash headroom 44,556 B; ITCM 14,552 → 12,128 B (−2,424); RAM unchanged; wavetable readers all faster than P6 (22–45 vs 24–48).

**Bug fixes:** K11 AutoSave header rejecting leading-part tokens on type addition; B1 `elf_loopsrc.py --compare` false positives; S4 installer frame-count bug (`ak_hvox` 56/104 frames); S7 16-bit reader slower after 8-bit removal (fixed by 1,024-point table read).

- **Find here**: [093_SESSION_HANDOFF_LOG.md](093_SESSION_HANDOFF_LOG.md),
  `ALKALINE_MODULE_REFERENCE.md` (firmware module: files, signal path, control, cost),
  `ALKALINE_MODELLING_REFERENCE.md` (circuit models and DSP equations, S092),
  `INSTRUMENTS_DSP_REFERENCE.md` (§5.5 Alkaline, §3.1 type table, §9.2 checklist),
  `CPU_USE_DSP_AUDIT.md` (items 71–79: Alkaline cost, wavetable readers, pool ceiling),
  `OSC_INTERP_AUDIT.md` (slot budget),
  `FILESYSTEM_SPEC.md` (`.alk` file, catalogue v3, Re3/Sw3 removal, Alkaline keys),
  `STORAGE_SRAM_MANIFEST.md` (flash, ITCM, SRAM after S093).

### 094 — Voice DSP Adjustments, SRAM D-Cache Discovery, Cycle Budget, Memory Allocation Speed-ups, PWM Position Law Fix (2026-11-11/12)

Session 094 implemented voice DSP adjustments (crash wave removal, PWM oscillator type, Alkaline VCA overdrive + tone, LFO sync fix and rate table), discovered and fixed the SRAM D-cache being disabled since Session 013, adopted a cycle-based budget replacing the instruction model, implemented QADD and memory allocation speed-ups, fixed the PWM position law, and expanded the Alkaline wave set. Branch `dev-ph7-alkaline`, HEAD `264c1e34`. Device-tested across four hardware runs.

**P0 — Planning drafts.** Three draft proposals for review (no code changed): sample and voice reductions (crash removal analysis, sync blend cost, Advanced ceiling first frozen at ≈ 292.9 for Cymbal/HiHat); PWM as an oscillator type (hybrid mechanism: phase warp for Sin/Tri, two-read for Saw/Rec; integer Q15/Q14 interpolation paying for the second read; 15 ITCM loops; Alkaline fused mode 3 at 212 instructions); Alkaline post-filter overdrive + tone (P9-A′: the OTA input gain as a per-block variable, one-pole low-pass on the OTA output in the `c` form; A3 drive/makeup from tables; rows 29 `instrument_drive` and 30 `alk_tone`; Overdrive 0 / Tone 127 = bit-identical to before; ≈ 261.5 per sample accepted).

**P1 — Voice DSP adjustments (S0–S6).** One implementation pass. S0: baselines and Alkaline golden capture (law AL-OD0). S1: LFO sync fix (`IM_SPECIAL_LFO_SYNC` writer 23, count 24; five `lfo_sync` rows become `ROW_MENU_SPECIAL`; `lfo_setSync()` recomputes `phaseInc`; sync wins: rate scale 1.0 while synced) and new rate table (`lfoRateHz[128]`: `frq` 0 = stopped, `frq` 1 = 100 s cycle, semitone grid 63..127; `LFO_MAX_F` removed). S2: crash wave removal (`crashSample` deleted; `OSC_STOCK_LAST` → `NOISE`; `OSC_SAMPLE_START` 6 → 5; `Cym` removed from `waveformNames`; savings: Drum −3, Snare −3, Cymbal/HiHat −6 per sample, ITCM −≈ 540 B, flash −32,769 B; card sample `SD_CARD/samples/02_crash.wav` generated from ROM data). S3: PWM on Drum, Snare, Cymbal, HiHat (`typ` 4 `pwm`; `OSC_TYPE_MODLIST` 5; `OSC_BIND_PWM` 3; 15 loops in `.itcm.s094p1`; integer Q15/Q14 interpolation). S4: Alkaline VCA overdrive + tone (`otaIn`, `toneC`, `toneZ` in `DiodeLadder`; A3 tables in `AlkalinePostTables.c/.h`; rows 29–30 appended; mix page vol pan ton drv). S5: Alkaline PWM (fused mode 3; `ALK_TYP_PWM` 2u; read form 2, 204 instructions). S6: ceiling assessment (Basic worst 257.8; first frozen Advanced ceiling). Key finding: the sine table starts at its trough (−cos), so the warped sine has no DC and P-D8 (DC correction) was not needed.

**P2 — Alkaline savings: SRAM D-cache, cycle probe, budget.** Triggered by three Alkalines pinning the CPU after P1. The cycle probe (DEV_MODE_LOGGING only, DWT_CYCCNT, seven mixer sections, trace stage `p`, 94 B RAM) showed the whole block was 95.1 % of capacity. Root cause: MPU region 0 had S=1 (shareable) since S013 — the D-cache was effectively OFF for all SRAM. Fix: clear the S bit. Result: **−14.8 %** on the same Scene; six Alkalines at 80.9 %; worst Scene 84.0 %. Post-filter overdrive doubled (`OVD_OCT` 4.0 → 5.0, gain ×1..×32; `OVD_MAKEUP_OCT` −2.0 → −2.5). `bufferTool_satAdd32()` → `__QADD()` (stereo dry add 41–42 → 26 instructions/sample; with send 56–57 → 33–34). Cymbal and HiHat moved to Basic (`INSTRUMENT_FLAG_BASIC` set); no current type is Advanced. CrumpBit resonant TPT SVF restored on `grn`/`rvb` (S091 P5 F1 had replaced it with one-pole; `grn` 180.8 instructions/frame; cap 170 → 181). Budget adopted: **97 % average cap** of 156,705 cycles per block: 4 Basic × 19,620 + 2 Advanced × 21,803 + Effect 16,634 + shared mixer 12,784 + outside-mixer 4,701 + 500 slack.

**P3 — Memory allocation speed-ups.** All four in one build. A: dedicated `filesystem_copy_clear_scratch_t` (+1,932 B SRAM1), removing the 9 KB name-cache loan for copy/clear (AutoSave, settings and Load no longer refused during paste). B: AsyncFATFS cache 8 → 16 sectors (+4,224 B SRAM1; 10 free slots instead of 2). C: discardable hint for regular-file data reads in AsyncFATFS (streamed data stops evicting directory/FAT sectors). D: write-back stack region (MPU region 2 over SRAM2, `TEX 001 C1 B1 S0`, SRD `0x01` for the IWDG capsule; speeds up spill stores). Stall record part 1 changed to 32-bit layout. SRAM1 free after: **87,404 B** (DEV link).

**P4 — PWM position law fix and Alkaline wave additions.** Investigation: `pos` *p* and `128 − p` produce identical harmonic content; half the knob repeats. Fix: position-indexed tables; `pos` 0 = 50 % (unmodified wave), `pos` 127 = narrowest; 128 distinct widths. Narrowest: Rec 0.39 %, Saw/Tri 2.54 %, Sin 6.25 %. Alkaline `wav` gains Tri (index 2; 0 per sample in the existing fused loop; appended to preserve stored values). Alkaline `pwm` gains Tri (index 2; new fused ladder mode). No Sin (the ladder filters highs so strongly that warped sine and warped triangle sound the same), no Noi, Rec is the existing Sqr.

**Bug fixes:** SRAM D-cache disabled since S013 (MPU region 0 S=1; −14.8 %); LFO sync/rate desync (plain byte store, no phaseInc recomputation); PWM pos law mirror symmetry (half the knob wasted); Alkaline tone spill cost (6 per sample; AS-2 open); CrumpBit build note (`menu.c` missing `AlkalineVoice.h` include during concurrent edit).

**ITCM after S094:** **13,984 / 16,384 B** (was 12,128 at start of S094).

- **Find here**: [094_SESSION_HANDOFF_LOG.md](094_SESSION_HANDOFF_LOG.md),
  `INSTRUMENTS_DSP_REFERENCE.md` (PWM type, crash removal, Alkaline post-FX and waves),
  `CPU_USE_DSP_AUDIT.md` (SRAM D-cache, QADD, cycle budget, CrumpBit SVF),
  `EFFECTS_MODULES_DSP_REFERENCE.md` (CrumpBit SVF restored),
  `ALKALINE_MODULE_REFERENCE.md` (post-FX, PWM, Tri wave, A3 tables),
  `FILESYSTEM_SPEC.md` (OSC_SAMPLE_START 5, 02_crash.wav, typ pwm, Alkaline rows 29–30),
  `STORAGE_SRAM_MANIFEST.md` (ITCM 13,984, SRAM1 +6,156 B, MPU region 2),
  `ASYNCFATFS_REFERENCE.md` (16 sectors, discardable hint),
  `COPYCLEAR_UTILITIES.md` (dedicated scratch, D53 wait removed),
  `OSC_INTERP_AUDIT.md` (PWM no slot, crash removal pool 90→84),
  `DEV_MODES.md` (cycle probe),
  `MODULE_INTERCHANGE_SPEC.md` (IM_SPECIAL_LFO_SYNC, instrument_drive Alkaline branch).

### 095 — Space Group Effects (Delay/Reverb/Echo), Colloid Instrument, And Effects Bus Tweaks (2026-11-12/20)

Session 095 delivered four phases across the Space effects, the Colloid instrument, and effects/compressor refinements. Branch `dev-ph7-alkaline`, HEAD `dd81f19c`. Device-tested across multiple hardware runs.

**P1 — Space group effects (Delay/Reverb/Echo).** New folder `Core/DSP/Effects/Space/` with four files: `SpaceKit.h/.c` (shared DSP primitives and seating/feed API), `SpaceEffect.c` (init/process for all three types), `SpaceParameters.c` (registry, parameter table, labels, format), and `SpaceTables.c` (delay-time curve, halfband coefficients, pitch-shifter tables). Effect type enumeration: OFF 0, CrumpBit 1, Delay 2, Reverb 3, Echo 4 (count 5). Arena layout: 126,656 B DTCM with a **512 B prefix** (`SK_PREFIX_BYTES`) reserved for a 64 B control block (`sk_ctl_t`) and a 448 B type state header; the rest is elastic ring memory. Delay is a stereo 16-bit tape with varispeed (`dly` time curve from CrumpBit, `fbk` 0..1.20 with unity at parameter 100, Hermite-interpolated reads, two-head pitch shifter for `hed` with per-head gains, optional reverse via negative ratio, freeze writes zeros, ducking envelope). Reverb is a Dattorro figure-8 plate running at **half sample rate** (22.05 kHz) with an 11-tap halfband decimator/interpolator, four allpass stages, two cross-coupled delay lines, shimmer via two pitch shifters (octave up, octave+fifth), freeze holds feedback at 1.0 and mutes input, `dmp` damping one-pole, `shm` shimmer amount; always 64 KB ring. Echo is a mono tape feeding into a plate: the tape delay feeds a simplified reverb tail, with `dmp` damping across both. **Feed-through handover** (`sk_feedBegin`/`sk_feedRead`): on type change, the old effect's tail audio is read from its ring and injected into the new effect's loop via compiled feed/no-feed loop variants; segments are folded mono/stereo, optionally packed to a window, and span is computed around the feed region. **Drain into OFF**: an outgoing effect keeps rendering with muted input until its tail reaches −80 dBFS or a 6 s ceiling. **Slot lock**: one of two interpolation slots is locked during a feed, paid for by the Advanced budget. `sk_seat()` performs elastic seating: the arena is divided between the Effect and voice units, and growth happens at the wrap point. +19,932 B flash, +16 B SRAM1 (handoff record `fxbuf_handoff_t` grew from 180 B to 196 B). CPU budget: 16,634 cycles/block effect share.

**P2 — Colloid instrument.** The 6th instrument type, Basic class. New folder `Core/DSP/Instruments/Colloid/` with files: `ColloidVoice.h/.c` (voice struct 1,032 B, pair-loop render, filter, envelope), `ColloidOsc.h/.c` (integer pair loops in ITCM `.itcm.s095p2`, `col_read()` interpolated read, `col_pulse()` PWM two-read, four loop functions `col_oscPairStore/Add` and `col_pwmPairStore/Add` with `SMULWB`/`SMLAWB`/`SMLAWT` for stereo position), `ColloidParameters.h/.c` (parameter table, registry, labels), and `ColloidTables.h/.c` (position tables, interval tables). Stack of 12 free-running oscillators (or 6 PWM) with integer pair loops, division-free TPT SVF filters, mid/side stereo positioning, ADSR envelopes with automatable sustain switch (`sus` holds only while transport runs). **1,024-point sine** (`TABLESIZE` reduced from 4,096 to 1,024 across all engines): readers shift `>> 22` instead of `>> 20`, fraction mask `0x3fffff`; saves 6,144 B flash. Net P2 flash: +5,784 B (−6,144 sine + 2,536 step 1 + 9,392 step 2). ITCM: 14,880 B after P2 (was 14,032 at P2 start).

**P3 — Colloid follow-ups.** Eleven items (F1–F11). F1: `filesystem_createBootIndex_tick()` case 6 uninitialised `entry` read fix; `filesystem_scanInstruments_tick()` case 0 `op_close_status` set. F2: four PWM waveforms (Rec/Saw share two-read loop with sign param; Sin/Tri share warp pair loops in ITCM `.itcm.s095p3`). F3: pitch slew replaces portamento (per-oscillator `pitchCur[o]` slewed in log2 Hz via `alk_exp2f`; removed `por`, `pmd`, `lgt`). F4: three intervals `in1`/`in2`/`in3` (PM63 semitones, `o mod 4` groups; removed `colIntervals`/`colMember`/`colRatio`). F5: detune ×5 (`COL_DETUNE_MAX_LN` ±250 cents). F6: spread/motion ×5 with soft-edge position law. F7: `psp` ×5 with `psp^1.393` curve. F8: AEG page `atk dec slv rel`; MOD page `dst amt sus slw`. F9: one filter with offsets (`frq res typ rte fro reo eno dro`); `str` = stereo parallel, others = mono series. F10: post-filter OTA tanh drive and one-pole tone (Alkaline's tables). F11: 50 rows, 8 pages (OSC, AEG, MOD, FM, Click, FILTER, LFO, MIX). Measurements: flash 720,084 B (+2,568 over P2, 856 past P2 budget line); ITCM 15,232 B; voice 1,112 B. CPU: plain12 stereo 382.1 instr/sample; pwm6 Saw/Rec 324.1; pwm6 Sin/Tri 326.1. Device results: clipping fix (`COL_HEADROOM` ×0.35, `COL_MAKEUP` ×1.43); `init.col` defaults rebased.

**P4 — Effects bus tweaks.** T1: Space types lose the mix parameter (100% wet send bus; dry path kept for handoff only; `vol` stays 127). T2: 17 rows go plain; `fbk` unity at 100 (was 106 on Space); CrumpBit `rvb` damping 0..127; `hed`/`frz`/`rtg` stepped. T3: **StereoFilter removed** (four files deleted, Makefile changes, ids renumbered: CrumpBit 1, Delay 2, Reverb 3, Echo 4, count 5; −3.7 KB flash). T4: **Compressor improvements** — C1 threshold −8..−40 dBFS (was −3..−30), makeup reference −20 dBFS (was −12); C2 filter drive floor raised to 1.0 (was 0.4), curve `5.4x²` (was `6x²`); C3 half makeup on voice distortion (`distortion_makeup[128]` table from `gen_dist_makeup.py`); C5 live GR readout. §7: Colloid device measurements (17,433 cycles/block worst case wtb 12 str; 1.37–1.41 cycles/instr).

**Bug fixes:** F1 filesystem uninitialised read (boot index case 6, scan instruments case 0); Colloid clipping (headroom/makeup); `init.col` defaults rebased; ATS fixes (HEAD `dd81f19c`).

- **Find here**: [095_SESSION_HANDOFF_LOG.md](095_SESSION_HANDOFF_LOG.md),
  `COLLOID_MODELLING_REFERENCE.md` (oscillator pair loops, TPT SVF, ADSR, signal path design),
  `COLLOID_MODULE_REFERENCE.md` (firmware module: files, registry, signal path, control, cost),
  `SPACE_GROUP_EFFECTS_MODELLING_REFERENCE.md` (Delay/Reverb/Echo DSP design, seating, feed-through),
  `SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md` (firmware module: files, registry, arena, drain, slot lock),
  `INSTRUMENTS_DSP_REFERENCE.md` (§ Colloid, 1024-point sine),
  `EFFECTS_MODULES_DSP_REFERENCE.md` (Space effects, StereoFilter removal),
  `CPU_USE_DSP_AUDIT.md` (Colloid cost, Space cost, compressor changes),
  `STORAGE_SRAM_MANIFEST.md` (flash 720,084, ITCM 15,232, handoff +16 B),
  `FILESYSTEM_SPEC.md` (`.col` file, Colloid keys, Space keys, StereoFilter removed),
  `MODULE_INTERCHANGE_SPEC.md` (Colloid registry, Space parameter IDs).

### 096 — Tetrakt Instrument, Instrument Fixes, Colloid/Tetrakt MIDI Extensions (2026-11-15/20)

Session 096 delivered three phases: the Tetrakt four-layer sample player, six instrument fixes, and a set of Colloid/Tetrakt MIDI extensions including gate, envelopes, noise, wavetable scan, paraphonic mode, channel pressure Learn and Tetrakt MIDI layers. Branch `dev-ph7-alkaline`, HEAD `85c24c7c`. Host-tested; device cycle probes run for Tetrakt (P1) and Colloid Basic-share acceptance (P3).

**P1 — Tetrakt four-layer sample player.** The 7th instrument type, Basic class, token `tkt`, extension `.tkt`, folder `/Instrument/Tetrakt/`. New files: `Core/DSP/Instruments/Tetrakt/TetraktVoice.h/.c` (voice struct 1,064 B, four-layer engine), `TetraktParameters.h/.c` (64 rows, 8 sub-pages), `TetraktTables.h/.c` (decay, drive, SRR, tone coefficient tables), `tools/tetrakt/make_init_tkt.py`, `SD_CARD/Instrument/Tetrakt/init.tkt`. Layer chain per sample: read → decay × velocity → drive (tanh) → SRR (sample-rate reduction) → tone (2-pole bipolar SVF) → level → pan/send. Layer switch `lon`: one 4-bit row with 16 named stops shown as four on/off bit cells on the MOD page (SD1–SD2). Velocity targets all four layers of a group via `TKT_KIND_*` (SD3), shown with `*` suffix. All rows bind `TYPE_UINT8` bytes (SD4). Trigger stages R1: IDLE → PLAY (decay running) → FADE (one-block fade-to-zero) → START (re-arm from new trigger). Space stage S1: 50 ms delay line in one FxBuffer voice unit, two taps with detune offset, allpass modulated by decay envelope. W2: envelope-derived allpass width for stereo from mono layers. Build: Makefile `-Ofast -fno-lto` DSP recipes for `TetraktVoice.c` and `TetraktTables.c`. Storage: `STORAGE_INSTRUMENT_TKT`, `.hcnames` leading-part acceptance. Menu: `tktLayerNames[17]` for 16 layer-set names, `ONOFF_TAG_TKT_LAYERS 7`; sample rows as `MENU_WAVEFORM` selectors with catalogue sNN codes; bit-cell commit/display logic (SD2); held-step layer mask automation (R5). Host tests: `tools/dsp_test/modules/tetrakt.c` with nine laws (TK-TRIG, TK-DEC, TK-TUNE, TK-SRR, TK-TONE, TK-DRV, TK-W2, TK-S1, TK-VEL) and six break builds. CPU (`tetrakt_cpu.py`): 382.7 instructions worst block (gate 390). Fused sample read (§19): each layer's sample read folded into its post loop, eliminating `osc_renderTyped()` dispatch, saving 44 instructions per sample across four layers; `bindGain` from catalogue; work area reduced 448 → 384 B; ITCM returned to 15,232 B (the `osc_renderTyped()` section dropped by LTO). Device probe: mean 19,995 cycles (final settings), highest window 21,893 (over Basic share by worst-case but accepted for the first build; §17 + §19 projection fits at median). Voice struct: 1,064 B of 1,264 B slot reserve.

**P2 — Instrument fixes.** Six targeted fixes. F1: Delay/Echo heads linear interpolation (+57/+17 instructions per frame; new caps Delay 252.0 / Echo 210.5 instructions per sample). F2: Colloid filter envelope depth expanded 72 → 115.7 semitones (full ADSR range). F3: UBP and off filter types added (`COL_FT_COUNT` 5 → 7). F4: Tetrakt spatializer ranges expanded (`TKT_FB_MAX` → 0.97, `TKT_SDT_SPAN` → 0.5, `TKT_BUS_AP` → −0.6). F5: Colloid PWM 8 → 6 Saw/Rec oscillators with gliding second read and warp, ITCM +136 B (15,368 B). F6: Compressor sidechain duck eased attack 0–10 ms.

**P3 — Colloid/Tetrakt MIDI extensions.** Fourteen features across six phases (P3a–P3f), plus a code assessment and targeted fixes. **C1 (gate, P3a):** real note gate based on step length, length special, sustain, Scene/track change; `col_egStep(held, isAmp)` with held-FP rule; `seq_lenWindow[7]` (14 B); change masks (`seq_changeMask/Stepped/Pending`, 3 B); release via `instrumentManager_gateRelease[6]`; test laws CO-GATE, CO-RETRIG, CO-ROLLGATE, CO-CHANGE, SQ-LEN. **C2a (pitch envelope, P3b):** third ADSR (attack/decay/sustain/release/amount), ±24 semitones (0.38 semitone per pam step), folded into oscillator multiplier; 9 new parameter rows (indices 50–58). **C2b (noise source, P3b):** hardware RNG per sample (`RNG_DR` inline read), one-pole TPT HP + TPT SVF, tone/width/pan shaping, constant-cost rule maintained; +39 instructions per sample in the filter loop (register pressure). **C2c (wavetable scan `wts`, P3c):** new `wts` type (Colloid `typ` 3, `COL_TYP_WTS`), `COL_SCAN_COUNT` 6 (8 failed the ≤52 instruction gate at 67 per pair per sample); `col_scanPairStore/Add` in `.itcm.s096p3` with two-frame interpolated blend (`g += dg` Q31); position glides toward target at max one frame per block, triangle fold at table ends; ITCM 15,976 B (+608 B, 408 B free); `ONOFF_TAG_COL_TYPE 8` with Colloid-specific type names. **M (MIDI note-mode module, P3d):** new `Core/MIDI/MidiNoteModes.h/.c`, owns all special note modes (MNM_NORMAL, MNM_LAYER4, MNM_PARA, MNM_POLY reserved); fixed pools 2,380 B SRAM1 (6 groups × 388 B + 6 voices × 8 B + 4 B); mode resolution per message from active Scene. **T1 (Tetrakt MIDI layers, P3d):** four MIDI notes per track via `MidiNoteMap` wide tracks; `seq_triggerVoiceLayers()` non-dropping enqueue; `midiOut_trackLayers()` per-layer TX; `LiveRecord` layer automation (`lon` OR-merged); overlay rolls keep layer mask. **C3 (paraphonic MIDI, P3f):** Colloid on own channel gets paraphonic handling; first key triggers and automates `sus = on`; later keys fill `in1`/`in2`/`in3` by round robin; fundamental release moves `coa` and re-expresses intervals; all-up releases; `seq_queueForegroundAutomation()` for transient writes; `midiNoteMode_prepareTrigger()` re-asserts on Pattern reset; `service()` revalidates per pass. **C4 (channel pressure Learn, P3e):** new MIDI Learn sources (pressure, note, velocity) with delta/absolute modes; `midiLearn_applySource()` unified applicator; delta overlay system in InstrumentManager (72 B, `[6][4]` {local, delta, base}); `liveRec_paramValueIn()` records effective values; `midilrn.cfg` format extended with `prs±`/`nte±`/`vel±` tokens.

**Assessment and fixes (P3).** Code assessment found 11 items (F1–F11). **Fixed:** F2 `wts` position law (steps on crossings, stalls on descents — cell now taken from direction of travel); F3 delta overlay vs LFO (hook now adds delta to LFO value); F4 revalidation writes old type's index (guard slot type); F6 leftover resets renewing a gate (carry-only bit); F7 noise level depends on oscillator normalisation (use constant norm); F8 RNG address literal (use `RNG->DR`). **Accepted:** F5 flash headroom 10,648 B (later refactor); F9 re-assert one pass late (rare, documented). **Open:** F1 CPU — every Colloid mode over Basic share by host estimate; recommended fix is a noise pre-pass loop; the device cycle probe decides. **Basic-share acceptance (device third run):** wav 10 median 18,362 (−1,258), wtb 10 median 18,681 (−939), pwm 6 median 19,136 (−484), `wts` 6 median 19,124 (−496) — all modes fit after the B1–B6 optimisation pass (noise out of filter loop registers, one VDIV per pair, 8-sample coefficient step, `pwScale` per block, scan pair on 64-word bus). `sizeof(ColloidVoice)` 1,236 B (28 B spare). SRAM1 `.bss` +2,576 B total. ITCM 15,976 B. Flash headroom 10,968 B.

**Measurements (end of session):** Flash 743,016 B (headroom 10,648 B after fixes). ITCM 15,976 / 16,384 B (408 B free). SRAM1 `.bss` 288,900 B (+2,576 B from P3 start). `sizeof(TetraktVoice)` 1,064 B. `sizeof(ColloidVoice)` 1,236 B. Tetrakt CPU: 382.7 instr worst block (§19 fused read). Colloid CPU (device, Basic-share): all modes inside 19,620 cycles/block.

- **Find here**: [096_SESSION_HANDOFF_LOG.md](096_SESSION_HANDOFF_LOG.md),
  `TETRAKT_MODELLING_REFERENCE.md` (layer chain DSP, space stage, trigger/fade, tables),
  `TETRAKT_MODULE_REFERENCE.md` (firmware module: files, registry, signal path, control, cost),
  `COLLOID_MODULE_REFERENCE.md` (updated: gate, pitch envelope, noise, wts scan, Basic-share results),
  `INSTRUMENTS_DSP_REFERENCE.md` (§ Tetrakt),
  `CPU_USE_DSP_AUDIT.md` (Tetrakt cost, Colloid noise/scan cost, Basic-share device results),
  `MIDI_SPEC.md` (note-mode module, wide tracks, paraphonic, pressure Learn, layer TX),
  `STORAGE_SRAM_MANIFEST.md` (flash 743,016, ITCM 15,976, +2,576 B SRAM1).

### 097 — Program Flash Refactor, Menu Semantics, Cold-Source Optimisation, Filesystem Fixes (2026-11-17/18)

Session 097 reduced program flash use by source refactors and build changes, then fixed several baseline defects found during `-Os` testing. Branch `dev-ph7-alkaline`. Four phases: P0 assessment, P1 source refactors, P2 build optimisation, P3 filesystem investigation and fixes. Device-tested; `FS_OS=1` tried and reverted after a Scene-load stumble, baseline fixes confirmed on the device.

**P0 — Program flash assessment.** Baseline: 742,696 B used (10,968 B headroom, under the 16 KiB `link_budget.py` warning). Flash breakdown by kind: 535,292 B code in `.text`, 195,739 B read-only data (of which 16,165 B string sections), 15,412 B ITCM, ~1,850 B vectors/data/stubs, 7,031 B libc/libm/libgcc. Largest data: four stock wave tables (4 × 22,528), `transientData` (26,460), `SomData.c` (8,064, 93 % zero), `oscPwmTables.c` (4,224), `alkResTable` (3,744), `menuPages` (3,264, 96 % zero), `alk_zeroRow` (2,048). Largest code: `filesystem.c` (131,240), `menu.c` (93,040), `asyncfatfs.c` (19,890), `sequencer.c` (19,198), `buttonHandler.c` (17,032). **LTO jitter finding (§3):** any change to cold code moves some DSP hot loops by ±1 instruction, because LTO's balanced partitioner redistributes functions across compilation partitions. This applies to every flash-saving change, including pure data changes. Partition pin (`--param=lto-partitions=N`) was explored. **SOM generator archived (§8):** `SomGenerator.c/.h`, `SomData.c/.h` moved to `archive/som/`. The SOM Pattern generator could never run: `seq_SomModeActive` was a static uint8_t nothing set, so `som_tick()` was dead code. The SOM page (SHIFT+MODE STEP) opened but edited state nothing read. Result: 742,696 → 734,160 B (**−8,536 B**), loop gate clean (all 86 oscillator loops exact, all hot loops equal). `PAR_*` ids, `SOM_PAGE`, `TEXT_*` names and `parameter_dtypes` entries kept to avoid renumbering. SHIFT+MODE STEP now does nothing. Three stale comments fixed: `seq_stepIndex` "0..15" (is 0..127), `AlkalineSquareTable.c` "levels 7-10 repeat level 6" (they are band-limited independently), Makefile Space kit "-Os has no effect under -flto" (true only for that file).

**P1 — Menu and semantics refactor.** Five source refactors on top of P0, each with a data-equivalence check and loop gate. Total: 734,160 → 726,656 B (**−7,504 B**, headroom 27,008 B). **1. `menuPages` (−2,040 B):** `menuPages[17][8]` (3,264 B) replaced by `menuStaticPages[6][8]` (1,152 B) + `menuStaticPageSlot[17]` (17 B). Only six pages use the table (MENU_MIDI, PERFORMANCE, SEQ, EUKLID, PATTERN_SETTINGS, RECORDING); each keeps all eight sub-pages for future growth. `menu_pageRow(page, subPage)` returns the row or a shared all-zero row. All 136 (page, sub-page) rows verified identical. **4. Name tables (−1,160 B):** `longNames` 16 → 9, `catNames` 16 → 9, `midiFilterNames` 16 → 4, `filterTypes` 8 → 4. Three long names shortened: "Gate Mode" → "GateMode", "CPU use time" → "CPU use", "PtrnStoreUse" → "PtrnStor". Readers use at most 8 characters. **2. Descriptor labels as indexes (−3,032 B):** `short_name`/`long_name`/`category` pointers (12 B) replaced by `short_id`/`long_id`/`cat_id` uint8_t indexes (3 B) into shared label pools. `ParamDescriptor` 28 → 20 B, `effect_param_descriptor_t` 36 → 28 B. New `Core/Menu/MenuLabels.c` holds the three pools (moved from `MenuText.h`). 325 instrument and 78 effect row labels converted to ids. All 403 rows verified label-identical. `longNames` widened 9 → 10 to hold "DstVoice2"/"DstParam2" (9 characters). **5.J Value formatters (−288 B):** `menu_formatDtype3()` and `menu_formatMenuCell3()` merge the shared branches of three dtype switches. **5.K Filesystem clones (−984 B):** `filesystem_saveGlobals_tick()`/`filesystem_saveMidiLearn_tick()` merged into `filesystem_safeTextWrite_tick(const fs_safe_text_write_t *w)` with `noinline, noclone`. Three blocking open helpers merged into `filesystem_blockOpenMode()`. **3. Shared LFO block (paused):** the P0 premise (LFO rows as a shared tail) was wrong; rows sit mid-table at different indexes per type, the descriptor index is the storage cell, and sharing needs a row accessor at 41 sites including main-loop descriptor walks. Left for a future decision.

**P2 — Cold-source build optimisation.** Two changes in the default build, plus an opt-in `FS_OS=1` that was tried and reverted. **Step 1 (−10,456 B):** five boot/install/FAT sources at `-Os` (`asyncfatfs.c`, `SampleInstall.c`, `sampleFlash.c`, `flashImage.c`, `SplashAnimation.c`) via `OS_SRCS` Makefile variable. Admission rule: none of the file's functions are reachable from any ISR, the render path, TIM3 or per-MIDI-message dispatch. Gate: all loops exact, all 21 ISR/render bodies identical. **Step 2 (−1,220 B):** `COLD_LAST` link order. Cold UI/storage objects linked after DSP objects, so changes to cold code size no longer move the LTO partition cuts through the voice renders. The partition pin (`--param=lto-partitions=N`) was rejected: every pin value moved 3 PWM loops. Cold-last leaves every loop exact. LTRANS partitions: 17 → 16. **`FS_OS=1` (−36,240 B more, tried and reverted):** `filesystem.c` at `-Os` with `FS_HOT_O2` (`__attribute__((optimize("O2")))`) on six functions reachable from TIM3 or MIDI. Gate clean, but device test showed a sequencer stumble during Scene Load into non-playing slots (P2 §10–§11). A/B confirmed: stumble with `FS_OS=1`, none without. Cause: longer fixed-work filesystem passes at `-Os` delay the render. `FS_OS` stays 0. **Default build:** 726,656 → 714,980 B (**−11,676 B**, headroom 38,684 B). Device-tested ("seems ok").

**P3 — Filesystem investigation and baseline fixes.** Started to find the Scene-load stumble for `FS_OS=1`. Added DEV probe (trace stage `'f'`, 20 B DEV RAM) measuring filesystem pass times, underruns, and main-loop gaps. The baseline run (`FS_OS=0`) reproduced the stumble and OK problems — they predated `-Os`. **Fix 1: Scene Load re-applied the active Scene (§8.1/§9).** After every Scene or Kit Load, `preset_startDrumsetApply()` re-applied the active Scene to the running engine regardless of which Scenes the Load wrote, resetting voices, modulation, Effect and step automation overrides mid-pattern. Fix: `preset_startLoadApply(scene_mask)` applies only the loaded Scenes; non-target Scenes untouched; per-track Scene playback slots re-armed individually. **Fix 2: OK did nothing / needed several presses (§8.2/§11).** Two gates dropped OK presses without recovery. Inner gate: `menu_handleLoadSaveMenu()` dropped clicks while filesystem busy, blank name, copy held, or refused — leaving `editModeActive` stuck. Fix: `menu_loadSaveDropClick()` toggles it back. Outer gate: `menu_parseEncoder()` swallowed every click while `menu_storageBusy` or Preset not idle. Fix: `menu_loadSaveOkRetry` holds a refused OK and replays it at `menu_pollPresetStatus()` when idle (`MENU_LS_OK_ATTEMPTS` = 4). New DEV trace stage `'k'` records each click's outcome. **Fix 3: Playing Pattern timing drift after a Load into the playing Scene (§9).** `pat_initScene(scene)` writes Normal defaults (length 16) into the resident region before the file data arrives; `seq_refreshTrackEffectiveParams()` picks up those defaults immediately, so a track with non-default scale/length advances at the wrong rate. Fix: `filesystem_patternRealignPlayingTracks(scene_mask)` calls `seq_realignTrackToMasterClock(track)` for each track whose played Scene is in the mask, at every site where a Pattern replacement ends (Scene Load phase 52, Pattern Load phase 14, Bank Load phase 17 empty Scenes). **Fix 4: Bank replace Save kept old children (§13, B3).** `filesystem_requestSaveBank()` set `op_bank_save_written_mask` and `op_bank_scene_empty_mask` before `filesystem_start()`, which cleared them. Fix: set after `filesystem_start()`. Also fixed `op_bank_cwd_at_parent` for a removed child visited before any written one. Replace Save now deletes non-selected children; Merge Save leaves them. **Fix 5: Boot notice stalled audio (§14.3).** `menu_drainAutosaveBootNotices()` called `lcd_waitForIdle()` twice per overlay after audio start, causing +63 underruns. Fix: `menu_lcdOverlayRoom()` never waits after audio starts; draws only when LCD queue has room. Notice text changed: "AutoSave / bank load" → "Last Bank / loaded". **Fix 6: Background budget (§14.4).** `BACKGROUND_CPU_BUDGET_US_PER_MS_PLAYING` 25 → 30 µs/ms (3 % while playing). **`FS_OS=1` retest with all fixes (§12):** device run clean — OK presses work (3 refused, all replayed and accepted within 70 ms), no stumble, longest filesystem pass 740 µs (same as `-O2`). Still off by default pending user decision. **Load provenance check (§15):** Scene and Pattern Loads hold at power-off (`.hcnames` refreshed flag written within the Load). Kit Loads commit on page exit (intended design, confirmed by user). No regression.

**Measurements (end of session):** Flash 714,980 B (headroom 38,684 B) with `FS_OS=0` default; 678,740 B (headroom 74,924 B) with `FS_OS=1`. ITCM unchanged at 15,976 B. SRAM1 `.bss` unchanged (`.data` +4 B alignment). `FS_OS=1` with all P3 fixes: 680,384 B, device-tested clean but off by default.

- **Find here**: [097_SESSION_HANDOFF_LOG.md](097_SESSION_HANDOFF_LOG.md),
  `REPOSITORY_LAYOUT.md` (MenuLabels.c, menuPages, archive/som/),
  `MENU_UI_SPEC.md` (menuStaticPages, label pools, OK retry),
  `FILESYSTEM_SPEC.md` (Bank Save mask fix, Pattern realign, safe text write, boot notices),
  `DEV_MODES.md` (trace stages 'f' and 'k', filesystem pass probe),
  `INSTRUMENTS_DSP_REFERENCE.md` (ParamDescriptor 20 B, label indexes),
  `EFFECTS_BUS_REFERENCE.md` (EFFECT_ROW label id arguments),
  `STORAGE_SRAM_MANIFEST.md` (flash 714,980, headroom 38,684).

### 098 — Scene Switch Corrections (2026-11-18)

Session 098 made Scene changes inaudible when switching to an identical Scene, and routed Scene and Pattern Loads through the Scene 17 background machine so playback is never disrupted by an in-place write. Branch `dev-ph7-alkaline`. Two implementation phases (P1 and P2) plus an assessment with two fixes. Device matrices remain.

**P1 — Per-track identity-based Scene switching (T1).** The Scene change executor (`menu_perfSceneChangeExecute()`) now runs four steps: decide, carry, switch, apply. `preset_sceneSwitchKeepMask(target, &effect_same)` compares each track and its voice slot between the Scene the track plays and the target, using shared X-macro field lists (`PRESET_TRACK_REGION_FIELDS`, `PRESET_SLOT_SETTINGS_FIELDS`, etc.) that are also used by the Scene 17 copy functions; three `_Static_assert`s fire when a struct gains a field. Per-track step comparison uses `pat_rawReadBlock()` content, not pool addresses. `preset_prepareSceneSwitch()` copies `morph_interpolation[]` of kept slots into the target and retargets the Morph worker (`presetMorph_retargetScene()`). `seq_selectActivePattern()` now takes `keep_mask` and `effect_same`: changed tracks get reset (`seq_resetTrackForSceneChange()`), realign (`seq_realignTrackPosition()`), Colloid change mark, trigger drop and MIDI note-off; kept tracks are untouched. The FX sequence realigns only when the Effect changed; overlays reset when the Effect or any track changed. `preset_startSceneSwitchApply()` captures LFO phases and clears step overrides only for changed slots, prepares the modulation graph selectively (`instrumentManager_prepareModulationForSlotChange()`: only bindings touching changed slots or the changed Effect are detached), and sets a masked rebind (`drumset_apply_rebind_mask`, `instrument_apply_rebind_mask`). An identical Effect is rebound (`effects_rebindSourceScene()`); a changed one is activated. The PERF double-click realign is now explicit in both `PAR_FOLLOW` branches (`buttonHandler.c`). DEV trace stage `'x'` records the keep mask, Effect decision, target/source Scenes and compare time. Host test `scene_identity` with a break proof (pool-offset compare must fail). **RAM:** +2 B SRAM1 (`drumset_apply_rebind_mask` 1 B `.bss`, `instrument_apply_rebind_mask` 1 B `.data`). **Flash (FS_OS=1):** 679,952 → 683,160 (+3,208 B); after assessment fixes: 683,728 B.

**P2 — Scene and Pattern Loads through Scene 17 (T2) and the Scene 17 LED (T3).** Scene and Pattern Loads from the Menu now go through `preset_requestBackgroundSceneLoad()` into the background machine that Bank Loads use. `pm_bg_kind` (+1 B SRAM1) distinguishes Bank, Scene and Pattern kinds. When the transport runs and a destination is a played Scene, phases 1–3 build Scene 17 and move playback there; otherwise phase 4 posts the Load directly. Phase 2 waits for copy/clear (not dropped, Q4); phase 4 starts an availability session for the destinations while running (Q5); `preset_backgroundBankLoadRunning()`/`Locked()`/`Unlocked()` stay Bank-only (Q6). Both completion callbacks end the availability session. After the Load, the user switches back manually; with P1, that switch changes only what the Load changed. The S097 P3 realign is kept as a backstop (Q3), now covering only Loads posted while stopped and the copy/clear reload job. **T3:** `menu_syncQueuedSceneLed()` fast-blinks `LED_MODE4` whenever `scene_backgroundExists()`, in every mode, in addition to the existing unlocked-Bank-load condition. **Flash (FS_OS=1):** 683,160 → 683,704 (+544 B); after assessment fixes: 683,728 B total.

**Assessment.** All entries A–Q verified against the schedule. Clean builds for both `FS_OS=0` (720,320 B, headroom 32,912 B) and `FS_OS=1` (683,704 B, headroom 69,528 B). Loop gate 86/86 exact, 58 mixer hot loops equal, 17/18 ISR/render bodies identical (one LTO layout change in `audio_check_and_render.part.0`). **F1 (defect):** a Scene switch during an in-flight Instrument or Kit apply could lose part of the rebind because the shared cursor was started with a partial mask. Fix: `if (instrument_apply_active && rebind != 0u) carry_rebind = PM_ALL_SLOTS;`. **F2 (comment):** the `buttonHandler.c` J1 comment's last sentence was wrong about deferred changes. Corrected. F3 and F5 were raised wrongly and withdrawn. After fixes: flash 683,728 B (`FS_OS=1`), headroom 69,504 B; loop gate unchanged; all 18 ISR/render bodies identical between assessed and fixed builds.

**Measurements (end of session, FS_OS=1 configuration):** Flash 684,160 B (payload in image), headroom 69,504 B. ITCM unchanged at 15,976 B. SRAM1 +3 B (absorbed by section padding). Default `FS_OS=0`: 720,320 B, headroom 32,912 B.

- **Find here**: [098_SESSION_HANDOFF_LOG.md](098_SESSION_HANDOFF_LOG.md),
  `MODULE_INTERCHANGE_SPEC.md` (Scene change execution, background Load),
  `FILESYSTEM_SPEC.md` (Scene 17 for Scene/Pattern Loads, realign backstop),
  `PATTERN_DYNAMIC_STACK.md` (§6.6 per-track switch),
  `MENU_UI_SPEC.md` (Scene 17 LED, PERF double-click realign),
  `STORAGE_SRAM_MANIFEST.md` (3 new bytes, flash 684,160),
  `DEV_MODES.md` (trace stage 'x').

### 099 — Chopped PWM Waves, Advanced BBD Chorus Types, AutoSave Trace Starvation Fix (2026-11-19/20)

Session 099 delivered chopped PWM waves (R-S, then narrowed; REx tried and removed by ear), two Advanced instrument types with an Alpha Juno BBD chorus, PWM Sin removal across all engines, the Advanced types' Effect page (fx/dpt/rte/mix), chorus simplification, step-editing UX improvements, and a critical AutoSave trace starvation fix. Branch `dev-ph7-alkaline`, HEAD `85c24c7c`. Device-tested for P1 chop and chorus acceptance (cycle probes on `SD_CARD_ADV/`); AutoSave fixes confirmed on device (`SD_CARD_ATS_3`, `SD_CARD_ATS_4`).

**P1 — Chopped PWM waves and the Advanced BBD chorus.** Five firmware phases (P-A through P-E) plus offline audition. **P-A (offline):** `tools/plots/gen_pwm_tables.py` extended with chop tables (`oscChopTables.h/.c`: `oscChopCurveRs[1024]`, gate gains, DC/level/release tables per pos). Audition renders (`render_chop_audition.py`) for R-S and REx at multiple frequencies and positions. **P-B (Alkaline R-S/REx):** fused ladder mode 5 (`DiodeLadder_renderB2OscChop()`, `Alkaline_renderChop()` in new `AlkalineChop.c`). `ALK_PWM_WAVE_COUNT` 5 (Saw Sqr Tri R-S REx). `DiodeLadder.o` and `AlkalineChop.o` compiled `-fno-lto` to prevent Drum loop regressions. Mode 5 cost: 262.8 per sample (≤ 263.7). **P-C (Colloid R-S/REx):** `col_chopDcInit()` (flash) and `col_chopPairAdd()` (306 B in ITCM `.itcm.s099p1`). Two-pass `col_chopBlock()` for the six-oscillator mean and pair normalisation. `COL_PWM_WAVE_COUNT` 6 (Sin Tri Saw Rec R-S REx, before the §15.10 Sin removal). ITCM: 16,288 / 16,384 (96 B free). **P-D (Advanced Colloid `clx`):** 8th instrument type, Advanced class. Token `clx`, extension `.clx`, folder `/Instrument/ColAdv/`. Engine map (`instrumentManager_typeEngine()`) routes `clx` to the Colloid engine. BBD chorus kernel: `BbdChorus.h/.c` with five loop functions (`bbd_sideD/H`, `bbd_midA/H`, `bbd_tapB/BH`), `bbdChorus_control()`, `bbdChorus_init()`, half-rate Colloid wet (`BBD_COL_HALF_RATE`). Chorus tables: `BbdChorusTables.h/.c` from `tools/chorus/gen_chorus_tables.py`. Voice unit claimed on `cho` ≠ off via `IM_SPECIAL_CHORUS_TYPE` fixed selector. `instrumentManager_slotRight()` reads per-slot pointer table (24 B SRAM1). `ColloidVoice` +12 B (1,212 → 1,224). 64 rows, 8 pages. Host laws: CH-TAP, CH-GUARD, CH-LAW, CH-MIX0, CH-SLEW, CH-SRC, CH-HALF, CH-ALK, CH-INIT. **P-E (Advanced Alkaline `alx`):** 9th type, Advanced. Token `alx`, `.alx`, `/Instrument/AlkAdv/`. Mono-in chorus form (`bbdChorus_renderAlkaline()`), stereo output via `right[32]`. `AlkalineVoice` +76 B (564 → 640). 38 rows, MIX page with vol/pan/ton/drv plus chorus rows. Host cost: `clx-pwm6-par` 449.8, `alx` within Advanced cap. **Review follow-ups (§15):** F1 chorus cost trimmed (57.0 → 47.0 instructions/sample) with pre-pole scale fix, write-count loop termination, inlined loops, and C3 half-rate wet. F2 (Alkaline +5/block from `-fno-lto`) accepted. Colloid amp-attack minimum removed: all envelopes run plain ADSR from gate (−56 instructions/block per mode). **PWM Sin removed from all engines (§15.10):** drum family pwm list now Tri/Saw/Rec (`OSC_PWM_WAVE_COUNT` 3); Colloid Tri/Saw/Rec/R-S/REx (`COL_PWM_WAVE_COUNT` 5). Freed 2,552 B flash and 856 B ITCM. Final P1: flash 733,144 B (headroom 20,520); ITCM 15,432 B (952 B free).

**P2 — Advanced fixes after the first device round.** Input: device round on `SD_CARD_ADV/` (733,160 B DEV image). **§1 REx removed** (too close to R-S by ear): Colloid pwm list Tri/Saw/Rec/R-S (`COL_PWM_WAVE_COUNT` 4); Alkaline Saw/Sqr/Tri/R-S (`ALK_PWM_WAVE_COUNT` 4). REx curve, tables and selects deleted from generator, voices and menus. **§2 R-S narrowed:** width law changed from `oscPwmDSaw` (2.54 % floor) to `oscPwmDRec` (0.39 % floor, 4 points at pos 127). **§3 Colloid Advanced library save freeze fixed:** `menu_instrumentSaveRequestSelection()` on refusal left `editModeActive` stuck; fix applies `menu_loadSaveDropClick(MENU_LS_CLICK_REFUSED)` and retry (up to 4 attempts), same as the S097 P3 top-level fix. **§4 Device cycle numbers** from `SD_CARD_ADV/asavetrc.bin`: clx median 21,034 (p95 22,397, max 23,076); Advanced step +2,026 cycles median (instruction model holds at CPI 1.4); whole mixer 94.4 % of cap. **§5 Pos spread under LFO modulation:** simulation showed current fold law gives the best harmonic/cancellation trade-off; decision: leave unchanged. **§6 R-S low-frequency alias:** measured gate truncation as main source (−40 to −50 dB); options E–H documented; deferred. **§9 Advanced Effect page:** `cho`/`crt`/`cdp`/`cmx` renamed to `fx`/`dpt`/`rte`/`mix` with keys `fx_type`/`fx_depth`/`fx_rate`/`fx_mix`. `dpt` law: 0–2 = Juno modes (I, II, 1+2), 3–127 var→dbl continuous path. `DTYPE_0B127_FX_DEPTH` tagged dtype. **§10 Chorus simplification:** `csr` removed from clx (derived from route); `cbw`/`cdv`/`cwd` removed from alx (derived from drive/depth). Effect screen moved to page 4 (5th SELECT click). Colloid 64→63 rows, Alkaline 38→35 rows. **§11 Step editing:** screen order vel/nte/tim/fil then cdn/rol/rtm; `rfl` renamed `fil`; VOICE-mode SHIFT+step opens step edit and returns to previous subpage; held steps flash in both STEP and VOICE modes. Flash after P2: 730,232 B (headroom 23,432).

**P3 — AutoSave trace starvation and save latency.** **§0 Binding rule:** development logging/tracing must NEVER take priority over core system functions; diagnostics run only in time no core function wants; last in queue; never block/delay core work; logging builds must behave like release builds for core functions; core persistence designed against 5 s deadline. **Root cause 1 (§3):** `filesystem_tick()` ladder placed AutoSave Trace flush (diagnostic) before the AutoSave scalar writer; in a logging build the trace always had pending records (cycle probe: 16 records/1.5 s), so it took the facade in nearly every idle pass, starving the writer. Evidence: `SD_CARD_ADV_2` boot 4 had no S record; boot 3 armed but never admitted; 82–91 % of pass probes inside trace flushes. **Fix 1 (§4, commit `a0ebcf08`):** moved both diagnostic flushes to the end of the `filesystem_tick()` ladder, after every core claimant. **Root cause 2 (§9):** even with fix 1, a save took 13–14 s (5 s debounce + 3.7 s CRC validation at 128 B/tick + 4.8 s copy). **Fix 2 (§9.1, commit `dd81f19c`):** `AUTOSAVE_CRC_BYTES_PER_TICK` 128→512; validated-winner cache kept after clean drain (skips re-validation on continuation); `AUTOSAVE_WRITER_INTERVAL_MS` 5,000→2,000. Device confirmed: cache worked (0 ms validation), but save still 14.2 s due to SD poll rate. **Root cause 3 (§10.3):** trace flush still blocked writer between edits (held facade for hundreds of ms); SD driver polled 16 bytes per main-loop pass; phase 56 mask scan walked 30,848 bits one at a time under 50 µs cap. **Fix 3 (§10.4, commit `dd81f19c`):** `filesystem_coreSavePending()` gates trace flushes (no flush starts while any save is pending); `AUTOSAVE_DRAIN_POLL_BUDGET_US 1000u` full-rate SD polling loop for core storage ops; `autosave_maskByteClean()` skips clean mask bytes in phase 56; debounce 2,000→1,000 ms. Expected: edit→durable ~2 s (from 14.35 s). **§11 VOICE step-edit return page:** `menu_getMenuIndex()`/`menu_restoreMenuIndex()` save and restore the cursor; `bh_voiceStepEdit` stores cursor+1 on open, restores on last release. Flash after P3: 730,936 B (730,952 on disk).

**Bug fixes:** Colloid Advanced library save freeze (menu refusal left editModeActive stuck); AutoSave trace starvation (diagnostic flush ahead of core writer); AutoSave save latency (128 B CRC chunk, 5 s debounce, single SD poll); VOICE step-edit return to wrong subpage.

**Measurements (end of session):** Flash 730,296 B (after P2 §9; 730,936 B after P3). ITCM 15,432 / 16,384 B (952 B free). SRAM1: `ColloidVoice` 1,224 B, `AlkalineVoice` 640 B (both inside 1,264 B slot). `sizeof` unchanged for union slot. `instrumentManager_rightBlock[6]` 24 B .bss. DTCM: voice units claimed from existing arena (no new RAM). Advanced Colloid device median 21,034 cycles/block (p95 22,397). Whole mixer 94.4 % of 97 % cap.

- **Find here**: [099_SESSION_HANDOFF_LOG.md](099_SESSION_HANDOFF_LOG.md),
  `COLLOID_MODULE_REFERENCE.md` (R-S chop, clx type, amp-attack removal, pwm Sin removal),
  `ALKALINE_MODULE_REFERENCE.md` (R-S chop, alx type, mode 5, chorus),
  `INSTRUMENTS_DSP_REFERENCE.md` (Advanced types, engine map, chop loops, chorus kernel, PWM Sin removed),
  `EFFECTS_BUS_REFERENCE.md` (voice-unit claim on cho, FxBuffer rule exception),
  `EFFECTS_MODULES_DSP_REFERENCE.md` (BBD chorus kernel, Advanced Effect page),
  `CPU_USE_DSP_AUDIT.md` (chop costs, chorus costs, Advanced device probes, PWM Sin removal),
  `MENU_UI_SPEC.md` (Advanced pages, fx/dpt/rte/mix, step edit screens, VOICE step edit),
  `FILESYSTEM_SPEC.md` (Advanced type keys, nested save fix, AutoSave trace rule),
  `DEV_MODES.md` (AutoSave trace starvation rule, diagnostic priority),
  `STORAGE_SRAM_MANIFEST.md` (flash 730,296, ITCM 15,432, voice sizes),
  `MODULE_INTERCHANGE_SPEC.md` (engine map, Advanced type registry, chorus writer).

### 100 — Space Delay/Echo Rewrite: Background Noise Fix, Loop Band-Pass, Side Allpass, Stereo Taps, Hold Crossfade (2026-11-20/21)

Session 100 investigated and fixed the background noise from the Space Delay/Echo, then rewrote both types' signal paths. Branch `dev-ph7-alkaline`. Two phases: P1 (noise investigation and first fix attempt, rolled back) and P2 (the full Delay/Echo rewrite, implemented and device-tested).

**P1 — Background noise investigation and first fix (rolled back).** The user reported a constant hiss with all voices muted and nothing sent to the FX bus. Investigation found the firmware path was exact digital zero everywhere except the Effect: the Space Delay and Echo injected a tape hiss into their feedback loop whenever `deg` > 0 and `fbk` > 0 (S095 P1 D5). The hiss was additive (not signal-dependent), so an empty tape played noise forever and kept the stopped-transport idle from engaging. At `deg` 64 / `fbk` 50 it sat at −71 dBFS RMS; at `deg` 127 / `fbk` 60 it self-oscillated at −19 dBFS. `deg` also raised the small-signal loop gain by up to 2× via its makeup (1/(1+2g) vs 1/drive), moving unity from `fbk` 100 to `fbk` 50. Three fixes were designed, built and measured on the host: **A** (modulation noise: `*(makeup + nz)` instead of `*makeup + nz`, exact zero with no signal), **B** (hiss envelope scaled by playback level), and **D2** (`makeup = 1/drive`, keeping unity at `fbk` 100). The user chose A + D2 + H1 (a 30 s `hld` decay). All three were implemented and passed all host gates. **Then D2 was withdrawn** after the user found that high feedback no longer built to saturation: D2's lower makeup divided the saturated ceiling by the drive. The `hld` law was also replaced. These changes were then rolled back entirely in favour of the P2 rewrite.

**P2 — Delay/Echo rewrite.** A complete redesign of the Delay and Echo loop, rows, and output. Nine source files changed (+1,447/−440 in the initial diff, then step 6 changes on top). Three revisions of the plan, the third built and measured in a scratch worktree before application. The user listened to the first build and requested six changes (step 6): `ton` bipolar, `wid` slower near the top, page reorder, `str` bipolar, `hld` crossfade (50 ms), `dck` doubled, and the Echo's `spr` darkening bug fixed.

**The loop, as built.** Both channels: heads → output (`str`); loop input (Delay: mid/side with the `xfb` allpass; Echo: the head at `tim`) → playback LP (tape speed, O8, `spr` darkening) → TPT SVF band-pass (`ton`/`wid`) → drive × kb → cubic clip → makeup → record LP → int16 record with `deg` bit reduction. The band-pass and shaper are only in the loop; heads and taps are clean reads.

**Key design changes:**
- **`ton`/`wid` band-pass (§4.2):** a division-free TPT SVF band-pass replaces the old `ton` one-pole LP/HP. Room 10 Hz – 21 kHz (11.04 octaves around 458 Hz). `ton` bipolar (`DTYPE_PM63`): 0 with `wid` 127 cuts nothing; + cuts lows (up to −8.8 dB at 100 Hz); − cuts highs. `wid` width from 0.18 octaves (Q 8) to 11.04 octaves. No sub-audio passes, so the loop never latches onto DC.
- **`xfb` side allpass (§4.3):** the rotation cross-feed is replaced by a first-order allpass on the side signal only. Mid always passes untouched; the allpass flips the side's phase above a turnover frequency that `xfb` sweeps from 22 kHz (0) to 5 Hz (127: true ping-pong, same polarity). A mono fold keeps its level at every `xfb`. The loop's gain is exactly `fbk` at every frequency.
- **`str` replaces `hed` (§4.4):** bipolar (`DTYPE_PM63`). −63 = mono, 0 = one head a side, +64 = two taps in the stereo field (Delay) or wider M/S (Echo). The taps sit at ⅓ of the way between the two heads and move with `spr`.
- **`hld` follows `fbk` (§4.5):** rows ≤ 30 hold, 64 neutral, >80 rise. The held loop runs linear (no cubic, no `deg` drive/bit reduction, playback LP open). A 50 ms crossfade (`SPACE_HOLD_XF` 69 blocks) ramps input, loop gain, shaper, and read delays per frame, eliminating clicks that the first build had.
- **`deg` (§4.7):** no noise (the hiss is removed). Drive ×1..×6 with equal-amplitude makeup at −12 dBFS. Bit reduction from 16 bits at row 63 to 8 bits at row 127. Exact zero with no input.
- **`wow` (§4.6):** depth is pitch (0–2 %), independent of `tim`. Wow 0.5–2.5 Hz, flutter 6–12 Hz, drift random walk. Applied after the 150 ms glide.
- **`xfb` doubled:** 127 is a full L/R swap, true ping-pong.
- **`wow` doubled:** ±1 % of D (was ±0.5 %).
- **`dck` doubled (§4.10):** `dck` = 2 × row/127, shared across Delay/Echo/Reverb.
- **`spr` darkening (§4.8):** the Delay loop that runs ahead of `tim` gets its playback LP × (1 − 0.3 × spread × wid/127). An Echo darkening bug was fixed in step 6.
- **Hermite heads (§4.9):** measured at +35–39 per frame, over the cap. Linear heads kept.
- **Row order:** Delay: `tim fbk ton wid | xfb spr str wow | deg dck hld rev`. Echo: `tim fbk ton wid | spr str wow deg | dck e>r bln dcy | lsh hsh rtg`.
- **Why feedback did not build (§2):** DC latch-up (no low cut below `ton` 0), frozen high-pass, `spr` + linear `xfb` cancellation. This also explained S100 P1b's regression.

**Files changed:** `SpaceEffect.c` and `.h`, `SpaceParameters.c` and `.h`, `EffectsManager.c`, `menu.h`, `MenuLabels.c`, `tools/dsp_test/modules/space.c`, `tools/dsp_test/Makefile`.

**Stored data:** no migration (standing rule). Rows moved twice (revision 3, then step 6). `.fx` files: `*_heads` keys ignored; new keys load defaults. FX lane 11 → `str`. MIDI Learn on `*_heads` no longer resolves. AutoSave bytes at old indices play other rows on first boot.

**Measurements (end of session):** Flash 732,536 B (headroom 21,128 B, +1,600 on `6dc13b69`). ITCM unchanged 15,432 B. Space header 392 → 424 B (inside fixed 448 B prefix). `SpaceRuntime` 88 → 96 B (limit 100). Echo stack +128 B. Delay 234.5 instructions/frame (cap 252.0); Echo 205.5 (cap 210.5); Reverb unchanged 189.5. Host laws: 51 lines pass, 0 failures; 12 break builds caught (lin2, xfb, mono, band, hold, deg, wow, str, dark, holdxf, wid, dck). Whole host suite: identical to `6dc13b69` baseline (only pre-existing failures).

- **Find here**: [100_SESSION_HANDOFF_LOG.md](100_SESSION_HANDOFF_LOG.md),
  `SPACE_GROUP_EFFECTS_MODELLING_REFERENCE.md` (rewritten: loop, band-pass, side allpass, stereo, hold, deg, wow, spr darkening),
  `SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md` (rewritten: rows, pages, registry, parameter map, host laws, break builds),
  `EFFECTS_BUS_REFERENCE.md` (R13 unchanged; ducking depth doubled),
  `MIXER_SYSTEM_DSP_REFERENCE.md` (dry-path stale text corrected: S088 P1 and S094 P2 §22),
  `STORAGE_SRAM_MANIFEST.md` (flash 732,536, header 424 B, SpaceRuntime 96 B).

### 101 — CPU Investigation and Reduction, Flash Savings, Spc Voice Chain Spatializer (2026-11-21/22)

Session 101 investigated the Bank 076 Scene 5 CPU load (widget 99 %), delivered foreground and DSP fixes, reduced flash by 66,848 B, reduced worst-case CPU to fit the 144k cap, and added the Spc stereo spatializer voice chain with a TPT low-pass for Cymbal/HiHat. Branch `dev-ph7-alkaline`. Four phases: P1 (CPU investigation, foreground fixes, probe extension, half-rate Alkaline chorus), the flash reductions (F1/F3/F4), P2 (CPU reductions, package P with A2q), and P3 (the Spc chain and LP1).

**P1 — CPU investigation and foreground fixes.** Bank 076 Scene 5: mixer 146.4k (93.4 %), widget 99 %. Six slots (`tkt drm alx clx col hat`), two Advanced with chorus, the Delay, compressor on. Root cause of unresponsive buttons: 1 ms busy SD poll (`AUTOSAVE_DRAIN_POLL_BUDGET_US`) ran unconditionally for trace flushes, stretching worst passes to 19.5–24 ms; panel debounce needed three samples at that cadence, so a press needed ~60 ms. **B1:** `filesystem_drainPollEligible()` gates the SD burst — trace flushes get it only while a core save is pending or Load/Save waits; Flush Finish checks `afatfs_isFlushed()` (new AsyncFATFS read-only predicate: `cacheDirtyEntries == 0 && !cacheFlushInProgress`) and exits early. **B3:** `timebase_serviceFrontPanelInput()` scans buttons after every render commit (`FP_DUE_SCAN`/`FP_DUE_SERVICE` flags replace the counter); endless pots stay on the main-loop cadence; owed scans not served back to back (preserves debounce timing). **B2 not built:** measured analysis showed save already at lower bound ~6 s at 93 % load; would lengthen saves. **D1:** Advanced Alkaline BBD chorus at half rate (`BBD_ALK_HALF_RATE`): split write (`bbd_alkWH`, 17/pair) and tap (`bbd_alkTH`, 33/pair) loops remove stack spills; −12 instructions/sample, ~0.45–0.55k/block; bit-identical to one-loop form (verified on 20,000 random blocks). Host laws CH-AHALF, CH-GUARD extended, CH-ALK adapted; 4 breaks caught. **S1:** per-slot and per-section maxima arrays (84 B, logging builds only), outside-mixer span measurement (`mixer_probeNow()`/`mixer_probeOutside()` in `main.c`), 15 new trace records per window. Device (`SD_CARD_S101`): widget 99→96–97 %, worst pass 19.5–24 ms→6.5 ms, no `filesystem_tick()` ≥ 1 ms. Final P1 image: 733,548 B, ITCM 15,432 B.

**Flash reductions (F1/F3/F4, logged in `S101_IMPLEMENTATION.md`).** **F1:** `FS_OS ?= 1` default (filesystem at `-Os`); −36,896 B; `make all FS_OS=0` builds `-O2`; `FS_OS_BUILD` keeps hot helpers at `-O2`. **F3:** stock wave tables merged into `stockTableRows[31][1024]` (tri 0..10, rec 1..10, saw 1..10); `sawTable`/`recTable` are row-pointer macros; level 0 lifted to 1 at saw/rec table choices (tri and Alkaline square keep level 0). `osc_setFreq()` three cases folded into one. Archive copy `tools/plots/archive/stock_tables_s100.c`; law STOCK-ROWS + break; CO-PWG 0 failures; AL-O adapted. −4,096 B. **F4:** built-in transient tables (`transientTables.c`, 12 × 2,205 int8) moved to `SD_CARD/samples/LXR*.wav` (12 mono 16-bit 44.1 kHz files, bit-exact `value << 8`). `transient_calcClickBlock()` removed; `TRANSIENT_USER_FIRST` 2; needs `Load:[Samples]`. −26,460 B. **Image:** 733,548 → 666,700 B (−66,848 B); ITCM 15,432 → 15,424 B.

**P2 — CPU reductions: package P (with A2q in place of B3).** Target: 144k cycles/block cap. The S1 probe on the device (`SD_CARD_S101_P2`) attributed the per-slot and per-section costs. **Q-C9:** `MIXER_PROBE_MAX 0` in `config.h`, S1 maxima behind it (−816 B flash, −76 B logging RAM). **A1:** `modNode_controlBlock()` runs the full slot control (target restores, velocity, LFO dispatch) every other block, all slots together; dirty velocity bits and LFO bits force re-apply in between; `modNode_ctlState` (1 B) + `instrumentManager_lfoDirty` (1 B); device −3.0k (control 6.76k→3.78k). Laws A1-CTL 1–4 + LF6. **E1:** `mixer_addFxReturnToOutput()` per-block constants (`lastKL/R`, `deltaKL/R` pre-scaled by 8,388,352), `mixer_floatToMxScaled()`. **CL5:** `col_svfControl2()` two-block filter coefficient ramps, `col_svfCarry()` block between; both filters same block (CO-RTE fix); −0.29k per Colloid-engine voice. **A2q:** `TKT_CTL_BLOCKS 4`, one layer's control per block, `TktLayer.envMul` for exact per-block exponential decay, `tkt_layerCarry()` for the blocks between; TetraktVoice 1,064→1,080 B inside 1,264 B reserve; −1.2k device per Tetrakt. **B1 (sub-block):** `TKT_SUB_BLOCK 8`, tone coefficients held at sub-block centre, −0.6k per Tetrakt. **Built then reverted:** E5 (Delay two passes: bit-exact but +1.5k device regression from pipeline stalls in split loops), A3 (effects_service stagger: only −0.1k device), A5+E2 (send adds + float bus: +0.6k device regression, FPU pressure), CL1 (staggered oscillator control: cost more than saved from register pressure), CL3 (noise half-rate: reverted by user decision — small saving for real sound change). **Not built:** CL2 (no polynomial meets S1 on |z|≤3), CL4 (needs CL1 two-loop form), CH1 (shortest delay under guard rule minimum). Device test (`SD_CARD_S101_P2_2`): every measured Scene ≤ 144k — Scene 5 140.4–143.7k, 4 Tetrakts+2 Advanced Colloids 143.3k, 4 Colloids+2 Advanced Colloids 140.9k. Final P2: flash 668,532 B (+1,832 on baseline 666,700), ITCM 15,424 B, +2 B statics (A1).

**P3 — Spc voice chain spatializer.** Third `chn` value (`VOICE_CHAIN_SPACE 2u`) on Drum, Snare, Cymbal, HiHat. Replaces transient, post-chain drive and SRR with a stereo spatializer in the Tetrakt's S1 law. New `voiceSpace.c/.h` (`-Ofast -fno-lto`). **VoiceSpace** 80 B per voice inside the pinned 1,264 B reserve. Mirrored ring 2,176 + 32 = one FxBuffer voice unit. Form E: both taps interpolated; linked loops space 48/54 a sample, within gates ≤ 49/≤ 57. Time law exponential 1.0–49.3 ms, feedback ±0.97, spread 0–127. Five cells: `tim`/`fbk`/`spr` on click sub-page, `spt`/`spc` on mix page. `chn` not automatable (`ROW_SELECT_ONOFF_FIXED_SPECIAL`). **LP1 (Cymbal/HiHat):** TPT SVF LP replacing ZDF LP in every chain, labelled `LP`, same list position. 29+3 instructions/sample with no division (ZDF was 101+3 with 3 VDIV). Output cubic corrected: 0.1340 (not 0.1384 from proposal). Engine changes: transient guards now `== VOICE_CHAIN_DEFAULT`; Cymbal/HiHat Snp guard `!= VOICE_CHAIN_DEFAULT` (was `== WAVEFOLDER`). LTO effects: `busComp_processBlock` inlined, `mixer_addVoiceInt16ToOutputAndFx` out of line; +1 instruction on SRR (10→11), transient read (14→15), mono send (40→41); four attempts to fix all reverted. Host laws: SP-RING, SP-TAP, SP-FB, SP-DC, SP-DRY, SP-GAIN, SP-MIN, SP-MIX, SP-NOUNIT, LP1-RESP, LP1-STAB; 2 breaks caught. CO-PWG intermittent failure (3/30, same at HEAD). Flash: 668,532→673,576 (+5,044 B). ITCM, .bss unchanged. 0 new RAM allocation.

**Bug fixes:** B1 (SD poll burst rule mismatch: comment said trace gets burst only while core save pending, code didn't enforce it); B3 (panel debounce cadence destroyed by long main-loop passes); `col_svfControl2()` CO-RTE alternating-filter fix; Cymbal/HiHat Snp guard broadened for Spc chain.

**Measurements (end of session):** Flash 673,576 B (headroom 80,088 B). ITCM 15,424 / 16,384 B (960 B free). DTCM statics 4,392 B. FXBUF margin 3,776 B. `runtime_slots` 7,584 B (reserve pinned 1,264 B). DrumVoice 712 B, SnareVoice 532 B, CymbalVoice 588 B, HiHatVoice 600 B. TetraktVoice 1,080 B, ColloidVoice 1,220 B. CPU: Scene 5 140.4–143.7k (widget ~89–92 %), 4 Tetrakts+2 Advanced Colloids 143.3k, 4 Colloids+2 Advanced Colloids 140.9k, all ≤ 144k cap. Host suite: 95 breaks caught; only pre-existing failures (voice_control 14, alkaline AL-OD0, CO-PWG intermittent).

- **Find here**: [101_SESSION_HANDOFF_LOG.md](101_SESSION_HANDOFF_LOG.md),
  `INSTRUMENTS_DSP_REFERENCE.md` (Spc chain, LP1, transient list, stock tables),
  `MIXER_SYSTEM_DSP_REFERENCE.md` (SRR predicate, mixer loop changes),
  `ALKALINE_MODULE_REFERENCE.md` (half-rate chorus BBD_ALK_HALF_RATE),
  `COLLOID_MODULE_REFERENCE.md` (CL5 filter stagger),
  `TETRAKT_MODULE_REFERENCE.md` (A2q layer control, B1 tone sub-block),
  `CPU_USE_DSP_AUDIT.md` (S101 device measurements, half-rate chorus, worst-case estimates),
  `EFFECTS_MODULES_DSP_REFERENCE.md` (BBD chorus half-rate forms),
  `MENU_UI_SPEC.md` (Spc cells, labels, chn not automatable, panel scan cadence),
  `FILESYSTEM_SPEC.md` (FS_OS=1 default, samples/ folder, SD poll burst rules),
  `DEV_MODES.md` (MIXER_PROBE_MAX, S1 probe records),
  `STORAGE_SRAM_MANIFEST.md` (flash figures, voice sizes, RAM changes),
  `MODULE_INTERCHANGE_SPEC.md` (panel scan, voice chain Spc).

### 102 — Chromatic Keyboard Overlay (2026-11-22/24)

Session 102 added a chromatic keyboard overlay on SHIFT+BAR `<`/`>` from any mode. SEQ1..16 become a 16-note chromatic keyboard on the selected track; black keys lit; ±3 octaves via BAR `<`/`>`; BAR LEDs show the octave; each key uses the trigger type (`pb<`/`pb>`) set for the entry BAR in SHIFT+REC; held keys sustain through `midiNoteMode_noteOn/Off` (Fix 1); recordable; one brief pulse per note played by the active track; SHIFT+BAR again leaves. Branch `dev-ph7-alkaline`, base `8ca780d1`. Two builds: first build `ef3d3802`, then Fix 1 (uncommitted, built).

**P1 — The keyboard.** `buttonHandler.c`: `bh_chroma` (10 B `.data`: `which`, `octave`, `track`, `key`, `keyMask`, `barMask`, `pulseKey`, `pulseEnd`), `bh_chromaNotes` (18 B `.bss`, Fix 1: `noteTrack`, `noteChannel`, `keyNote[16]`). SHIFT+BAR `<`/`>` toggles the overlay from any mode; the press is taken before every other routing. SEQ1 = C, chromatic up; middle C = internal 60 (`C5`). Black keys (SEQ 2, 4, 7, 9, 11, 14, 16) always lit. BAR `<`/`>` without SHIFT step the octave −3..+3; BAR LEDs: middle = both, above = `>` only, below = `<` only. The octave is static (0 at boot, kept across exits, never saved). The track is `menu_getActiveVoice()` at the moment of the press. Keys in `keyMask` are removed from `buttonHandler_seqHeldMask()`, preventing knob edits from becoming held-step automation.

**Fix 1 (2026-11-24) — single types held as MIDI notes.** The first build fired single types through the overlay engine's one-shot trigger, so a Colloid did not hold. Fix 1 changed single types to call `midiNoteMode_noteOn(track, channel, note, 0, note, velocity, 0)` on press and `midiNoteMode_noteOff()` on release, the same path a received MIDI note-on/off takes. A Colloid on its own channel now holds and plays paraphonic intervals, exactly as from a MIDI keyboard. Flam and roll types keep the overlay engine with the MIDI note-off rule (roll stops, flam keeps its main). Each key remembers its note, track and channel; octave changes while holding still release the right note-off. Exit and event-ring overflow send note-offs for every held key.

**Owned-LED composite (§4).** `led_ownedShow(seqBits, bar1, bar2)` / `led_ownedRelease()` in `ledHandler.c`: compute physical bits of STEP1..16 and BAR2 (chain) into `dout_ownedMask[]/dout_ownedData[]`, take SW43 (BAR1) GPIO with `dout_setSw43Owned()`. `din_dout_exchange()` sends `(outputData & ~ownedMask) | ownedData`. All LED layers (base, chase, blink, flash, pulse, fast blink) run underneath; exit shows the mode's display with no repaint.

**Note watch (§5).** `voiceControl_watchTrack` / `voiceControl_watchNote` (2 B SRAM1) in `MidiVoiceControl.c`: written at `voiceControl_enqueueTriggerLocked()` (under PRIMASK); taken by `voiceControl_noteWatch(track)` from `buttonHandler_chromaPulseService()`. Every trigger enqueued for the selected track inverts its key once for 50 ms. Notes outside the 16 visible keys show nothing. Placed at the enqueue, not the fire, to keep `mixer_calcNextSampleBlock` and `audio_check_and_render` hot loops byte-identical.

**Measurements (end of session):** Flash 674,520 B (+944 B over HEAD before S102; headroom 79,144 B). ITCM 15,424 B (unchanged). SRAM1 +41 B (approved 2026-11-24). Mixer hot loops: 41 equal. `audio_check_and_render`: 9 control-rate loops 1–4 instructions longer (LTO data layout change, open). No DSP file changed.

**Device tests:** first build tested — did not hold notes (§11 cause). Fix 1 not yet tested on the device.

- **Find here**: [102_SESSION_HANDOFF_LOG.md](102_SESSION_HANDOFF_LOG.md),
  `MENU_UI_SPEC.md` (chromatic keyboard overlay, owned-LED composite, SHIFT+BAR),
  `PERFORMANCE_RECORD_SPEC.md` (keyboard as third overlay user, BAR transpose while keyboard up),
  `MODULE_INTERCHANGE_SPEC.md` (buttonHandler keyboard APIs, ledHandler owned composite, MidiVoiceControl note watch),
  `MIDI_SPEC.md` (MidiNoteModes: keyboard as second caller),
  `STORAGE_SRAM_MANIFEST.md` (flash 674,520, +41 B SRAM1).

### 103 — Katran Drone/Noise Synth, Short-Label Merge, Colloid Mono Filter Balance and Paraphonic Release Hold (2026-11-24)

Session 103 delivered the Katran drone/noise synth (the eighth instrument type, Basic class), a 26-id short-label merge, a stereo-rotation output stage, a bipolar width law with a no-collapse default, Colloid mono-route filter balance/serial-parallel controls, and a paraphonic release hold. Branch `dev-ph7-alkaline`. Six phases: P1 (the full implementation, stopped at the CPU gate), P2 (bug fixes, the dual full-rate/half-rate core pair, the short-label merge), P4 (cores A/B rename, stereo rotation, CPU cut to 363.3), P5 (`wid` bipolar with no-collapse default, 366.6), P6 (Colloid mono `spr`/`mot` filter balance and paraphonic release hold). Built and host-tested; not yet device-tested.

**P1 — Katran code implementation.** The eighth type: `INSTRUMENT_TYPE_KAT`, token `kat`, extension `.kat`, folder `/Instrument/Katran/`. Basic class. A dual feedback core after the TORCIDO noise-synth patch: exciter OSC A → TORCIDO (cubic + tube) → resonant loop filter F1 (TPT SVF) → low-cut F2 → 2,048-sample delay ring in one FxBuffer voice unit per core. OSC B rings each core's output. Stereo: two cores rendered independently, mixed through a stereo matrix. Arena read form: either or both oscillators read the DTCM FxBuffer arena as a raw 1,024-sample window (`src` selector: off/A/B/AB), with DC block, damping low-pass, level guard. `run` control: 127 = on (drone), 0–126 = off with decay 0.25–60 s. Kick: any trigger re-arms the run gain, injects a burst scaled by velocity, and at high `kik` swells the feedback. Two free-running chaos envelopes (CE1 → amplitude, CE2 → filter cutoffs), never reset by triggers. 8 new source files in `Core/DSP/Instruments/Katran/`, 2 generators in `tools/katran/`, host module and CPU script. Integration into InstrumentManager (27 changes), FxBuffer (`fxbuf_arenaView()` read-only accessor), menu, Makefile. 57 descriptors (36 own + 21 platform), 8 pages, indices 60–63 reserved for the later insert effect. Two voice units per Katran (the per-slot cap). **CPU at P1:** 534.7 instructions a sample, **over the 380 gate**. L1 (F3 to one-pole tilt) applied, still past the 395 stop line. Stopped per the schedule's rule. Assessment (§16) found bugs B1–B4 and savings O1–O6, recommended the dual full/half-rate option (K3-variant).

**P2 — Bug fixes, the dual full-rate/half-rate core pair, the short-label merge.** **B1:** delay read negative-index extrapolation fixed with Q16 fixed-point position (`pos = ((w + n + KAT_RING) << 16) − Tq`; integer-only, fixes B1 and applies O1). **B2:** PWM D sum wrapping fixed (halved `>> 1` before int16 store). **B3:** arena store wrapping fixed (`kat_osat16()` saturation). **B4:** re-arm ceiling (`min(newGr, 1)` before `grStep`). **B5 (new):** PWM D phase across sync reset (`q −= ph` before `ph = 0`). **The migration:** core R (later renamed B) runs at half rate (16 samples a block at fs/2): its delay, OSC A copy, TORCIDO/F1/F2 loop and ring write; output interpolated 2× into `right[]`. Core L (later A) unchanged at full rate. One `always_inline` body per loop, one `noinline` function per core. Applied O1, O3, O4 partial, O5. CPU estimate: ≈ 395–400 instructions a sample. **Short-label merge (S103 P3):** Tiers A–D: 26 ids removed (249 → 223 of 256). Tier A: 5 exact duplicates (`SHORT_FXR`→`SHORT_RTE`, `SHORT_FXM`→`SHORT_MIX`, `SHORT_MODE`→`SHORT_MOD`, `SHORT_ROLL`→`SHORT_ROLL_RATE`, unused `SHORT_EG2`). Tier B: 10 Katran labels reused existing ids. Tier C: 6 synonyms across engines (Space decay `dcy`→`dec`, CrumpBit length `lng`→`len`, Tetrakt space `stm sfb sdt sto`→`tim fbk dtn ton`). Tier D: 5 Colloid filter-envelope labels (`fat fde fsl fre fam`→`atk dec slv rel amt`). Three host laws (KA-DLY, KA-RANGE, KA-HALF) with two break builds.

**P4 — Cores A/B, the stereo rotation, the CPU cut.** Cores renamed from L/R to **A** (full rate) and **B** (half rate). **CPU cut (no feature removed):** C1 branch-free sync reset (OSC A PWM D 56→45 core A, 57→49 core B); C2 scale folding (the 1/32768 multiplies, gains and stores folded into per-block gain products; core 101→85 A, 111→93 B); C3 output stage as one 2×2 rotation matrix (`L = P·a + Q·b`, `R = Q·a + P·b`; output 42→35). **Total: 406.3 → 363.3** all-in. At 1.485–1.53 CPI: ≈ 17.3–17.8k cycles/block, **9.3–12 % under** the 19,620 Basic share. **Rotation:** new row `kat_rotate` (`rot`, `mod` page cell 3, index 57): cores A and B sit opposite each other and turn round the stereo field at 0.01–4 Hz; `chs` jitters each turn; `wid` sets the spread. `sizeof(KatranVoice)` 1,084 B (was 1,092: dead members removed). Image 695,992 B. Mixer hot loops: 0 grew. Host laws KA-FOLD, KA-ROT with break builds.

**P5 — `wid` bipolar, a spread that does not collapse.** `kat_width` now bipolar (`DTYPE_PM63`, stored 63 = display 0). The no-collapse form changes one sign in the matrix: `R = −gR·a + gL·b`, making the rows orthogonal (a rotation of the A/B pair). The law: 0 = full spread with no collapse (default); +1..+64 = wider, still no collapse; 0→−12 = blend to the collapsing (P4) law; −12→−63 = that law narrowing to mono. `r1 = √(1 − k²·gR²)` keeps R's row at full power for every k (plain `gL` left R silent at k=0, phase 0.5). CPU 366.6 (gate 380). `sizeof(KatranVoice)` 1,100 B. Image 696,256 B.

**P6 — Colloid mono `spr`/`mot` filter balance and paraphonic release hold.** **Part 1:** In the dual-filter mono route, `spr` controls the balance between filter A (the primary) and filter B (the secondary): 0 = A only, 63 = both (bit-identical to today at `mot` 0, verified CO-MONO1), 127 = B only. `mot` morphs from serial (0, today's A→B chain) to parallel (127, both filters fed the same mono input, mixed by `spr`). The parallel mix is equal power (Q3). B's dry feed uses `monoDry = dgR/dgL` times the first drive's input (D2). The charged stereo path is unchanged (G6-2). Mono loop `col_renderSer` grew from 99 to 116 instructions/sample; all ser modes 7.1–7.2 under their par modes (G6-1). `sizeof(ColloidVoice)` 1,248 B (of 1,264 reserve). Long-view labels: "Filter / Balance" and "Filter / Ser>Par" under a mono route. **Part 2:** Paraphonic release hold. A key release defers its automation writes by 50 ms (`MNM_RELEASE_HOLD_US`). If the chord is fully released within the hold, the deferred writes are never sent — the chord rings through its release with no pitch movement. A note-on, Pattern trigger or Scene change flushes immediately. +24 B SRAM1 (`midiNoteMode_relStart[6]`). Host laws NM-HOLD1–7 with break build. `sizeof(ColloidVoice)` 1,248 B. Image 697,176 B (headroom 56,488 B). ITCM 15,424 B unchanged.

**Bug fixes:** B1 delay read negative-index extrapolation; B2 PWM D sum wrapping; B3 arena store wrapping; B4 run re-arm ceiling; B5 PWM D phase across sync reset. Colloid `tools/midi_test` stand-in for `instrumentManager_typeEngine()` (broken since S099).

**Measurements (end of session):** Flash 697,176 B (headroom 56,488 B). ITCM 15,424 / 16,384 B (960 B free). `KatranVoice` 1,100 B, `ColloidVoice` 1,248 B (both inside 1,264 B slot reserve). Katran CPU 366.6 instructions/sample ≈ 17.4–17.9k cycles/block (8.5–11.2 % under Basic). Short labels 223 / 256. MidiNoteModes SRAM1 ~2,404 B. Mixer hot loops: 0 grew across all phases. All host suites pass except pre-existing failures (voice_control 14, AL-OD0 absent golden file).

- **Find here**: [103_SESSION_HANDOFF_LOG.md](103_SESSION_HANDOFF_LOG.md),
  `KATRAN_MODELLING_REFERENCE.md` (signal path, stability, arena read, chaos envelopes, run/kick, rotation),
  `KATRAN_MODULE_REFERENCE.md` (registry, voice struct, parameters, pages, host laws, CPU),
  `INSTRUMENTS_DSP_REFERENCE.md` (8th type, engine table, fxbuf_arenaView, reserved effect rows),
  `COLLOID_MODULE_REFERENCE.md` (mono spr/mot, release hold, voice size 1,248),
  `EFFECTS_MODULES_DSP_REFERENCE.md` (short-label changes, arena read contract),
  `EFFECTS_BUS_REFERENCE.md` (arena read by Instrument),
  `TETRAKT_MODULE_REFERENCE.md` (short-label changes: tim fbk dtn ton),
  `SPACE_GROUP_EFFECTS_MODULE_REFERENCE.md` (short-label: dec),
  `CPU_USE_DSP_AUDIT.md` (Katran costs, composition),
  `MENU_UI_SPEC.md` (Katran pages, Colloid mono labels, short-label display changes),
  `MIDI_SPEC.md` (paraphonic release hold),
  `STORAGE_SRAM_MANIFEST.md` (flash 697,176, Katran 1,100, Colloid 1,248, MidiNoteModes +24),
  `FILESYSTEM_SPEC.md` (8th type token/folder).

### 104 — Tune-ups: Step Conditions, Load/Save Pot 1, MIDI Omni, DJ Mode, Tetrakt Four Track-7 Decays, Tetrakt Looped Samples, One-Shot LFO Waves (2026-11-25/26)

Session 104 delivered eight independent features across the sequencer, MIDI, menu, file system, and DSP layers. Branch `dev-ph7-alkaline`, base `d5948f59`. Eight implementation steps, an independent assessment (§12), assessment fixes (§13), and a one-shot LFO cost reduction (§14). +152 B SRAM1 (approved). Flash 706,428 B (headroom 47,100 B from base 697,176 B). Built and host-tested; device checks outstanding.

**Step 1 — Step condition `!1-` and repeat wrap fix (§1, C-1..C-12).** The condition table grows from 41 to 42 entries. `!1-` (every pass except the first) inserted at index 21; all later conditions shift by one. No migration. The repeat counter wrap (uint8_t 255→0) fixed: `seq_repeatCountNext()` wraps 255→4, preserving X:Y modulo sequences while preventing `1:-` from replaying after 256 passes. Five wrap sites, the dispatch, self-probe, and predictor renumbered. Host test `seq_conditions` with laws SC-1ST, SC-XY, SC-WRAP, SC-MAP, SC-PRED and one break build. Flash −1,772 B (Load/Save cleanup in step 2).

**Step 2 — Track-button preview and Load/Save pot 1 (§2–3, P-1, L-1..L-4).** Re-pressing the selected track on a VOICE page no longer calls `menu_switchPage()`, so parameter cursors are preserved during audition. Pot 1 on Load/Save now uses `menu_handleLoadSaveMenu()` (the encoder's own type-step), deleting ten pot-only helpers (−1,772 B flash). Open item M1 from MEMORY.md resolved.

**Step 3 — MIDI Omni channel (§4, O-1..O-15).** New Global row `omn` (0 = off, 1–16 = channel). Everything received on the Omni channel plays the selected track. A 128-bit held-note bitmap latches unresolved notes and releases them on track change. Omni wins over G in notes, CC1, NRPN, and PC. CC0 not consumed on Omni. `settings.cfg` gains `midi_chan_omni` (line 27). Host test `omni_map` with law NM-OMNI and one break. +18 B SRAM1.

**Step 4 — DJ mode (§5, D-1..D-27).** SHIFT+PLAY+PERF opens a DJ overlay on the PERFORMANCE page. BPM resolution widened to 1/100 (`seq_tempoCenti`, float `seq_calcDeltaT()`). Master position display (bar.step). Tap tempo on COPY (median-of-three). ±5 % nudge ramp on BAR buttons. Bar/step jump via `seq_jumpMasterTicks()` under PRIMASK. Any MODE press closes. `settings.cfg` gains `bpm_fine` (line 26), `lines=28`. Assessment fixes A-4 (DJ open only on PERFORMANCE_PAGE) and A-5 (no nudge ramp after DJ exit). +28 B SRAM1.

**Step 5 — One-shot LFO waves (§6, F-1..F-10; §14).** Nine one-shot shapes (the looping waves 0–7 as one-shots with start delay via offset) plus a PRE/RUN/DONE state machine. `LFO_WAVE_COUNT` 16 (initially 18 with `xtr`; dropped in §14 after the cost assessment). The final form: a single-switch dispatch keyed on `2 × waveform + osState + wrap`, no secondary dispatch. `lfo_dispatchNextValue` block path: 55 (base 56), stepped block 30 (base 34) — a net saving. The initial +23 a control (+2.2 a sample system-wide) was entirely from the state-step cost of one-shots; the §14 restructure eliminated `xtr`/`xt1`, `lfo_shapeAt()`, `lfo_calcOneShot()`, and the `LFO_WRAP_MASK` table, reaching below the base. Host laws LF-OS1..5. 0 B RAM.

**Step 6 — Tetrakt four track-7 decays (§7, T-1..T-33).** Kit settings expand from one track-7 decay pair to four layers (A–D) with per-layer Normal and Morph endpoints (2→8 B). On a Tetrakt in slot 6, track 7's decay automation routes each layer to its own Kit-owned value via `instrumentManager_track7DecayLayer()` and the drain's track-routing before the R12 test; the restore masks the four Tetrakt decay rows out for a track-7 trigger. T6-pre-empts-T7 rule: in the one-block START window, track 6's trigger takes the layer. VOICE7 shows `dyA..dyD` cells as `MENU_KIT_SETTING_T7_LAYER_A..D`. AutoSave live bytes 2→8. Kit file key buffer widened 24→40 chars (silent truncation fix for 31/37-char keys); eight keys shared between parser and writer via `storage_kitsetTrack7Keys[]`; `seen_t7_mask` seeds missing layers at the three Kit commits. Host tests TK-T7, SQ-T7, SQ-T7R with break builds. Tetrakt CPU 380.7 printed (381.9 corrected). +106 B SRAM1.

**Step 7 — Tetrakt looped samples (§8, K-1..K-12).** Sample rows list one-shots (`s00..`) then the same samples looped (`l00..`), capped at 128 values. `TktLayer` gains cached `loopStartPh`/`loopEndPh` (8 B a layer). Seam handling: each block, the async predicts whether a looped layer's read can reach the last loop frame. If yes, an interpolation slot is claimed (form A: exact seam with wrap); without a slot, form B (early wrap at frame N−1) runs. A restart block defers claims to the next block (`!anyStart` guard, assessment fix A-1b). The seam threshold is pre-computed in the control (`seamPh`). Six post-loop instances (Store/Add × Plain/A/B). `tetrakt_cpu.py` with callee costs: 389.9/390 (START block), seam block 341.2, seam-A premium 3.2 (charge 45). Host test TK-LOOP with two break builds. `TktLayer` 216 B, `TetraktVoice` 1,128 B (inside 1,264 B reserve). 0 B net SRAM1 (inside existing slot).

**Assessment (§12) and fixes (§13).** An independent re-read of the tree found seven items. A-1 (high): Tetrakt worst case 395.4 over the 390 gate — `tetrakt_cpu.py` did not count callees `modNode_interpClaim`, `sampleMemory_*`. Fixed with callee-cost table (A-1a), no-claim-in-restart-block (A-1b), trigger-side s/l split and pre-computed seam threshold (A-1c). Result: 389.9/390, margin 0.1. A-2 (medium): LFO cost +23 a control — resolved by §14 single-switch restructure, now −1 a control. A-3: `tetrakt_cpu.py --baseline` regex fixed. A-4/A-5: DJ mode edge cases. A-6: seam-A premium check on both instances.

**Measurements (end of session).** Flash 706,428 B (headroom 47,100 B; +9,252 B). ITCM 15,424 B (unchanged). SRAM1 `.bss` +152 B (objects, confirmed by `nm`). Tetrakt CPU 389.9/390 (START), 341.2 (seam), steady 335.4. LFO control 55 (base 56). `TetraktVoice` 1,128 B, `TktLayer` 216 B. Host suite: only `voice_control` 14 and `alkaline` AL-OD0 fail (pre-existing). Device checks outstanding for all eight steps.

- **Find here**: [104_SESSION_HANDOFF_LOG.md](104_SESSION_HANDOFF_LOG.md),
  `PATTERN_DYNAMIC_STACK.md` (42-entry condition table, `!1-` at 21, predictor renumbering),
  `FILESYSTEM_SPEC.md` (settings keys `bpm_fine`/`midi_chan_omni`, `lines=28`, kitset track-7 keys, key buffer 40),
  `MIDI_SPEC.md` (Omni channel rules, 128-bit held bitmap),
  `MENU_UI_SPEC.md` (Global row `omn`, `scr` to row 2, PERF DJ mode, Load/Save pot 1, VOICE7 Tetrakt decay cells),
  `TETRAKT_MODULE_REFERENCE.md` (looped samples, seam forms A/B, track 7 four decays, T6-pre-empts-T7, seamPh, no-claim restart),
  `INSTRUMENTS_DSP_REFERENCE.md` (LFO waves 8–15 one-shots, Tetrakt interpolation slot user),
  `CPU_USE_DSP_AUDIT.md` (Tetrakt 389.9 with callees, LFO control 55/56, seam-A premium).

### 105 — Katran Part A Rework: Band Filter, Per-Oscillator Types, Ring/FM, Sidebands, Output Drive, Step-Synced Rate (2026-11-26)

Session 105 delivered Part A of a planned A+B Katran feature set: eight changes (A1–A8) reworking the drone/noise synth's filters, chaos envelopes, oscillator architecture, output stage, and patch LFO rate. Branch `dev-ph7-alkaline`, base HEAD `d5948f59` plus the uncommitted S104 edits. An implementation schedule (steps 1–4, 7), an independent review (§11, findings R-1..R-5), and review fixes (§12, F-1..F-6). Part B (per-core coupling, cross-sync, kick ping-pong, anti-phase, ring→LFO) was not started: Part A landed at 380.0 instructions/sample, the gate, leaving no budget. Device checks (steps 5 and 8) outstanding.

**A1 — Labels and pages (§A1, step 1).** Complete reorganisation of the Katran's 58 rows across 8 pages. The naming rule: Category + Long reads as a phrase naming what the knob does; the Short abbreviates the Long (or the category for a group). Nine new categories: `Osc 1`, `Osc 2`, `Buffer`, `Exciter`, `Chaos`, `Stereo`, `VCA`, `Ring/FM`, `Torcido`. Pages reorganised by diagram block: osc = Osc 1, aeg = energy and chaos, mod = stereo and patch LFO, fm = Osc 2, click = Torcido and delay, filter = band filter, mix = vol/pan/ton/drv. 11 keys removed, 11 keys added, `kat_rotate` moved index 57→37 to fill the hole left by `kat_low_cut`. `KAT_PARAM_COUNT` stays 58; indices 58–59 free. All S103 P3 Tier B reuses that broke the naming rule undone.

**A2 — Step-synced rate (§A2, step 3).** The patch LFO rate table replaced: `katPlfoInvTicks[128]` (storing 1/ticks) in place of `katPlfoHz[]`. 21 stops from /64 (6 ticks) to 32 bars (12,288 ticks), equal ratios between stops (≈6% a row), fast at the top. Display: tagged `DTYPE_0B127_KAT_RATE` showing stop names at the 21 stop rows. Clock pull: each block, the LFO phase is pulled toward the sequencer's clock phase (`φ += step + κ·e`, κ = κ₀·(1−0.9·lfm')). Double-precision clock phase via `seq_getElapsedTicks()` (new public accessor in `sequencer.c/.h`). Pull strength fades with `slf`: at `slf` 0 the LFO locks to the clock; at `slf` 127 it drifts and returns slowly. Transport stopped: free-running at the synced rate. CPU +1.0/sample. +8 B voice RAM.

**A3 — Chaos envelopes 7→4 rows (§A3, step 1).** The seven chaos rows (`cy1 sk1 dp1 chs cy2 sk2 dp2`) become four: `chs` (Chaos Depth), `cyc` (Chaos Cycle), `skw` (Chaos Skew, PM63), `imd` (Chaos Intermod). Fixed F-1 (CE2 level never read): the slow envelope now modulates the band filter centre and F3. `chs` law: fast depth d_f = x², slow depth d_s = x(2−x). `cyc`: the slow envelope runs N× slower than the fast (N = 1+round(7(cyc/127)²), making the pair repeat exactly). `skw`: bipolar, opposite on the other envelope, rotated by `imd`'s phase. `imd`: breaks the stable rate relationship (per-cycle drift, cross-rate coupling, skew rotation above 0.5, loud-loop hurry above 0.5). CPU +0.5/sample.

**A4 — Band filter replacing F1+F2 (§A4, step 1).** F1 (TPT SVF, ≈99 instructions/core) and F2 (one-pole low-cut) replaced by a one-pole HP → one-pole LP band filter with resonance feedback. Three rows: `cut` (PM63 bipolar cutoff: <63 HP→LP band sweeps up, >63 the reverse), `wid` (0..127 width: 0 = wide open, 127 = narrow band), `ofs` (PM63 offset: shifts core A's band up and core B's down, or the reverse). Corner law from Colloid's noise band. Resonance r = (1−w/127)×mk, proportional to narrowness. Tracking: `loopSt[]` feeds the band's centre (from `kat_delayControl()`). `katLowCutK[]` and `kat_svfControl()`/`kat_svfInit()` removed (−512 B flash). Saved 17.1 instructions/sample (the budget that pays for A5–A7). KT-BAND law thresholds relaxed to 2.5 dB / −20/−25 dB (D-S105-1: two one-poles cannot achieve 1 dB / −40 dB).

**A5 — Output stage (§A5, step 2).** (i) Ring crossfade: replaced the binary switch (F-3: `rk = (bLevel > 0) ? 1 : 0`) with a smooth crossfade `rk = ringDepth/127`. (ii) F3 (one-pole LP/HP tilt) moved from before the stereo matrix to after it, onto the mix page as `ton`. (iii) `KAT_OUT_NORM` raised from 0.5 to 1.49 (F-4: the output was ≈18 dB low). (iv) Output drive: cubic soft-clip (`y = x − x³/3`) wrappers in both core loops, with `kat_out_drive` row on the mix page. Drive make-up gain^−0.6. CPU +13.5/sample for the drive (D-S105-2: 13.5 not the estimated 7.5, the whole Part A overrun that excludes Part B). R-3 (medium): hot dry patches clip 5.88% at full scale — deferred to step 5 by ear.

**A6 — Ring/FM modes (§A6, step 4).** New `kat_ring_mode` row (`r/f`): `rng` (ring, the default), `fmA` (FM on core A only), `fmB` (FM on core B only), `fAB` (FM on both). FM = Osc 2 phase-modulates the core's delay read: the timed tap displaced by `(pmQ × B[n]) >> 8` where pmQ = `ringDepth × 128`. Staged-read rule: the minimum delay T ≥ 32+k samples (core B 16+k/2) to prevent the FM tap from reading ahead of the write pointer. Osc 2 rendering moved before the delay reads (D-1). CPU +4.5/sample.

**A7 — Osc 2 self-feedback / sidebands (§A7, step 4).** New `kat_ring_sideband` row (`sdb`): DX-style operator feedback on Osc 2. Each Osc 2 loop reads at `ph + bFbK·y[n−1]` instead of `ph`. Progressive sideband addition: at low `sdb` the first partials appear; at high `sdb` the spectrum fills to a bright noise. Scaled down above 2 kHz (the high-frequency energy rolls off as the fundamental rises). KT-SDB law: 2,048-sample DFT measuring energy above the fundamental. CPU +2.5/sample.

**A8 — Per-oscillator types (§A8, step 1).** The `src` selector (off/A/B/AB for arena read) replaced by per-oscillator types. Each oscillator gets its own `typ` row (`wav`, `wtb`, `pwm`, `buf`) and its own `wav` (waveform) row. Osc 2 gets its own wavetable bind. `kat_b_type` at index 6, `kat_b_wave` at index 57. `kat_b_type` tagged `IM_SPECIAL_OSC_TYPE | IM_SPECIAL_OSC2`; the special writer gets a Katran branch before its oscillator lookup (D-2). `kat_b_wave` guarded against the modulator-list range (D-3). `Katran_setOscType()` keeps `osc.oscType` a real table type and sets a separate `aBuf` flag (D-4). Wave display `---` under `buf`. CPU 0.

**Review and fixes (§11–12).** R-1 (high): patch LFO shape warp read `inv` (rate table) instead of `invCv` (inverted output) — fixed (F-1). R-2 (high): delay time no longer ramped within a block (posq advanced by fixed 65536) — fixed (F-2: `stepq = 65536 − sq`). R-4 (low): missing `katran_break_band` — added (T-6). R-5 (low): stale comments in sync block and delay control — updated. F-5: both cores' band targets in one call (−6/block). F-6: core loop writes ramped gH/gL back (−4/block net). Net: 2,655→2,654 per block (−1). 8 break builds total: dly, pwm, fold, rot, pmclamp, band, ramp, warp.

**Part B not started (§10.6).** Part A at 380.0 (the gate). Features G (per-core control), 1 (cross-level), 4 (cross-sync), 3 (kick ping-pong), 2 (anti-phase), 5a (ring→LFO level), 5b (audio-rate AM) all deferred. Indices 58–59 remain free. The only realistic source for Part B is dropping the drive (−13.5/sample).

**Findings.** D-1: Osc 2 renders after delay reads; moved first for A6's FM. D-2: `kat_b_type` cannot be a plain row (wave domain refresh). D-3: `kat_b_wave` falls into modulator-list range. D-4: writing `buf` through `osc1_type` never stores to `osc.oscType`. D-5: 5b on core A folds into existing gains (no new sound); on core B adds one term. D-6: `katLowCutK[]` and SVF functions have no reader after A4. D-7: `KA-RANGE` drives `kat_bPwmD()`, and the break build's sed matches its read text. D-S105-1: KT-BAND thresholds relaxed (two one-poles). D-S105-2: drive costs 13.5/sample, the whole Part A overrun. D-S105-3: KT-RATE measures interpolated clock phase, not raw tick.

**Still open.** R-3 (level by ear, step 5). Step 5 `init.kat` values by ear. Step 8 device `p` probe. The drive-or-Part-B choice.

**Measurements (end of session).** CPU 379.94 instructions/sample (loops 297.0 + 2,654/32). `sizeof(KatranVoice)` 1,116 B (gate 1,200). Flash 710,780 B (headroom 42,884 B). ITCM 15,424 B unchanged. Mixer hot-loop diff: 38 equal, 1 shrank, 0 grew. 8 break builds. 58 rows, 489 tag matches, `init.kat` 58 rows. Init level −13.02 dBFS RMS, peak 27,407, full scale 0.00%; hot dry −4.56 dBFS, peak 32,767, full scale 5.88%.

- **Find here**: [105_SESSION_HANDOFF_LOG.md](105_SESSION_HANDOFF_LOG.md),
  `KATRAN_MODULE_REFERENCE.md` (band filter, per-oscillator types, ring/FM, sidebands, output drive, synced rate, 8 pages, 58 rows, voice 1,116 B, CPU 379.94),
  `KATRAN_MODELLING_REFERENCE.md` (band filter law, chaos law, FM path, Osc 2 feedback, drive, signal path),
  `CPU_USE_DSP_AUDIT.md` (Katran 379.94, band −17.1, drive +13.5, composition),
  `MENU_UI_SPEC.md` (Katran 9 categories, label changes, page layout, KAT_RATE display),
  `INSTRUMENTS_DSP_REFERENCE.md` (per-oscillator types, Katran row count 58),
  `STORAGE_SRAM_MANIFEST.md` (flash 710,780, Katran voice 1,116).

### 106 — Pattern Generators: Type-Agnostic Engine, Arpeggiator, Sustain Specials, Scene-Change Crash Fix, Step Multiple (2026-11-29/30)

Session 106 was the largest session to date, spanning nine phases (P1–P9) across two days on branch `dev-ph7-alkaline`. It delivered the Pattern Generator system — a per-track generator that reads a track's Pattern and writes a RAM output pattern that TIM3 plays — with the arpeggiator as its first type, plus sustain/legato/release step specials and several infrastructure fixes. Two failed implementation runs in P1 established 18 reuse lessons (L1–L18) that guided the successful P4–P9 implementation. Base flash at session start: 710,780 B (S105 end). Final: 731,780 B (headroom 21,884 B). The P9 image is uncommitted, awaiting device test.

**Failed implementations (P1, P1x).** Run 1 (P1x): 8/9 host tests unwritten, flash +22,332 B (est 9–12 KB), 5 behavior defects (F-B1 through F-B5: Scene Load never seen, recording silenced arp, track-7 latch, flam-tap leg, shared-lane flatten), unreported +128 B RAM. Run 2: stopped at step 6 with +15,884 B flash; the Generator page alone was ~6.3 KB because it copied per-instance Pattern mechanisms instead of reusing the existing ones. P2 diagnosed the root causes: L1 (reuse before adding), L2 (generalize, never copy), L3 (copying multiplies size), L13 (tests compile firmware text), L14 (extractable logic). These lessons are binding for all future work.

**P4 — Sustain/legato/release step specials (+5,860 B, P4–P4-6 combined).** Roll values 10 `sus`, 11 `leg`, 12 `s-l`, 13 `rel` with class macros `SEQ_ROLL_IS_RATE`/`HOLDS`/`LEGATO`/`IS_REL`. `sus`/`s-l` open the Colloid gate indefinitely (step length 0x7FFFFFFF) via `SEQ_TRIG_HOLD` in the trigger flags; `leg`/`s-l` add `SEQ_TRIG_LEGATO` (COL_TRIG_LEGATO: sounding Colloid keeps envelopes, draws, oscillator starts). `rel` opens a release window (`seq_relStart()`). The step-hold mask (`seq_susHoldMask`) tracks held notes for transport stop, once-stop and mute release. Key hold (Q12): live singles on a Colloid in sustain mode hold until key-up, with the ordering rule against next note (§5.9). Track setting `sus` as PAT4 byte 6. Labels `rlt` "Roll/Trg", `len` "% Length". 7 host test modules (HT1–HT7), 123 breaks caught. Schedule decisions SD1–SD11 confirmed.

**P5 — Post-P4 revisions (+1,364 B).** F1: key-hold release bug (key-up always sent release, cutting any replacement note short). F3: MIDI note overlay single in sustain mode never released. Scene-change crash (§9): Morph worker wrote Colloid descriptors into a Tetrakt slot, corrupting a delay-line pointer. Diagnosed with a hardware watchpoint. Fixed with two guards in `InstrumentManager.c`: G1 (resolve) checks `instrumentManager_descriptorInEntry()` on reads, G2 (write) on writes. 14 revisions (V1–V14) to the P6 generator design.

**P7 — Generator pre-implementation groundwork (+2,616 B, 7 steps P7-0 through P7-7).** Built all type-agnostic infrastructure: (1) 64-bit automation mask (F1): `seq_scene_automation_dirty` widened from `uint32_t` to `uint64_t` with PRIMASK-guarded accessors — targets at index 32–63 (5sc–7sc, all generator lanes) had never restored because `1u << 32` gives 0 on Cortex-M7. (2) Shared type guard (E6/E8): `instrumentManager_descriptorInEntry()` prevents cross-type descriptor reads/writes during Scene switches. (3) HardFault capture (E3): DEV-only capsule in backup SRAM at 0x40024000 survives resets; emitted to AutoSave trace at boot. (4) Scene target layout B (D1): audio out and shuffle removed from automatable set, freeing IDs 392–397 and 419–447; 35 generator lanes (7 tracks × 5 lanes) fill the 64-ID block. (5) Generator Scene data: `scene_gen_settings_t` — `gen_type[7]` (bit 7=ato, bits 3–6=aux, bits 0–2=type id), `gen_lane[7][5]`, `gen_lane_morph[7][5]` = 77 B per Scene. AutoSave v4 (Scene cells 76–152). `sceneset` keys `gen_type`, `gen_lane`, `gen_lane_morph`. (6) Engine core: `gen_rebuildTrack()` / `gen_buildNow()` (TIM2-budgeted) / `gen_service()` cycle; the store (`gen_trig[7][16]` + `gen_spec[7][128][4]` = 3,696 B); the routed read (`seq_stepFires()`/`seq_stepSpecials()` replace direct Pattern reads on generator tracks). (7) Switch hooks: V6 (s-l on overlapping notes), V8 (echo marks suppressed), V9 (sustain on), V10 (hold release). (8) Generator page on SHIFT+MODE STEP: sub-page 0 = `gen` + 7 field cells; sub-page 1 = `ato`; browse, labels, values from registry. RE5: `scene_settingsReplaced()` for bulk Scene writers. 9 host test groups (HP1–HP9 / HG1–HG7), 134 breaks caught. 15 schedule decisions (SD1–SD15).

**P8 — Arp completion (+8,472 B).** The arp type: registry row `GEN_TYPE_ARP` = 1, full name "Arpegitr", 7 fields (`in1 in2 in3 oct dir vel nln`) in 5 lanes, flags `PASS_WHEN_EMPTY | WRAPS | LEGATO_INPUT | SUSTAIN_ON | ATO_ON`. The build (`gen_arpBuild()`): input scan, windows (sus/s-l to first rel or next input), position rule (plain/sus restart; leg/s-l keep position), 8 direction algorithms (up, dn, u-d, out, in, skp, rnd, shf), 16 velocity patterns. `GEN_F_ATO_ON` flag: type change sets ato from the type. Lane value reads (W2): `gen_laneStoredValue()` for step-editor seed and LATCH stamping. Lane retarget (W3): `sceneModTarget_genLaneRetarget()` follows track copies. Held-step field editing on Generator page (W4/SD11): SEQ held steps show Pattern, turning a field writes lane automation, no stored values changed. Field→lane target arm (W6): field cells resolve to lane IDs for recording, pot clear, erase. SELECT selects bars as in STEP mode (Q3). GA-1..GA-14, GE-11..GE-15, ST-8, MG-8..MG-12 host tests.

**P9 — Live MIDI arp, follow-ups, step multiple (+4,364 B).** `MNM_ARP` note mode: held keys drive the arp. One key = root + lane intervals; two+ keys (chord mode Q2(b)) = first four sorted low-high, lowest = root, intervals not used. Transport running: fires at track step events. Transport stopped: free clock at BPM via `seq_processLiveArpTicks()`. First note at next master tick (≤ one tick). Follow-ups: F1 velocity per retrigger (k = retrigger count, not window position; ramps over fixed 8-retrigger cycle); F2 octaves 0..+7 (positive scale); F3 off-in-middle intervals (`GEN_FIELD_OFF_MID`: raw 63 = off, 0–62 = -63..-1, 64–127 = 0..+63). Step Multiple (`mul`): aux field in type byte bits 3–6, 7 values (1, 2t, 1d, 2, 4t, 3, 3d); `GEN_SLOT_COND_POS` packs sub-step position (⅓, ½, ⅔) into condition byte spare bits. GA-15..GA-22, LA-1..LA-12, NM-ARP1..NM-ARP9, GR-8 host tests; 149 breaks total.

**RAM allocated by generators (total ≈ 5,400 B SRAM1).** Store 3,696 B; Scene records 1,309 B (77 B × 17); stage cache +74 B; runtime state ≈ 140 B; F1 mask +8 B; menu 2 B; live arp 61 B; step multiple 35 B; audio-out override removed −12 B.

**Defects found and fixed.** F-B1 through F-B5 (run-1 behavior defects, all fixed in P2/P7 redesign). P4-6 F1 (key-hold release), P4-6 F3 (overlay MIDI release). Scene-change crash (G1/G2 guards). P9 F1 (velocity flat: used window position, not retrigger count). CO-PWG test non-determinism (H-1, test-only fix). 32-bit automation mask (F1: 5sc–7sc never restored).

**Known limits.** L10: live-arp ramp prediction off by sub-step time. L11: stopped clock truncation under 1/256 tick per note for 2t/4t. L12: Pattern-arp repeat on odd step gets shuffle. `voice_control` 14 and `alkaline` AL-OD0 known host-test failures (pre-existing).

**Measurements (end of session).** Flash 731,780 / 753,664 B (headroom 21,884 B). ITCM 15,424 / 16,384 B. `.bss` 428,040 B; `.data` 460 B. TIM3 664 lines (+2 from P8). Host suite: 149 breaks caught. MIDI suite: PASS, 4 breaks caught. Image SHA-256 `55731f22…8be4b76e`. P9 uncommitted on `8b4418f1`.

- **Find here**: [106_SESSION_HANDOFF_LOG.md](106_SESSION_HANDOFF_LOG.md),
  `pattern_generators/PATTERN_GENERATORS.md` (engine, store, registry, routed read, Scene targets layout B, lanes, Morph, page, reuse lessons),
  `pattern_generators/ARPEGGIATOR_GENERATOR.md` (arp type, field table, build, directions, velocity patterns, live MIDI arp, step multiple, track interactions),
  `PATTERN_DYNAMIC_STACK.md` (routed read, live arp clock, step multiple),
  `MIDI_SPEC.md` (MNM_ARP note mode, chord mode, live arp),
  `MENU_UI_SPEC.md` (Generator page, rlt/len labels, field editing, step multiple),
  `STORAGE_SRAM_MANIFEST.md` (flash 731,780, generator RAM 5,400 B, AutoSave v4),
  `FILESYSTEM_SPEC.md` (sceneset gen keys, AutoSave v4 cells),
  `MODULE_INTERCHANGE_SPEC.md` (routed read, trigger flags, Colloid legato),
  `PERFORMANCE_RECORD_SPEC.md` (sustain-mode recording, key hold, field recording),
  `DEV_MODES.md` (HardFault capture E3),
  `COLLOID_MODULE_REFERENCE.md` (legato trigger, open gate, Colloid_isSounding),
  `INSTRUMENTS_DSP_REFERENCE.md` (trigger flags, type guard).
