# Module host tests (tools/dsp_test).
#
# What:       one host program per firmware module, built from the real
#             source text (extract.py, by name; never by line range):
#               oscillator          modules/oscillator.c (+ the pos cap build,
#                                   + 2 breaks: S089 P3 FR1/FR2)
#               modulation          modules/modulation.c
#               voice_control       modules/voice_control.c (+ break build)
#               sequencer           modules/sequencer.c (+ break build)
#               instrument_manager  modules/instrument_manager.c (+ 2 breaks)
#               seq_rollclass       modules/seq_rollclass.c (S106 P4: rlt values; + 3 breaks;
#                                   S106 P5 revisions F1: key ownership, + 1 break)
#               im_trigger          modules/im_trigger.c (S106 P4: the trigger funnel's flags; + 1 break)
#               pat4_trackhdr       modules/pat4_trackhdr.c (S106 P4: PAT4 track header; + 1 break)
#               liverec_hold        modules/liverec_hold.c (S106 P4: the hold's release decision; + 1 break)
#               vc_strip            modules/vc_strip.c (S106 P4: the key hold's strip; + 1 break)
#               seq_scenemask       modules/seq_scenemask.c (S106 P7: the 64-bit
#                                   Scene automation mask; + 2 breaks)
#               im_typeguard        modules/im_typeguard.c (S106 P7: the shared
#                                   runtime-type guard; + 1 break)
#               samples             modules/samples.c (+ catalogue and row
#                                   resampler break builds)
#               crumpbit            modules/crumpbit.c (+ 25 breaks: P6
#                                   `dly` curve, R4 AC seed, P2 flat tone, P2
#                                   seat delay clamp, P2 Rate-limit probe;
#                                   P3 wet around the mix stage, grain
#                                   freeze, pitch direction, lane map; P4
#                                   grain fade asymmetry, `bal` side swap,
#                                   grain overwrite clamp; P5 data-line
#                                   table, `grn` echo curve, filter
#                                   hand-over, grain block-aligned ends,
#                                   one-pole `bal` side swap, dropped-
#                                   trigger ages; P5 follow-up `pit` window
#                                   glide, `grn` +36 st step guard, `pit`
#                                   fine ignored; P6 `dly` limit plateau,
#                                   `grn` tap fade, `grn` low rows, `grn`
#                                   reseat tap)
#               crumpbit_tables     tools/plots/gen_crumpbit_tables.py --check
#               sampleoptimize      modules/sampleoptimize.py
#               special_tags        check_special_tags.py
#               stock_tables        tools/plots/gen_stock_tables.py --check
#               alkaline            modules/alkaline.c (S093 P0: DiodeLadder,
#                                   AlkalineControl, AlkalineVoice over the
#                                   real Oscillator.c; + legato, wtb blend
#                                   ramp and wtb glide breaks)
#               alkaline_tables     tools/alkaline/gen_alk_tables.py --check
#             A break build compiles a deliberately broken copy and must fail.
# Why:        keeps the laws earlier sessions proved runnable against today's
#             source. The effects retry kit is spike/ (its own Makefile).
# Inputs:     Core/ sources, prelude.h, osc_host.h, cat_host.h,
#             catalogue_host.c, extract.py.
# Outputs:    generated fragments and programs under build/.
# Accessors:  make -C tools/dsp_test <target> (or all).
# Affiliates: DSP_TEST.md, spike/Makefile, fpseq.py, elf_*.py.
ROOT   := ../..
GEN    := build/gen
HOSTCC ?= cc
HOSTFLAGS := -O2 -std=gnu11 -Wall -Wno-unused-function -fno-vectorize -fno-slp-vectorize \
             -include prelude.h -I$(GEN)
EX := python3 extract.py

CAT_HOST_SRC := $(ROOT)/Core/SampleRom/SampleMemory.c \
                $(ROOT)/Core/SampleRom/SampleInstall.c catalogue_host.c
CAT_HOST_INC := -I. -I$(ROOT)/Core/SampleRom -include cat_host.h
OSC_HOST_INC := $(CAT_HOST_INC) -I$(ROOT)/Core/MIDI -Wno-unknown-attributes
GEN_HOST_INC := -I. -I$(GEN) -I$(ROOT) -I$(ROOT)/Core \
  -I$(ROOT)/Core/Bank/Scene -I$(ROOT)/Core/Bank/Scene/Pattern \
  -I$(ROOT)/Core/Bank/Scene/Preset -I$(ROOT)/Core/Sequencer \
  -I$(ROOT)/Core/Hardware -I$(ROOT)/Core/Hardware/frontPanel \
  -I$(ROOT)/Core/DSP/Instruments -I$(ROOT)/Core/DSPAudio -I$(ROOT)/Core/MIDI

.PHONY: all clean oscillator modulation voice_control vc_strip sequencer \
        instrument_manager im_trigger samples sampleoptimize run_modes special_tags \
        stock_tables voicefold fold_tables pwm_tables crumpbit crumpbit_tables \
        crumpbit_elf_check crumpbit_cpu_check alkaline alkaline_tables \
        elf_p4_snapshot elf_p4_check seq_steplen seq_conditions seq_tempo seq_rollclass lfo lfo_rate_table alk_post_tables \
        elf_s099_snapshot elf_s099_check ui_os_snapshot ui_os_check \
        space space_cpu_check colloid colloid_tables colloid_cpu_check \
        tetrakt tetrakt_tables tetrakt_cpu_check katran katran_tables katran_cpu_check \
        drum \
        distortion dist_makeup_table scene_identity pat4_trackhdr liverec_hold chorus chorus_tables voice_space \
        advfx advfx_tables advfx_cpu_check fader \
        seq_scenemask im_typeguard scene_targets scene_gen scene_replaced gen_engine menu_genfield \
        gen_arp host_metadata storage_family library_init
all: oscillator modulation voice_control vc_strip sequencer seq_steplen seq_conditions seq_tempo seq_rollclass instrument_manager im_trigger samples \
     sampleoptimize run_modes special_tags stock_tables voicefold fold_tables pwm_tables \
     crumpbit crumpbit_tables alkaline alkaline_tables alk_post_tables lfo lfo_rate_table \
     space colloid colloid_tables distortion dist_makeup_table tetrakt tetrakt_tables \
     katran katran_tables \
     drum \
     buscomp scene_identity pat4_trackhdr liverec_hold chorus chorus_tables voice_space \
     advfx advfx_tables fader \
     seq_scenemask im_typeguard scene_targets scene_gen scene_replaced gen_engine menu_genfield \
     gen_arp host_metadata storage_family library_init

# S101 P3: the Spc chain's spatializer and the Cymbal/HiHat LP (voiceSpace.c),
# laws SP-RING .. LP1-STAB (modules/voice_space.c), and two breaks that must
# fail SP-RING: the mirror copy removed, and the spread tap's floor lowered
# below one block (a read of a mirror sample not yet copied).
voice_space: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Tetrakt/TetraktTables.c --object tktFbLpK \
	  --out $(GEN)/vs_tables.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceSpace.h --body --out $(GEN)/voiceSpace.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceSpace.c --body --out $(GEN)/voiceSpace.host.c
	$(HOSTCC) $(HOSTFLAGS) -Wno-unknown-attributes modules/voice_space.c \
	  -o build/voice_space -lm
	./build/voice_space
	mkdir -p build/break_vs_mirror
	sed '/\*(VsBlk \*)(void \*)(ring + VSPACE_RING)/d' \
	  $(GEN)/voiceSpace.host.c > build/break_vs_mirror/voiceSpace.host.c
	@! grep -q '(VsBlk \*)(void \*)(ring + VSPACE_RING)' build/break_vs_mirror/voiceSpace.host.c || \
	  { echo "voice_space_break_mirror: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_vs_mirror $(HOSTFLAGS) -Wno-unknown-attributes \
	  modules/voice_space.c -o build/voice_space_break_mirror -lm
	@if ./build/voice_space_break_mirror >/dev/null 2>&1; then \
	  echo "voice_space_break_mirror: FAILED (a stale mirror not caught)"; exit 1; \
	else echo "voice_space_break_mirror: caught (law SP-RING fails as expected)"; fi
	mkdir -p build/break_vs_floor
	sed 's/tR = (tR < (float)VSPACE_TAP_MIN) ? (float)VSPACE_TAP_MIN : tR;/tR = (tR < 2.0f) ? 2.0f : tR;/' \
	  $(GEN)/voiceSpace.host.c > build/break_vs_floor/voiceSpace.host.c
	@grep -q 'tR = (tR < 2.0f) ? 2.0f : tR;' build/break_vs_floor/voiceSpace.host.c || \
	  { echo "voice_space_break_floor: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_vs_floor $(HOSTFLAGS) -Wno-unknown-attributes \
	  modules/voice_space.c -o build/voice_space_break_floor -lm
	@if ./build/voice_space_break_floor >/dev/null 2>&1; then \
	  echo "voice_space_break_floor: FAILED (a tap below one block not caught)"; exit 1; \
	else echo "voice_space_break_floor: caught (laws SP-RING / SP-MIN fail as expected)"; fi

# S109 P3: the mixer's fader / send gains (modules/fader.c, laws FD-PRE and
# FD-KEEP) on the real mixer_faderGains(), and one break: the PRE send taken
# from the fader alone again (the pre-S109 P3 law) must fail FD-PRE.
fader: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/mixer.c --func mixer_faderGains --out $(GEN)/fader_gains.host.c
	$(HOSTCC) $(HOSTFLAGS) -I. modules/fader.c -o build/fader -lm
	./build/fader
	mkdir -p build/break_fader_pre
	sed 's/((mode == MIXER_FADER_PRE) ? vf : fader)/fader/' \
	  $(GEN)/fader_gains.host.c > build/break_fader_pre/fader_gains.host.c
	@! cmp -s $(GEN)/fader_gains.host.c build/break_fader_pre/fader_gains.host.c || { echo "fader_break_pre: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_fader_pre $(HOSTFLAGS) -I. modules/fader.c -o build/fader_break_pre -lm
	@if ./build/fader_break_pre | grep -q 'FD-PRE  failures: [1-9]'; then \
	  echo "fader_break_pre: caught (law FD-PRE fails as expected)"; \
	else echo "fader_break_pre: FAILED"; exit 1; fi

# S109 P2: the Advanced effect types (modules/advfx.c, laws ADV-MIX0 ..
# ADV-TEXT). S109 P3: phs cmb oct and the Drum's eight fold types, on three
# forms (alx, clx, clx-m), and fourteen breaks (S109 P4: five more), each
# must fail its own law:
#   fold  the triangle kernel's DC term dropped (- 2^22, not - b)   -> ADV-FOLD
#   cmb   the comb's read one sample late (posq - 65536 at entry)  -> ADV-CMB
#   oct   the shifter's crossfade removed (head 1 alone)           -> ADV-OCT
#   dir   the shifter's direction reversed (dph's sign)            -> ADV-OCT
#   phs   the tap blend removed (the smaller chain always)         -> ADV-PHS
#   slew  the Alkaline's interval glide removed (lands at once)    -> ADV-SLEW
#   mixr  the mix ramp's landing removed (the ends never exact)    -> ADV-MIXR
#   glide the comb's pitch glide removed (tun lands at once)       -> ADV-CMB
#   bias  the folds' bias ramp removed (frq lands at once)         -> ADV-FOLD
#   floor the phaser rate's floor removed (A1 falls at 64)         -> ADV-PHS
#   fade  the folds' vol fade removed (vol 0 not the input)        -> ADV-FOLD
#   cube  the Colloid fuzz's cube sign flipped                     -> ADV-FUZZ
#   halves the packed ramp's halves swapped (mix reads the fuzz)   -> ADV-FUZZ
#   semi  a semitone anchor moved in advOctSemi[] (+2 -> 2.1)      -> ADV-SEMI
ADV_BREAKS := fold cmb oct dir phs slew mixr glide bias floor fade cube halves semi
advfx: | $(GEN)
	grep -E '^#define ADV_FX_' $(ROOT)/Core/DSP/Instruments/InstrumentManager.h > $(GEN)/advfx_ids.host.h
	grep -E '^#define VOICE_FOLD_' $(ROOT)/Core/DSPAudio/voiceFold.h > $(GEN)/voicefold_ids.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFoldTables.c --body --out $(GEN)/voiceFoldTables.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineControl.h --body --out $(GEN)/AlkalineControl.host.h
	$(EX) --src $(ROOT)/Core/MIDI/MidiPitch.h --body --out $(GEN)/MidiPitch.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFx.h --body --out $(GEN)/AdvFx.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFx.c --body --out $(GEN)/AdvFx.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFxTables.h --body --out $(GEN)/AdvFxTables.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/AdvFxTables.c --body --out $(GEN)/AdvFxTables.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorus.h --body --out $(GEN)/BbdChorus.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorus.c --body --out $(GEN)/BbdChorus.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.h --body --out $(GEN)/BbdChorusTables.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.c --body --out $(GEN)/BbdChorusTables.host.c
	$(HOSTCC) $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx -lm
	./build/advfx
	for b in $(ADV_BREAKS); do mkdir -p build/break_adv_$$b; done
	sed 's/#define ADV_K_TRI(x_)  adv_smmul(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), b)) - b, g)/#define ADV_K_TRI(x_)  adv_smmul(adv_foldAbs(adv_smlawb(d, (uint32_t)(x_), b)) - ADV_VF_Q22, g)/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_fold/AdvFx.host.c
	sed 's/uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq;/uint32_t posq = ((w + ADV_CMB_RING) << 16) - s->tq - 65536u;/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_cmb/AdvFx.host.c
	@test $$(grep -c 's->tq - 65536u;' build/break_adv_cmb/AdvFx.host.c) -eq 2 || { echo "advfx_break_cmb: sed did not apply to both forms"; exit 1; }
	sed 's/h1_ + (((h2_ - h1_) \* ((v_ < 0) ? -v_ : v_)) >> 15);/h1_ + 0 * (h2_ + v_);/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_oct/AdvFx.host.c
	sed 's/s->dph = (int32_t)((1.0f - alk_exp2f(s->lg)) \*/s->dph = (int32_t)((alk_exp2f(s->lg) - 1.0f) */' \
	  $(GEN)/AdvFx.host.c > build/break_adv_dir/AdvFx.host.c
	sed 's/v = vS + bl \* (v - vS);/v = vS + 0.0f * bl;/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_phs/AdvFx.host.c
	@test $$(grep -c 'v = vS + 0.0f \* bl;' build/break_adv_phs/AdvFx.host.c) -eq 2 || { echo "advfx_break_phs: sed did not apply to both loops"; exit 1; }
	sed 's/s->lg = lgT + (s->lg - lgT) \* ADV_OCT_ALK_KEEP;/s->lg = lgT;/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_slew/AdvFx.host.c
	perl -0pe 's/(h->form = c->form;\n\tif \()\(\(diff < 0\) \? -diff : diff\) < \(int32_t\)\(1u << sh\)\)/$${1}0)/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_mixr/AdvFx.host.c
	sed 's/s->lgF = lgT + (s->lgF - lgT) \* ADV_CMB_GLIDE_KEEP;/s->lgF = lgT;/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_glide/AdvFx.host.c
	sed 's/s->bStep = adv_stepOf(diff, 5u);/s->b0 = bT; s->bStep = 0;/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_bias/AdvFx.host.c
	sed 's/lg = fmaxf(ADV_PHS_LOG2_20 + (float)(r - 63u) \* (1.0f \/ 24.0f),/lg = fmaxf(-100.0f + 0.0f * (float)(r - 63u),/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_floor/AdvFx.host.c
	sed 's/\* ((dv < ADV_FOLD_FADE) ? dv : ADV_FOLD_FADE)) >> ADV_FOLD_FADE_SH));/* ADV_FOLD_FADE) >> ADV_FOLD_FADE_SH));/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_fade/AdvFx.host.c
	sed 's/const int32_t kT = s->h.mono ? fq : -((fq \* 2) \/ 3);/const int32_t kT = s->h.mono ? fq : ((fq * 2) \/ 3);/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_cube/AdvFx.host.c
	sed 's/uint32_t m = ((uint32_t)s->k0 << 16) + (uint32_t)s->h.m0;/uint32_t m = ((uint32_t)s->h.m0 << 16) + (uint32_t)s->k0;/' \
	  $(GEN)/AdvFx.host.c > build/break_adv_halves/AdvFx.host.c
	@test $$(grep -c 'uint32_t m = ((uint32_t)s->h.m0 << 16) + (uint32_t)s->k0;' build/break_adv_halves/AdvFx.host.c) -eq 2 || { echo "advfx_break_halves: sed did not apply to both loops"; exit 1; }
	cp $(GEN)/AdvFx.host.c build/break_adv_semi/AdvFx.host.c
	sed 's/ 2\.000000000e+00f/ 2.100000000e+00f/' $(GEN)/AdvFxTables.host.c > build/break_adv_semi/AdvFxTables.host.c
	@test $$(diff $(GEN)/AdvFxTables.host.c build/break_adv_semi/AdvFxTables.host.c | grep -c '^>') -eq 1 || { echo "advfx_break_semi: sed did not change exactly one line"; exit 1; }
	@for b in $(filter-out semi,$(ADV_BREAKS)); do \
	  ! cmp -s $(GEN)/AdvFx.host.c build/break_adv_$$b/AdvFx.host.c || { echo "advfx_break_$$b: sed did not apply"; exit 1; }; \
	done
	@for b in $(ADV_BREAKS); do \
	  case $$b in fold|bias|fade) law=FOLD;; cmb|glide) law=CMB;; oct|dir) law=OCT;; phs|floor) law=PHS;; slew) law=SLEW;; mixr) law=MIXR;; cube|halves) law=FUZZ;; semi) law=SEMI;; esac; \
	  $(HOSTCC) -Ibuild/break_adv_$$b $(HOSTFLAGS) -I. modules/advfx.c -o build/advfx_break_$$b -lm || exit 1; \
	  if ./build/advfx_break_$$b | grep -Eq "ADV-$$law +failures: [1-9]"; then \
	    echo "advfx_break_$$b: caught (law ADV-$$law fails as expected)"; \
	  else echo "advfx_break_$$b: FAILED (ADV-$$law did not fail)"; exit 1; fi; \
	done

# S099 P1: the BBD chorus (laws CH-TAP .. CH-HALF) and three breaks.
# S101: the half-rate Alkaline (BBD_ALK_HALF_RATE, law CH-AHALF and the
# CH-GUARD / CH-ALK extensions); the full-rate build also sets
# -DBBD_ALK_HALF_RATE=0; a fourth break removes one post pole from the
# half-rate Alkaline tap loop bbd_alkTH(), both sides' (CH-AHALF must fail).
# S099 P1 review: built twice, the default (BBD_COL_HALF_RATE 1, the Colloid's
# half-rate wet, C3) and the full-rate Colloid (-DBBD_COL_HALF_RATE=0), so
# both forms stay proven. The breaks run on the default build and reach both
# Colloid forms: the mirror store of either mid loop; the dry gain's sign in
# every loop (each break must fail its own law: the output is grepped).
chorus: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorus.h --body --out $(GEN)/BbdChorus.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorus.c --body --out $(GEN)/BbdChorus.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.h --body --out $(GEN)/BbdChorusTables.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Chorus/BbdChorusTables.c --body --out $(GEN)/BbdChorusTables.host.c
	$(HOSTCC) $(HOSTFLAGS) -I. modules/chorus.c -o build/chorus -lm
	./build/chorus
	$(HOSTCC) $(HOSTFLAGS) -DBBD_COL_HALF_RATE=0 -DBBD_ALK_HALF_RATE=0 -I. modules/chorus.c -o build/chorus_full -lm
	./build/chorus_full
	mkdir -p build/break_cho_guard build/break_cho_mirror build/break_cho_mix build/break_cho_ahalf
	sed 's/r\[BBD_RING\] = r\[0\];/(void)0;/' $(GEN)/BbdChorus.host.c > build/break_cho_guard/BbdChorus.host.c
	@grep -q '(void)0;' build/break_cho_guard/BbdChorus.host.c || { echo "chorus_break_guard: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_cho_guard $(HOSTFLAGS) -I. modules/chorus.c -o build/chorus_break_guard -lm
	@if ./build/chorus_break_guard 2>&1 | grep -q 'CH-GUARD FAIL'; then \
	  echo "chorus_break_guard: caught (law CH-GUARD fails as expected)"; \
	else echo "chorus_break_guard: FAILED"; exit 1; fi
	sed -e 's/ringR\[w & BBD_RMASK\] = q;/(void)ringR;/' \
	    -e 's/ringR\[w & BBD_RMASK\] = (int16_t)p;/(void)ringR;/' \
	  $(GEN)/BbdChorus.host.c > build/break_cho_mirror/BbdChorus.host.c
	@test $$(grep -c '(void)ringR;' build/break_cho_mirror/BbdChorus.host.c) -eq 2 || \
	  { echo "chorus_break_mirror: sed did not apply to both mid loops"; exit 1; }
	$(HOSTCC) -Ibuild/break_cho_mirror $(HOSTFLAGS) -I. modules/chorus.c -o build/chorus_break_mirror -lm
	@if ./build/chorus_break_mirror 2>&1 | grep -q 'CH-SRC FAIL'; then \
	  echo "chorus_break_mirror: caught (law CH-SRC fails as expected)"; \
	else echo "chorus_break_mirror: FAILED"; exit 1; fi
	sed -e 's/bbd_smlawb(\([a-z0-9]*\) << 1, gk, /bbd_smlawb(-(\1 << 1), gk, /g' \
	    -e 's/bbd_smlawb(x2, gk, xi)/bbd_smlawb(-x2, gk, xi)/' \
	  $(GEN)/BbdChorus.host.c > build/break_cho_mix/BbdChorus.host.c
	@grep -q 'bbd_smlawb(-(x0 << 1), gk, ' build/break_cho_mix/BbdChorus.host.c || \
	  { echo "chorus_break_mix: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_cho_mix $(HOSTFLAGS) -I. modules/chorus.c -o build/chorus_break_mix -lm
	@if ./build/chorus_break_mix 2>&1 | grep -q 'CH-MIX0 FAIL'; then \
	  echo "chorus_break_mix: caught (law CH-MIX0 fails as expected; at cmx 64)"; \
	else echo "chorus_break_mix: FAILED"; exit 1; fi
	sed '/o = bbd_smlawt(o - th, kk, th);/{n;s/o2 = bbd_smlawt(o2 - o, kk, o);/o2 = o;/;}' \
	  $(GEN)/BbdChorus.host.c > build/break_cho_ahalf/BbdChorus.host.c
	@test $$(grep -c 'o2 = o;' build/break_cho_ahalf/BbdChorus.host.c) -eq 1 || \
	  { echo "chorus_break_ahalf: sed did not apply to the half-rate Alkaline tap loop"; exit 1; }
	$(HOSTCC) -Ibuild/break_cho_ahalf $(HOSTFLAGS) -I. modules/chorus.c -o build/chorus_break_ahalf -lm
	@if ./build/chorus_break_ahalf 2>&1 | grep -q 'CH-AHALF FAIL'; then \
	  echo "chorus_break_ahalf: caught (law CH-AHALF fails as expected; one post pole fewer)"; \
	else echo "chorus_break_ahalf: FAILED"; exit 1; fi

chorus_tables:
	cd $(ROOT) && python3 tools/chorus/gen_chorus_tables.py --check

# S109 P2: the Advanced effects' tables (the phaser's sweep, the comb's pole
# delay fit) against their generator; the types' cost against the chorus on
# the linked image (advfx_cpu.py: every type <= chr on its engine).
advfx_tables:
	cd $(ROOT) && python3 tools/chorus/gen_advfx_tables.py --check

advfx_cpu_check:
	python3 advfx_cpu.py --elf $(FW_ELF)

$(GEN):
	mkdir -p $(GEN)

clean:
	rm -rf build

# The whole real Oscillator.h/.c, firmware includes and ITCM sections removed.
$(GEN)/Oscillator.host.h: $(ROOT)/Core/DSPAudio/Oscillator.h | $(GEN)
	$(EX) --src $< --body --out $@
$(GEN)/Oscillator.host.c: $(ROOT)/Core/DSPAudio/Oscillator.c | $(GEN)
	$(EX) --src $< --body --out $@
$(GEN)/oscPwmTables.host.h: $(ROOT)/Core/DSPAudio/oscPwmTables.h | $(GEN)
	$(EX) --src $< --body --out $@
$(GEN)/oscPwmTables.host.c: $(ROOT)/Core/DSPAudio/oscPwmTables.c | $(GEN)
	$(EX) --src $< --body --out $@
# S094 P4: the shared pwm warp (Oscillator.c and DiodeLadder.c include it).
$(GEN)/oscPwmWarp.host.h: $(ROOT)/Core/DSPAudio/oscPwmWarp.h | $(GEN)
	$(EX) --src $< --body --out $@
# S099 P1: the chopped waves' tables (AlkalineVoice.c includes them).
$(GEN)/oscChopTables.host.h: $(ROOT)/Core/DSPAudio/oscChopTables.h | $(GEN)
	$(EX) --src $< --body --out $@
$(GEN)/oscChopTables.host.c: $(ROOT)/Core/DSPAudio/oscChopTables.c | $(GEN)
	$(EX) --src $< --body --out $@

# S089 P3 breaks (fmramp group): the ramp dispatcher sending wtb to the
# one-frame twin must fail FR1; the depth stepped before its first use
# (d = d0 + dStep) must fail FR2. Each break edits the generated
# Oscillator.host.c and is found first through its own -I directory.
oscillator: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c \
	$(GEN)/oscPwmTables.host.h $(GEN)/oscPwmTables.host.c \
	$(GEN)/oscPwmWarp.host.h
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c $(CAT_HOST_SRC) \
	  -o build/oscillator -lm
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) -DOSC_POS_BEND_CAP=8 -DOSC_POS_TEST_CAP \
	  modules/oscillator.c $(CAT_HOST_SRC) -o build/oscillator_cap -lm
	./build/oscillator
	./build/oscillator_cap
	mkdir -p build/break_fmr1 build/break_fmr2
	sed 's/osc_wtbFmBlendRampBlock(osc, mod, buf, size, gain, d0, dStep);/osc_wtbFmRampBlock(osc, mod, buf, size, gain, d0, dStep);/' \
	  $(GEN)/Oscillator.host.c > build/break_fmr1/Oscillator.host.c
	$(HOSTCC) -Ibuild/break_fmr1 $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c \
	  $(CAT_HOST_SRC) -o build/oscillator_break_fmr1 -lm
	@if ./build/oscillator_break_fmr1 >/dev/null 2>&1; then \
	  echo "oscillator_break_fmr1: FAILED (ramp wtb routing break not caught)"; exit 1; \
	else echo "oscillator_break_fmr1: caught (law FR1 fails as expected)"; fi
	sed 's/float d = d0;/float d = d0 + dStep;/' \
	  $(GEN)/Oscillator.host.c > build/break_fmr2/Oscillator.host.c
	$(HOSTCC) -Ibuild/break_fmr2 $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c \
	  $(CAT_HOST_SRC) -o build/oscillator_break_fmr2 -lm
	@if ./build/oscillator_break_fmr2 >/dev/null 2>&1; then \
	  echo "oscillator_break_fmr2: FAILED (ramp step-order break not caught)"; exit 1; \
	else echo "oscillator_break_fmr2: caught (law FR2 fails as expected)"; fi
	# S094 P1 S3 breaks: forward second read fails PW2; unlimited width slew fails PW5.
	mkdir -p build/break_pwm1 build/break_pwm2
	sed 's/const uint32_t ib = (ia - d) \& 0x3FFu;/const uint32_t ib = (ia + d) \& 0x3FFu;/' \
	  $(GEN)/Oscillator.host.c > build/break_pwm1/Oscillator.host.c
	@grep -q '(ia + d) & 0x3FFu' build/break_pwm1/Oscillator.host.c || \
	  { echo "oscillator_break_pwm1: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_pwm1 $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c \
	  $(CAT_HOST_SRC) -o build/oscillator_break_pwm1 -lm
	@if ./build/oscillator_break_pwm1 >/dev/null 2>&1; then \
	  echo "oscillator_break_pwm1: FAILED (a forward second read not caught)"; exit 1; \
	else echo "oscillator_break_pwm1: caught (law PW2 fails as expected)"; fi
	sed 's/if (d > OSC_PWM_SLEW_STEPS)/if (0)/' \
	  $(GEN)/Oscillator.host.c > build/break_pwm2/Oscillator.host.c
	@grep -q 'if (0)' build/break_pwm2/Oscillator.host.c || \
	  { echo "oscillator_break_pwm2: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_pwm2 $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c \
	  $(CAT_HOST_SRC) -o build/oscillator_break_pwm2 -lm
	@if ./build/oscillator_break_pwm2 >/dev/null 2>&1; then \
	  echo "oscillator_break_pwm2: FAILED (an unlimited width step not caught)"; exit 1; \
	else echo "oscillator_break_pwm2: caught (law PW5 fails as expected)"; fi
	# S094 P4 break: Rec planned on the Saw width table must fail PW2 and PW10.
	mkdir -p build/break_pwm3
	sed 's/pl->d = oscPwmDRec\[k\];/pl->d = oscPwmDSaw[k];/' \
	  $(GEN)/Oscillator.host.c > build/break_pwm3/Oscillator.host.c
	@grep -q 'pl->d = oscPwmDSaw\[k\];' build/break_pwm3/Oscillator.host.c || \
	  { echo "oscillator_break_pwm3: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_pwm3 $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c \
	  $(CAT_HOST_SRC) -o build/oscillator_break_pwm3 -lm
	@if ./build/oscillator_break_pwm3 >/dev/null 2>&1; then \
	  echo "oscillator_break_pwm3: FAILED (Rec width table break not caught)"; exit 1; \
	else echo "oscillator_break_pwm3: caught (laws PW2/PW10 fail as expected)"; fi
	# S109: FR3's break: the in-loop phase not rebuilt from the relative
	# phase (osc_slpFmRampBlock()'s register form) must fail FR3.
	mkdir -p build/break_slp_rel
	sed 's/^\t\tph = phr + loopStartPh;$$/\t\tph = phr;/' \
	  $(GEN)/Oscillator.host.c > build/break_slp_rel/Oscillator.host.c
	@grep -q '^		ph = phr;$$' build/break_slp_rel/Oscillator.host.c || \
	  { echo "oscillator_break_slp_rel: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_slp_rel $(HOSTFLAGS) $(OSC_HOST_INC) modules/oscillator.c \
	  $(CAT_HOST_SRC) -o build/oscillator_break_slp_rel -lm
	@if ./build/oscillator_break_slp_rel 2>&1 | grep -q 'fmramp-slp failures: [1-9]'; then \
	  echo "oscillator_break_slp_rel: caught (law FR3 fails as expected)"; \
	else echo "oscillator_break_slp_rel: FAILED"; exit 1; fi

# S101 P2 A1: also the staggered slot control (modNode_blockBegin(),
# modNode_restoreAll(), modNode_controlBlock(), the MODNODE_CTL_* bits; laws
# A1-CTL 1-4). Breaks: (1) the gap block ignoring the velocity dirty bits must
# fail A1-CTL 2; (2) every full run stepping the LFOs by 1 must fail A1-CTL 1.
modulation: $(GEN)/Oscillator.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/modulationNode.c \
	  --func modNode_interpStampOf --func modNode_setWaveInterpEnabled \
	  --func modNode_setItpReserved --func modNode_blockBegin \
	  --func modNode_restoreAll --func modNode_resetTargets \
	  --func modNode_controlBlock --func modNode_interpClaim \
	  --out $(GEN)/modulation_interp.c
	$(EX) --src $(ROOT)/Core/DSPAudio/modulationNode.c \
	  --macro MODNODE_CTL_VELO_DIRTY --macro MODNODE_CTL_FORCE \
	  --macro MODNODE_CTL_OWED --out $(GEN)/modulation_ctl_macros.inc
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/modulation.c -o build/modulation -lm
	./build/modulation
	mkdir -p build/break_a1ctl1 build/break_a1ctl2
	sed 's/if (st & (1u << i)) {/if (0) {/' $(GEN)/modulation_interp.c \
	  > build/break_a1ctl2/modulation_interp.c
	grep -q 'if (0) {' build/break_a1ctl2/modulation_interp.c || \
	  { echo "modulation_break_a1ctl2: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_a1ctl2 $(HOSTFLAGS) $(OSC_HOST_INC) modules/modulation.c \
	  -o build/modulation_break_a1ctl2 -lm
	@if ./build/modulation_break_a1ctl2 >/dev/null 2>&1; then \
	  echo "modulation_break_a1ctl2: FAILED (an ignored velocity dirty bit not caught)"; exit 1; \
	else echo "modulation_break_a1ctl2: caught (law A1-CTL 2 fails as expected)"; fi
	sed 's/(st \& MODNODE_CTL_OWED) ? 2u : 1u/1u/' $(GEN)/modulation_interp.c \
	  > build/break_a1ctl1/modulation_interp.c
	grep -q 'instrumentManager_dispatchRuntimeLfos(1u)' build/break_a1ctl1/modulation_interp.c || \
	  { echo "modulation_break_a1ctl1: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_a1ctl1 $(HOSTFLAGS) $(OSC_HOST_INC) modules/modulation.c \
	  -o build/modulation_break_a1ctl1 -lm
	@if ./build/modulation_break_a1ctl1 >/dev/null 2>&1; then \
	  echo "modulation_break_a1ctl1: FAILED (a lost LFO step not caught)"; exit 1; \
	else echo "modulation_break_a1ctl1: caught (law A1-CTL 1 fails as expected)"; fi

# S094 P1 S1: the real LFO phase law and rate table (modules/lfo.c).
# Breaks: (1) the sync writer storing the byte only (lfo_setSync() without
# its recomputation) must fail LF1; (2) lfo_calc() scaling by modNodeValue
# while synced must fail LF4.
lfo: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/lfo.h --macro LFO_SR --out $(GEN)/lfo_sr.inc
	$(EX) --src $(ROOT)/Core/DSPAudio/lfo.h --macro LFO_SINE --macro LFO_TRI \
	  --macro LFO_SAW_UP --macro LFO_SAW_DOWN --macro LFO_REC --macro LFO_NOISE \
	  --macro LFO_EXP_UP --macro LFO_EXP_DOWN \
	  --macro LFO_OS_FIRST --macro LFO_OS_SINE --macro LFO_OS_TRI \
	  --macro LFO_OS_SAW_UP --macro LFO_OS_SAW_DOWN --macro LFO_OS_REC \
	  --macro LFO_OS_NOISE --macro LFO_OS_EXP_UP --macro LFO_OS_EXP_DOWN \
	  --macro LFO_WAVE_COUNT --macro LFO_OS_RUN \
	  --macro LFO_OS_PRE --macro LFO_OS_DONE \
	  --out $(GEN)/lfo_waves.inc
	$(EX) --src $(ROOT)/Core/DSPAudio/lfoRateTable.c --object lfoRateHz \
	  --out $(GEN)/lfo_rate_table.c
	$(EX) --src $(ROOT)/Core/DSPAudio/lfo.c \
	  --func lfo_osWrap \
	  --func lfo_calc --func lfo_calcPhaseInc \
	  --func lfo_setFreq --func lfo_setSync --func lfo_stepBlock \
	  --func lfo_retriggerPhase --out $(GEN)/lfo_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/lfo.c -o build/lfo -lm
	./build/lfo
	mkdir -p build/break_lfo1 build/break_lfo2
	sed 's/lfo->sync = sync;/lfo->sync = sync; return;/' \
	  $(GEN)/lfo_funcs.c > build/break_lfo1/lfo_funcs.c
	$(HOSTCC) -Ibuild/break_lfo1 $(HOSTFLAGS) -I$(GEN) modules/lfo.c -o build/lfo_break1 -lm
	@if ./build/lfo_break1 >/dev/null 2>&1; then \
	  echo "lfo_break1: FAILED (a store-only sync writer not caught)"; exit 1; \
	else echo "lfo_break1: caught (law LF1 fails as expected)"; fi
	sed 's/= lfo->sync ? lfo->phaseInc/= 0 ? lfo->phaseInc/' \
	  $(GEN)/lfo_funcs.c > build/break_lfo2/lfo_funcs.c
	grep -q '= 0 ? lfo->phaseInc' build/break_lfo2/lfo_funcs.c || \
	  { echo "lfo_break2: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_lfo2 $(HOSTFLAGS) -I$(GEN) modules/lfo.c -o build/lfo_break2 -lm
	@if ./build/lfo_break2 >/dev/null 2>&1; then \
	  echo "lfo_break2: FAILED (a synced LFO following the overlay not caught)"; exit 1; \
	else echo "lfo_break2: caught (law LF4 fails as expected)"; fi
	# S101 P2 A1: an lfo_stepBlock() that does not step must fail LF6.
	mkdir -p build/break_lfo3
	sed 's/	lfo->phase += incInt;/	(void)incInt;/' $(GEN)/lfo_funcs.c > build/break_lfo3/lfo_funcs.c
	grep -q '(void)incInt;' build/break_lfo3/lfo_funcs.c || \
	  { echo "lfo_break3: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_lfo3 $(HOSTFLAGS) -I$(GEN) modules/lfo.c -o build/lfo_break3 -lm
	@if ./build/lfo_break3 >/dev/null 2>&1; then \
	  echo "lfo_break3: FAILED (a stepBlock that does not step not caught)"; exit 1; \
	else echo "lfo_break3: caught (law LF6 fails as expected)"; fi
	# S104 P1: a one-shot whose RUN wrap does not enter DONE must fail LF-OS1.
	mkdir -p build/break_lfo4
	sed 's|^		lfo->osState = LFO_OS_DONE; \\$$|		; \\|' \
	  $(GEN)/lfo_funcs.c > build/break_lfo4/lfo_funcs.c
	@! grep -q 'lfo->osState = LFO_OS_DONE; \\$$' build/break_lfo4/lfo_funcs.c || \
	  { echo "lfo_break4: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_lfo4 $(HOSTFLAGS) -I$(GEN) modules/lfo.c \
	  -o build/lfo_break4 -lm
	@if ./build/lfo_break4 >/dev/null 2>&1; then \
	  echo "lfo_break4: FAILED (a one-shot that never ends was not caught)"; exit 1; \
	else echo "lfo_break4: caught (LF-OS1 fails as expected)"; fi

lfo_rate_table:
	cd $(ROOT) && python3 tools/plots/gen_lfo_rate_table.py --check

# S095 P4 C3: the voice distortion curve with its makeup (modules/distortion.c)
# on the real helpers and the real generated table.
distortion: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/distortionMakeup.c \
	  --object distortion_makeup --out $(GEN)/dist_table.c
	$(EX) --src $(ROOT)/Core/DSPAudio/distortion.h \
	  --func distortion_curveSample16 --func distortion_curveSampleF \
	  --out $(GEN)/dist_curve.c
	$(EX) --src $(ROOT)/Core/DSPAudio/distortion.c \
	  --func setDistortionShape --func distortion_calcSampleFloat \
	  --out $(GEN)/dist_shape.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/distortion.c -o build/distortion -lm
	./build/distortion

dist_makeup_table:
	cd $(ROOT) && python3 tools/plots/gen_dist_makeup.py --check

# Break: the old trigger-then-drain order (-DBREAK_DRAIN_AFTER_FIRE); the
# program reports law 1 failing and exits 0 only when it does.
voice_control: | $(GEN)
	$(EX) --src $(ROOT)/Core/MIDI/MidiVoiceControl.c \
	  --func voiceControl_popPendingBatch --func voiceControl_prepareTrigger \
	  --func voiceControl_fireTrigger --func voiceControl_processPending \
	  --rename voiceControl_irqSave=sta_irqSave \
	  --rename voiceControl_irqRestore=sta_irqRestore \
	  --out $(GEN)/voice_control_pending.c
	$(HOSTCC) $(HOSTFLAGS) modules/voice_control.c -o build/voice_control -lm
	./build/voice_control
	$(HOSTCC) $(HOSTFLAGS) -DBREAK_DRAIN_AFTER_FIRE modules/voice_control.c \
	  -o build/voice_control_break -lm
	./build/voice_control_break

# S106 P4: the key hold's strip of a voice's queued hold bits (laws VS-* in
# modules/vc_strip.c). Break: the strip touches every voice (VS-1 must fail).
vc_strip: | $(GEN)
	$(EX) --src $(ROOT)/Core/MIDI/MidiVoiceControl.c \
	  --macro VOICE_TRIGGER_RING_SIZE --macro VOICE_TRIGGER_RING_MASK \
	  --typedef VoiceTriggerEvent --out $(GEN)/vcs_types.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD --macro SEQ_TRIG_LEGATO \
	  --out $(GEN)/vcs_flags.h
	$(EX) --src $(ROOT)/Core/MIDI/MidiVoiceControl.c --func voiceControl_stripHold \
	  --rename voiceControl_irqSave=sta_irqSave \
	  --rename voiceControl_irqRestore=sta_irqRestore --out $(GEN)/vcs_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/vc_strip.c -o build/vc_strip -lm
	./build/vc_strip
	mkdir -p build/break_vcs
	sed 's/if (voiceTriggerRing\[read\].voice == voice) {/if (1) {/' \
	  $(GEN)/vcs_funcs.c > build/break_vcs/vcs_funcs.c
	@grep -q 'if (1) {' build/break_vcs/vcs_funcs.c || \
	  { echo "vc_strip_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_vcs $(HOSTFLAGS) modules/vc_strip.c -o build/vc_strip_break -lm
	@if ./build/vc_strip_break >/dev/null 2>&1; then \
	  echo "vc_strip_break: FAILED (another voice's hold bit stripped)"; exit 1; \
	else echo "vc_strip_break: caught (VS-1 fails as expected)"; fi

# Break: the drain starts at 0 instead of the cursor (law 2 must fail).
sequencer: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_drainPendingAutomationTo --func seq_pendingAutomationMark \
	  --out $(GEN)/sequencer_drain.c
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_lenStart --func seq_rollClearTrack --func seq_processRollTicks \
	  --out $(GEN)/sequencer_len.c
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_restoreAutomatedParameters \
	  --out $(GEN)/sequencer_restore.c
	$(HOSTCC) $(HOSTFLAGS) modules/sequencer.c $(ROOT)/Core/Sequencer/StepScale.c \
	  -o build/sequencer -lm
	./build/sequencer
	mkdir -p build/break_seq
	sed 's/uint8_t i = seq_pending_automation_done;/uint8_t i = 0u;/' \
	  $(GEN)/sequencer_drain.c > build/break_seq/sequencer_drain.c
	$(HOSTCC) -Ibuild/break_seq $(HOSTFLAGS) modules/sequencer.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/sequencer_break -lm
	@if ./build/sequencer_break >/dev/null 2>&1; then \
	  echo "sequencer_break: FAILED (the cursor-start break was not caught)"; \
	  exit 1; else echo "sequencer_break: caught (law 2 fails as expected)"; fi
	# S104 P1: no track mask on a T7 restore must fail SQ-T7R.
	mkdir -p build/break_seq_t7
	sed 's/mask = seq_automation_dirty\[slot\] \& ~t6Keep;/mask = seq_automation_dirty[slot];/' \
	  $(GEN)/sequencer_restore.c > build/break_seq_t7/sequencer_restore.c
	@! grep -q 'seq_automation_dirty\[slot\] \& ~t6Keep' build/break_seq_t7/sequencer_restore.c || \
	  { echo "sequencer_break_t7: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_seq_t7 -I$(GEN) $(HOSTFLAGS) modules/sequencer.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/sequencer_break_t7 -lm
	@if ./build/sequencer_break_t7 >/dev/null 2>&1; then \
	  echo "sequencer_break_t7: FAILED (the T7 restore mask was not caught)"; \
	  exit 1; else echo "sequencer_break_t7: caught (SQ-T7R fails as expected)"; fi

# S093 P4: law AL-T. seq_trackStepSamples() against the real step-scale table
# and a double-precision reference. Break: the tick product in 32 bits (it
# overflows at every tempo) must fail AL-T.
seq_steplen: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c --func seq_trackStepSamples \
	  --out $(GEN)/seq_stepsamples.c
	$(HOSTCC) $(HOSTFLAGS) -I$(ROOT)/Core/Sequencer modules/seq_steplen.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_steplen -lm
	./build/seq_steplen
	mkdir -p build/break_steplen
	sed 's/const uint64_t ticksQ8 = (uint64_t)stepScale_ticksQ8(scale);/const uint32_t ticksQ8 = stepScale_ticksQ8(scale);/' \
	  $(GEN)/seq_stepsamples.c > build/break_steplen/seq_stepsamples.c
	@grep -q 'const uint32_t ticksQ8' build/break_steplen/seq_stepsamples.c || \
	  { echo "seq_steplen_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_steplen $(HOSTFLAGS) -I$(ROOT)/Core/Sequencer \
	  modules/seq_steplen.c $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_steplen_break -lm
	@if ./build/seq_steplen_break >/dev/null 2>&1; then \
	  echo "seq_steplen_break: FAILED (the 32-bit product was not caught)"; \
	  exit 1; else echo "seq_steplen_break: caught (AL-T fails as expected)"; fi

# S104 P1: step conditions 1:- / !1- and the renumbered list; the repeat
# counter's wrap. Break: the old 255 -> 0 wrap must fail law SC-WRAP.
seq_conditions: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_repeatCountNext --func seq_conditionRepeatPasses \
	  --func seq_conditionEval --func seq_rampConditionPredict \
	  --out $(GEN)/seq_conditions_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/seq_conditions.c -o build/seq_conditions -lm
	./build/seq_conditions
	mkdir -p build/break_seqcond
	sed 's/return (uint8_t)((c == 255u) ? 4u : (c + 1u));/return (uint8_t)(c + 1u);/' \
	  $(GEN)/seq_conditions_funcs.c > build/break_seqcond/seq_conditions_funcs.c
	@grep -q 'return (uint8_t)(c + 1u);' build/break_seqcond/seq_conditions_funcs.c || \
	  { echo "seq_conditions_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_seqcond $(HOSTFLAGS) modules/seq_conditions.c \
	  -o build/seq_conditions_break -lm
	@if ./build/seq_conditions_break >/dev/null 2>&1; then \
	  echo "seq_conditions_break: FAILED (the 255 -> 0 wrap was not caught)"; \
	  exit 1; else echo "seq_conditions_break: caught (SC-WRAP fails as expected)"; fi

# S106 P7: the 64-bit Scene automation restore mask, laws SM-1 .. SM-6 in
# modules/seq_scenemask.c. Break: the 32 guard (SM-5 fails) and the 32-bit
# shift (SM-1 fails).
seq_scenemask: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_sceneAutoUpdate --func seq_sceneAutoRead \
	  --func seq_markSceneAutomationBit --func seq_clearSceneAutomationBit \
	  --out $(GEN)/seq_scenemask_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/seq_scenemask.c \
	  -o build/seq_scenemask -lm
	./build/seq_scenemask
	mkdir -p build/break_scenemask_guard
	sed 's/if (index >= 64u)/if (index >= 32u)/' \
	  $(GEN)/seq_scenemask_funcs.c > build/break_scenemask_guard/seq_scenemask_funcs.c
	@grep -q 'if (index >= 32u)' build/break_scenemask_guard/seq_scenemask_funcs.c || \
	  { echo "seq_scenemask_break_guard: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scenemask_guard -I$(GEN) $(HOSTFLAGS) \
	  modules/seq_scenemask.c -o build/seq_scenemask_break_guard -lm
	@if ./build/seq_scenemask_break_guard >/dev/null 2>&1; then \
	  echo "seq_scenemask_break_guard: FAILED (the 32 guard was not caught)"; \
	  exit 1; else echo "seq_scenemask_break_guard: caught (SM-5 fails as expected)"; fi
	mkdir -p build/break_scenemask_shift
	sed 's/seq_sceneAutoUpdate(0u, 1ull << index);/seq_sceneAutoUpdate(0u, (uint64_t)(1u << index));/' \
	  $(GEN)/seq_scenemask_funcs.c > build/break_scenemask_shift/seq_scenemask_funcs.c
	@grep -q '(uint64_t)(1u << index)' build/break_scenemask_shift/seq_scenemask_funcs.c || \
	  { echo "seq_scenemask_break_shift: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scenemask_shift -I$(GEN) $(HOSTFLAGS) \
	  modules/seq_scenemask.c -o build/seq_scenemask_break_shift -lm
	@if ./build/seq_scenemask_break_shift >/dev/null 2>&1; then \
	  echo "seq_scenemask_break_shift: FAILED (the 32-bit shift was not caught)"; \
	  exit 1; else echo "seq_scenemask_break_shift: caught (SM-1 fails as expected)"; fi

# S106 P7: the shared runtime-type guard on reads and writes, laws TG-1 ..
# TG-5 in modules/im_typeguard.c. Break: the inclusive range test; TG-4 must
# fail.
im_typeguard: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.c \
	  --func instrumentManager_descriptorInEntry \
	  --out $(GEN)/im_typeguard_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/im_typeguard.c \
	  -o build/im_typeguard
	./build/im_typeguard
	mkdir -p build/break_typeguard
	sed 's/descriptor < own->descriptors + own->descriptor_count/descriptor <= own->descriptors + own->descriptor_count/' \
	  $(GEN)/im_typeguard_funcs.c > build/break_typeguard/im_typeguard_funcs.c
	@grep -q 'descriptor <= own->descriptors' build/break_typeguard/im_typeguard_funcs.c || \
	  { echo "im_typeguard_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_typeguard -I$(GEN) $(HOSTFLAGS) \
	  modules/im_typeguard.c -o build/im_typeguard_break
	@if ./build/im_typeguard_break >/dev/null 2>&1; then \
	  echo "im_typeguard_break: FAILED (the inclusive range was not caught)"; \
	  exit 1; else echo "im_typeguard_break: caught (TG-4 fails as expected)"; fi

# S106 P7: the Scene target table after D1 and layout B, laws ST-1 .. ST-7 in
# modules/scene_targets.c. Breaks: the lane decode's index - 29u (ST-3 must
# fail); valid() ignoring gen_laneInUse() (ST-5 must fail; assessment A1).
scene_targets: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneModTargets.h \
	  --typedef scene_mod_target_kind_t --typedef scene_mod_target_use_t \
	  --typedef scene_mod_target_descriptor_t \
	  --macro SCENE_MOD_GEN_LANES --macro SCENE_MOD_GEN_LANE_COUNT \
	  --out $(GEN)/scene_targets_types.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneModTargets.c \
	  --macro SCENE_MOD_TARGET_BASE --macro SCENE_MOD_TARGET_ID \
	  --macro SCENE_MOD_TARGET_COUNT --macro SCENE_MOD_GEN_LANE_ROW \
	  --object scene_mod_targets \
	  --func sceneModTarget_isSceneTarget \
	  --func sceneModTarget_indexFromId --func sceneModTarget_idFromIndex \
	  --func sceneModTarget_copyPadded \
	  --func sceneModTarget_descriptor --func sceneModTarget_valid \
	  --func sceneModTarget_genLaneOf --func sceneModTarget_genLaneId \
	  --func sceneModTarget_genLaneRetarget \
	  --func sceneModTarget_formatShort --func sceneModTarget_formatFull \
	  --func sceneModTarget_step --func sceneModTarget_count \
	  --out $(GEN)/scene_targets_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/scene_targets.c \
	  -o build/scene_targets -lm
	./build/scene_targets
	mkdir -p build/break_scene_targets
	sed 's/(uint8_t)(index - 29u)/(uint8_t)(index - 28u)/' \
	  $(GEN)/scene_targets_funcs.c > build/break_scene_targets/scene_targets_funcs.c
	@grep -q '(uint8_t)(index - 28u)' build/break_scene_targets/scene_targets_funcs.c || \
	  { echo "scene_targets_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scene_targets -I$(GEN) $(HOSTFLAGS) \
	  modules/scene_targets.c -o build/scene_targets_break -lm
	@if ./build/scene_targets_break >/dev/null 2>&1; then \
	  echo "scene_targets_break: FAILED (the shifted lane decode was not caught)"; \
	  exit 1; else echo "scene_targets_break: caught (ST-3 fails as expected)"; fi
	# S106 P7 assessment A1: valid() no longer asks the engine; ST-5 must fail.
	mkdir -p build/break_scene_targets_inuse
	sed 's/gen_laneInUse(track, lane))/1u)/' \
	  $(GEN)/scene_targets_funcs.c > build/break_scene_targets_inuse/scene_targets_funcs.c
	@grep -q 'sceneModTarget_genLaneOf(id, &track, &lane) &&' build/break_scene_targets_inuse/scene_targets_funcs.c && \
	  ! grep -q 'gen_laneInUse(track, lane))' build/break_scene_targets_inuse/scene_targets_funcs.c || \
	  { echo "scene_targets_break_inuse: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scene_targets_inuse -I$(GEN) $(HOSTFLAGS) \
	  modules/scene_targets.c -o build/scene_targets_break_inuse -lm
	@if ./build/scene_targets_break_inuse >/dev/null 2>&1; then \
	  echo "scene_targets_break_inuse: FAILED (a lane valid without its type was not caught)"; \
	  exit 1; else echo "scene_targets_break_inuse: caught (ST-5 fails as expected)"; fi
	# S106 P8 (W3): the copied lane stays on its source track; ST-8 must fail.
	mkdir -p build/break_scene_targets_retarget
	sed 's/? sceneModTarget_genLaneId(dst_track, lane)/? id/' \
	  $(GEN)/scene_targets_funcs.c > build/break_scene_targets_retarget/scene_targets_funcs.c
	@grep -q 'moved = (track == src_track) ? id' build/break_scene_targets_retarget/scene_targets_funcs.c || \
	  { echo "scene_targets_break_retarget: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scene_targets_retarget -I$(GEN) $(HOSTFLAGS) \
	  modules/scene_targets.c -o build/scene_targets_break_retarget -lm
	@if ./build/scene_targets_break_retarget >/dev/null 2>&1; then \
	  echo "scene_targets_break_retarget: FAILED (the unmoved lane was not caught)"; \
	  exit 1; else echo "scene_targets_break_retarget: caught (ST-8 fails as expected)"; fi

# S106 P7: the generator Scene block and its AutoSave cells, laws SG-1..SG-3
# and SG-5..SG-7 in modules/scene_gen.c. Break: the cell base 76 -> 77;
# SG-1 and SG-5 must fail.
scene_gen: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h \
	  --macro SCENE_GEN_LANES --macro SCENE_GEN_OFFSET_TYPE \
	  --macro SCENE_GEN_OFFSET_LANE --macro SCENE_GEN_OFFSET_MORPH \
	  --macro SCENE_GEN_BYTES \
	  --typedef scene_gen_settings_t --typedef scene_settings_t \
	  --out $(GEN)/scene_gen_types.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.h \
	  --typedef autosave_scene_parameter_t \
	  --out $(GEN)/scene_gen_av.h
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.h \
	  --typedef storage_status_t \
	  --out $(GEN)/scene_gen_st.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.c \
	  --func scene_storeParameterByte --func scene_setGenByte \
	  --out $(GEN)/scene_gen_scenedata.c
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.c \
	  --func autosave_getSceneParameter \
	  --out $(GEN)/scene_gen_autosave.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.c \
	  --func storage_trimLeft --func storage_parseU8 \
	  --func storage_parseCsvU8 \
	  --out $(GEN)/scene_gen_storage.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/filesystem.c \
	  --func filesystem_appendChar --func filesystem_appendText \
	  --func filesystem_appendU16 \
	  --func filesystem_formatAssignmentCsvU8Line \
	  --out $(GEN)/scene_gen_filesystem.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/scene_gen.c \
	  -o build/scene_gen -lm
	./build/scene_gen
	mkdir -p build/break_scene_gen
	sed 's/(uint8_t)(AUTOSAVE_SCENE_PARAM_GEN_BASE + offset)/(uint8_t)(77u + offset)/' \
	  $(GEN)/scene_gen_scenedata.c > build/break_scene_gen/scene_gen_scenedata.c
	@grep -q '(uint8_t)(77u + offset)' build/break_scene_gen/scene_gen_scenedata.c || \
	  { echo "scene_gen_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_scene_gen -I$(GEN) $(HOSTFLAGS) \
	  modules/scene_gen.c -o build/scene_gen_break -lm
	@if ./build/scene_gen_break >/dev/null 2>&1; then \
	  echo "scene_gen_break: FAILED (the shifted cell base was not caught)"; \
	  exit 1; else echo "scene_gen_break: caught (SG-1/SG-5 fail as expected)"; fi

# S106 P7: RE5, every direct whole-Scene writer notifies (modules/
# scene_replaced.py). Break: the filesystem calls deleted; SR-1 must fail.
scene_replaced: | $(GEN)
	python3 modules/scene_replaced.py $(ROOT)
	mkdir -p build/break_replaced/Core/Hardware/SD \
	  build/break_replaced/Core/Bank/Scene/Preset
	sed '/S106 P7 RE5/d' $(ROOT)/Core/Hardware/SD/filesystem.c \
	  > build/break_replaced/Core/Hardware/SD/filesystem.c
	sed '/S106 P7 RE5/d' $(ROOT)/Core/Bank/Scene/Preset/presetManager.c \
	  > build/break_replaced/Core/Bank/Scene/Preset/presetManager.c
	@grep -q 'scene_settingsReplaced' build/break_replaced/Core/Hardware/SD/filesystem.c && \
	  { echo "scene_replaced_break: sed did not apply"; exit 1; } || true
	@if python3 modules/scene_replaced.py build/break_replaced >/dev/null 2>&1; then \
	  echo "scene_replaced_break: FAILED (a missing notify was not caught)"; \
	  exit 1; else echo "scene_replaced_break: caught (SR-1 fails as expected)"; fi

# S106 P7: the type-agnostic generator engine and the routed read, laws GE-1
# .. GE-14 and GR-1 .. GR-7 in modules/gen_engine.c. The test type tst is the
# module's own row, field table and build(). Break: gen_passes() inverted;
# GE-9 must fail.
gen_engine: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --macro SEQ_LIVE_ARP_NO_NOTE \
	  --func seq_stepRead --func seq_stepAutoCount \
	  --out $(GEN)/gen_engine_seqfuncs.c
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/gen_engine.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_engine -lm
	./build/gen_engine
	mkdir -p build/break_gen_engine
	sed 's/if ((d->flags \& GEN_F_PASS_WHEN_EMPTY) == 0u)/if ((d->flags \& GEN_F_PASS_WHEN_EMPTY) != 0u)/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  > build/break_gen_engine/GeneratorEngine.c
	@grep -q 'GEN_F_PASS_WHEN_EMPTY) != 0u' build/break_gen_engine/GeneratorEngine.c || \
	  { echo "gen_engine_break: sed did not apply"; exit 1; }
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/gen_engine.c \
	  build/break_gen_engine/GeneratorEngine.c \
	  -o build/gen_engine_break -lm
	@if ./build/gen_engine_break >/dev/null 2>&1; then \
	  echo "gen_engine_break: FAILED (the inverted pass rule was not caught)"; \
	  exit 1; else echo "gen_engine_break: caught (GE-9 fails as expected)"; fi
	# S106 P8 (Q12): ato kept from the old byte; GE-11 must fail.
	# (S106 P9: the anchor is the ato term alone; the type byte now also
	# takes the aux default on the next line.)
	mkdir -p build/break_gen_engine_ato
	sed 's/((d->flags \& GEN_F_ATO_ON) ? GEN_ATO_BIT : 0u)/((g->type[track] \& GEN_ATO_BIT) ? GEN_ATO_BIT : 0u)/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  > build/break_gen_engine_ato/GeneratorEngine.c
	@grep -q 'g->type\[track\] & GEN_ATO_BIT) ? GEN_ATO_BIT' build/break_gen_engine_ato/GeneratorEngine.c || \
	  { echo "gen_engine_break_ato: sed did not apply"; exit 1; }
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/gen_engine.c \
	  build/break_gen_engine_ato/GeneratorEngine.c \
	  -o build/gen_engine_break_ato -lm
	@if ./build/gen_engine_break_ato >/dev/null 2>&1; then \
	  echo "gen_engine_break_ato: FAILED (ato kept was not caught)"; \
	  exit 1; else echo "gen_engine_break_ato: caught (GE-11 fails as expected)"; fi
	# S106 P9: the live arp's guard ignored (the press and the next grid
	# step would flam); GR-8 must fail.
	mkdir -p build/break_gen_engine_guard
	sed 's/return (uint8_t)(seq_liveArpGuard\[track\] == 0u);/return 1u;/' \
	  $(GEN)/gen_engine_seqfuncs.c > build/break_gen_engine_guard/gen_engine_seqfuncs.c
	@grep -q '        return 1u;' build/break_gen_engine_guard/gen_engine_seqfuncs.c && \
	  ! grep -q 'seq_liveArpGuard\[track\] == 0u' build/break_gen_engine_guard/gen_engine_seqfuncs.c || \
	  { echo "gen_engine_break_guard: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_engine_guard $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/gen_engine.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_engine_break_guard -lm
	@if ./build/gen_engine_break_guard >/dev/null 2>&1; then \
	  echo "gen_engine_break_guard: FAILED (an ignored guard was not caught)"; \
	  exit 1; else echo "gen_engine_break_guard: caught (GR-8 fails as expected)"; fi
	# S106 P9 F3: OFF_MID's negatives decoded one off (value - m - 1 below
	# the middle, so 62 reads -2 and 0 reads -64); GE-16 must fail.
	mkdir -p build/break_gen_engine_offmid
	sed 's/return (int16_t)((int16_t)value < m ? (int16_t)value - m$$/return (int16_t)((int16_t)value < m ? (int16_t)value - m - 1/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  > build/break_gen_engine_offmid/GeneratorEngine.c
	@grep -q 'value < m ? (int16_t)value - m - 1' build/break_gen_engine_offmid/GeneratorEngine.c || \
	  { echo "gen_engine_break_offmid: sed did not apply"; exit 1; }
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/gen_engine.c \
	  build/break_gen_engine_offmid/GeneratorEngine.c \
	  -o build/gen_engine_break_offmid -lm
	@if ./build/gen_engine_break_offmid >/dev/null 2>&1; then \
	  echo "gen_engine_break_offmid: FAILED (a shifted OFF_MID decode was not caught)"; \
	  exit 1; else echo "gen_engine_break_offmid: caught (GE-16 fails as expected)"; fi
	# S106 P9 Step Multiple: gen_auxSet() keeps only ato (the type id lost,
	# so the track turns off); GE-17 must fail.
	mkdir -p build/break_gen_engine_aux
	sed 's/(uint8_t)((g->type\[track\] \& (uint8_t)~GEN_AUX_MASK) |/(uint8_t)((g->type[track] \& GEN_ATO_BIT) |/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  > build/break_gen_engine_aux/GeneratorEngine.c
	@grep -q '(uint8_t)((g->type\[track\] & GEN_ATO_BIT) |' build/break_gen_engine_aux/GeneratorEngine.c || \
	  { echo "gen_engine_break_aux: sed did not apply"; exit 1; }
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/gen_engine.c \
	  build/break_gen_engine_aux/GeneratorEngine.c \
	  -o build/gen_engine_break_aux -lm
	@if ./build/gen_engine_break_aux >/dev/null 2>&1; then \
	  echo "gen_engine_break_aux: FAILED (a lost type id was not caught)"; \
	  exit 1; else echo "gen_engine_break_aux: caught (GE-17 fails as expected)"; fi

# S106 P7: the Generator page's cell logic, laws MG-1 .. MG-12 in
# modules/menu_genfield.c (S106 P8: MG-8..MG-12, the field helpers). Breaks:
# the field merge replaced by an assignment (MG-3); the browse ignoring edit
# mode (MG-7, A2); the held write losing the step's own bits (MG-9); the
# field clamp at 127 (MG-12).
menu_genfield: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/Preset/ParameterArray.h \
	  --enum ParamEnums --out $(GEN)/menu_genfield_ids.h
	$(EX) --src $(ROOT)/Core/Menu/menu.c \
	  --func menu_isGenParam --func menu_genCellVisible \
	  --func menu_genCellValue --func menu_genCellCommit \
	  --func menu_genCellField --func menu_genCellLaneTarget \
	  --func menu_genStoredToCell --func menu_genNormalCellValue \
	  --func menu_genHeldLaneByte --func menu_genSearchBit \
	  --func menu_genCellSearchHit --func menu_genFieldMax \
	  --out $(GEN)/menu_genfield_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/menu_genfield.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/menu_genfield -lm
	./build/menu_genfield
	mkdir -p build/break_menu_genfield
	sed 's/gen_fieldMergeLane(f, old, (uint8_t)value)/(uint8_t)value/' \
	  $(GEN)/menu_genfield_funcs.c > build/break_menu_genfield/menu_genfield_funcs.c
	@grep -q 'scene_setGenByte(s, off, (uint8_t)value)' build/break_menu_genfield/menu_genfield_funcs.c || \
	  { echo "menu_genfield_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_menu_genfield $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h \
	  modules/menu_genfield.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/menu_genfield_break -lm
	@if ./build/menu_genfield_break >/dev/null 2>&1; then \
	  echo "menu_genfield_break: FAILED (the lost lane bits were not caught)"; \
	  exit 1; else echo "menu_genfield_break: caught (MG-3 fails as expected)"; fi
	# S106 P7 assessment A2: the browse ignores edit mode; MG-7 must fail.
	mkdir -p build/break_menu_genfield_browse
	sed 's/(menu_genBrowsing \&\& editModeActive) ? menu_genCandidate/menu_genBrowsing ? menu_genCandidate/' \
	  $(GEN)/menu_genfield_funcs.c > build/break_menu_genfield_browse/menu_genfield_funcs.c
	@grep -q 'return menu_genBrowsing ? menu_genCandidate' build/break_menu_genfield_browse/menu_genfield_funcs.c || \
	  { echo "menu_genfield_break_browse: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_menu_genfield_browse $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h \
	  modules/menu_genfield.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/menu_genfield_break_browse -lm
	@if ./build/menu_genfield_break_browse >/dev/null 2>&1; then \
	  echo "menu_genfield_break_browse: FAILED (an abandoned browse was not caught)"; \
	  exit 1; else echo "menu_genfield_break_browse: caught (MG-7 fails as expected)"; fi
	# S106 P8 (W4, L10): a held write ignores the step's own lane byte;
	# MG-9 must fail.
	mkdir -p build/break_menu_genfield_held
	sed 's/haveStep ? stepLane : /haveStep ? 0u : /' \
	  $(GEN)/menu_genfield_funcs.c > build/break_menu_genfield_held/menu_genfield_funcs.c
	@grep -q 'haveStep ? 0u : ' build/break_menu_genfield_held/menu_genfield_funcs.c || \
	  { echo "menu_genfield_break_held: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_menu_genfield_held $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/menu_genfield.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/menu_genfield_break_held -lm
	@if ./build/menu_genfield_break_held >/dev/null 2>&1; then \
	  echo "menu_genfield_break_held: FAILED (the lost step bits were not caught)"; \
	  exit 1; else echo "menu_genfield_break_held: caught (MG-9 fails as expected)"; fi
	# S106 P8 (SD-4): the field clamp at 127; MG-12 must fail.
	mkdir -p build/break_menu_genfield_clamp
	sed 's/return f ? (uint8_t)(f->count - 1u) : 0u;/return f ? 127u : 0u;/' \
	  $(GEN)/menu_genfield_funcs.c > build/break_menu_genfield_clamp/menu_genfield_funcs.c
	@grep -q 'return f ? 127u : 0u;' build/break_menu_genfield_clamp/menu_genfield_funcs.c || \
	  { echo "menu_genfield_break_clamp: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_menu_genfield_clamp $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h modules/menu_genfield.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/menu_genfield_break_clamp -lm
	@if ./build/menu_genfield_break_clamp >/dev/null 2>&1; then \
	  echo "menu_genfield_break_clamp: FAILED (the 127 clamp was not caught)"; \
	  exit 1; else echo "menu_genfield_break_clamp: caught (MG-12 fails as expected)"; fi

# S106 P8: the arpeggiator type, laws GA-1 .. GA-20 in modules/gen_arp.c
# (S106 P9: GA-15 .. GA-18, the live arp's notes; break: an unsorted chord;
# P9 follow-ups F1-F3: GA-19, GA-20; breaks: velocity per window, octaves;
# P9 Step Multiple: GA-21, GA-22; break: the in-step position dropped)
# (GeneratorArp.c included over the firmware engine). Breaks: a rel step made
# exclusive (GA-2 must fail); shf's step forced to 2 (GA-7 must fail).
gen_arp: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_ROLL_SUS --macro SEQ_ROLL_LEG --macro SEQ_ROLL_SL \
	  --macro SEQ_ROLL_HOLDS --macro SEQ_ROLL_LEGATO \
	  --out $(GEN)/gen_arp_roll.h
	$(HOSTCC) $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp -lm
	./build/gen_arp
	mkdir -p build/break_gen_arp
	sed 's/endRel = t;            \/\* an empty rel: inclusive \*\//w--; endRel = t;/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorArp.c > build/break_gen_arp/GeneratorArp.c
	@grep -q 'w--; endRel = t;' build/break_gen_arp/GeneratorArp.c || \
	  { echo "gen_arp_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_arp $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp_break -lm
	@if ./build/gen_arp_break >/dev/null 2>&1; then \
	  echo "gen_arp_break: FAILED (an exclusive rel was not caught)"; \
	  exit 1; else echo "gen_arp_break: caught (GA-2 fails as expected)"; fi
	mkdir -p build/break_gen_arp_shf
	sed 's/q->shfA = a;/q->shfA = 2u;/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorArp.c > build/break_gen_arp_shf/GeneratorArp.c
	@grep -q 'q->shfA = 2u;' build/break_gen_arp_shf/GeneratorArp.c || \
	  { echo "gen_arp_break_shf: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_arp_shf $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp_break_shf -lm
	@if ./build/gen_arp_break_shf >/dev/null 2>&1; then \
	  echo "gen_arp_break_shf: FAILED (a non-permutation shf was not caught)"; \
	  exit 1; else echo "gen_arp_break_shf: caught (GA-7 fails as expected)"; fi
	# S106 P9: the live chord left in press order (its sort removed), so
	# the up order no longer runs low to high from the root; GA-16 must fail.
	mkdir -p build/break_gen_arp_chord
	sed 's/            for (j = i; j > 0u \&\& chord\[j - 1u\] > x; j--)/            for (j = i; 0; j--)/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorArp.c > build/break_gen_arp_chord/GeneratorArp.c
	@grep -q '            for (j = i; 0; j--)' build/break_gen_arp_chord/GeneratorArp.c || \
	  { echo "gen_arp_break_chord: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_arp_chord $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp_break_chord -lm
	@if ./build/gen_arp_break_chord >/dev/null 2>&1; then \
	  echo "gen_arp_break_chord: FAILED (an unsorted chord was not caught)"; \
	  exit 1; else echo "gen_arp_break_chord: caught (GA-16 fails as expected)"; fi
	# S106 P9 F1: the Pattern arp's velocity back on the window index k
	# (every plain step k = 0, so h-l never alternates); GA-19 must fail.
	mkdir -p build/break_gen_arp_vel
	sed 's/gen_arpVelocity(velPat, in.vel, vk++,/gen_arpVelocity(velPat, in.vel, k,/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorArp.c > build/break_gen_arp_vel/GeneratorArp.c
	@grep -q 'gen_arpVelocity(velPat, in.vel, k,' build/break_gen_arp_vel/GeneratorArp.c || \
	  { echo "gen_arp_break_vel: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_arp_vel $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp_break_vel -lm
	@if ./build/gen_arp_break_vel >/dev/null 2>&1; then \
	  echo "gen_arp_break_vel: FAILED (a per-window velocity was not caught)"; \
	  exit 1; else echo "gen_arp_break_vel: caught (GA-19 fails as expected)"; fi
	# S106 P9 F2: the octave taken from the interval index, not the
	# repeat (i % nOfs for i / nOfs); GA-2, GA-9 and GA-20 must fail.
	mkdir -p build/break_gen_arp_oct
	sed 's|12 \* (int16_t)(i / nOfs)|12 * (int16_t)(i % nOfs)|' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorArp.c > build/break_gen_arp_oct/GeneratorArp.c
	@grep -q '12 \* (int16_t)(i % nOfs)' build/break_gen_arp_oct/GeneratorArp.c || \
	  { echo "gen_arp_break_oct: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_arp_oct $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp_break_oct -lm
	@if ./build/gen_arp_break_oct >/dev/null 2>&1; then \
	  echo "gen_arp_break_oct: FAILED (a wrong octave repeat was not caught)"; \
	  exit 1; else echo "gen_arp_break_oct: caught (GA-2, GA-9, GA-20 fail as expected)"; fi
	# S106 P9 Step Multiple: the in-step position left out of the store, so
	# every repeat lands on its step's start; GA-21 must fail.
	mkdir -p build/break_gen_arp_pos
	sed 's/(uint8_t)(gen_arpPosCode\[pos6 % 6u\] << GEN_POS_SHIFT)/(uint8_t)0u/' \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorArp.c > build/break_gen_arp_pos/GeneratorArp.c
	@grep -q '                    (uint8_t)0u);' build/break_gen_arp_pos/GeneratorArp.c || \
	  { echo "gen_arp_break_pos: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_gen_arp_pos $(HOSTFLAGS) -DGEN_HOST_TEST $(GEN_HOST_INC) \
	  -include gen_host.h -include gen_arp_roll.h modules/gen_arp.c \
	  $(ROOT)/Core/Bank/Scene/Pattern/GeneratorEngine.c \
	  -o build/gen_arp_break_pos -lm
	@if ./build/gen_arp_break_pos >/dev/null 2>&1; then \
	  echo "gen_arp_break_pos: FAILED (a lost in-step position was not caught)"; \
	  exit 1; else echo "gen_arp_break_pos: caught (GA-21 fails as expected)"; fi

# S104 P1: tempo in 1/100 BPM (laws in modules/seq_tempo.c). Break: the
# integer 60000 / bpm period must fail TP-PERIOD at 133.00.
seq_tempo: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_calcDeltaT --func seq_updateTempoEff \
	  --func seq_setTempoCenti --func seq_getTempoCenti \
	  --func seq_setTempoNudge --func seq_getTempoNudge \
	  --func seq_getBpm --out $(GEN)/seq_tempo_funcs.c
	$(HOSTCC) $(HOSTFLAGS) -I$(GEN) modules/seq_tempo.c -o build/seq_tempo -lm
	./build/seq_tempo
	mkdir -p build/break_tempo
	sed 's|(60000.0f / bpm)|(float)(60000u / (uint32_t)bpm)|' \
	  $(GEN)/seq_tempo_funcs.c > build/break_tempo/seq_tempo_funcs.c
	@grep -q '(float)(60000u / (uint32_t)bpm)' build/break_tempo/seq_tempo_funcs.c || \
	  { echo "seq_tempo_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tempo $(HOSTFLAGS) modules/seq_tempo.c \
	  -o build/seq_tempo_break -lm
	@if ./build/seq_tempo_break >/dev/null 2>&1; then \
	  echo "seq_tempo_break: FAILED (the integer period was not caught)"; \
	  exit 1; else echo "seq_tempo_break: caught (TP-PERIOD fails as expected)"; fi

# S106 P4: the rlt values (0..13 and corrupt bytes) through the real trigger
# helpers, laws RC-* in modules/seq_rollclass.c. Break: the old `roll > 0`
# rate test must fail RC-2 (a value 10..255 reached the roll engine).
# S106 P5 revisions F1: the key-ownership laws KH-4..KH-6; break: a first
# trigger without SEQ_TRIG_KEY no longer clears ownership (KH-4 must fail).
seq_rollclass: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_ROLL_RATE_MAX --macro SEQ_ROLL_SUS --macro SEQ_ROLL_LEG \
	  --macro SEQ_ROLL_SL --macro SEQ_ROLL_REL --macro SEQ_ROLL_VALUE_MAX \
	  --macro SEQ_ROLL_IS_RATE --macro SEQ_ROLL_HOLDS --macro SEQ_ROLL_LEGATO \
	  --macro SEQ_ROLL_IS_REL --macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD \
	  --macro SEQ_TRIG_LEGATO --macro SEQ_TRIG_KEY --out $(GEN)/rc_macros.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --typedef pat_step_specials_t --out $(GEN)/rc_pd.h
	$(EX) --src $(ROOT)/Core/Hardware/triggerJacks.h --typedef triggerMode \
	  --out $(GEN)/rc_trig.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.h \
	  --typedef instrument_type_t --out $(GEN)/rc_imt.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --func seq_susHoldClear --func seq_susHoldEnd --func seq_susHoldReleaseAll \
	  --func seq_keyOwnUpdate --func seq_keyOwnTake \
	  --func seq_triggerVoiceEx --func seq_lenStart --func seq_relStart \
	  --func seq_firePlainStep --func seq_fireStepTrigger --func seq_stepNoTrigger \
	  --func seq_keyHoldFlags --func seq_keyHoldBegin --func seq_keyHoldEnd \
	  --func seq_releaseTrackHolds \
	  --func seq_liveArpFire --func seq_processLiveArpTicks \
	  --func seq_liveArpBegin --func seq_liveArpSet --func seq_liveArpEnd \
	  --func seq_liveArpTakeFired \
	  --func seq_liveArpInterval --func seq_liveArpStepEvent \
	  --out $(GEN)/rc_funcs.c
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c \
	  --macro SEQ_LIVE_ARP_NO_NOTE --macro SEQ_LIVE_ARP_ANCHOR \
	  --macro SEQ_LIVE_ARP_FROM_CLOCK --object seq_liveArpSixthTim \
	  --out $(GEN)/rc_livearp.h
	$(HOSTCC) $(HOSTFLAGS) modules/seq_rollclass.c $(ROOT)/Core/Sequencer/StepScale.c \
	  -o build/seq_rollclass -lm
	./build/seq_rollclass
	mkdir -p build/break_rollclass
	sed 's/#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) >= 1u && (r) <= SEQ_ROLL_RATE_MAX))/#define SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) > 0u))/' \
	  $(GEN)/rc_macros.h > build/break_rollclass/rc_macros.h
	@grep -q 'SEQ_ROLL_IS_RATE(r) ((uint8_t)((r) > 0u))' build/break_rollclass/rc_macros.h || \
	  { echo "seq_rollclass_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break -lm
	@if ./build/seq_rollclass_break >/dev/null 2>&1; then \
	  echo "seq_rollclass_break: FAILED (a non-rate value reached the roll engine)"; \
	  exit 1; else echo "seq_rollclass_break: caught (RC-2 fails as expected)"; fi
	mkdir -p build/break_rollclass_hold
	sed 's/        seq_susHoldMask |= (uint8_t)(1u << track);/        (void)0;/' \
	  $(GEN)/rc_funcs.c > build/break_rollclass_hold/rc_funcs.c
	@grep -q '        (void)0;' build/break_rollclass_hold/rc_funcs.c || \
	  { echo "seq_rollclass_break_hold: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass_hold $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_hold -lm
	@if ./build/seq_rollclass_break_hold >/dev/null 2>&1; then \
	  echo "seq_rollclass_break_hold: FAILED (a sus step that sets no hold bit)"; \
	  exit 1; else echo "seq_rollclass_break_hold: caught (RC-4 fails as expected)"; fi
	mkdir -p build/break_rollclass_kh
	sed 's/if (!voiceControl_stripHold(track))/if (1)/' \
	  $(GEN)/rc_funcs.c > build/break_rollclass_kh/rc_funcs.c
	@grep -q 'if (1)' build/break_rollclass_kh/rc_funcs.c || \
	  { echo "seq_rollclass_break_kh: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass_kh $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_kh -lm
	@if ./build/seq_rollclass_break_kh >/dev/null 2>&1; then \
	  echo "seq_rollclass_break_kh: FAILED (a release over a queued trigger)"; \
	  exit 1; else echo "seq_rollclass_break_kh: caught (KH-3 fails as expected)"; fi
	mkdir -p build/break_rollclass_own
	sed 's/seq_keyOwnUpdate(voiceNr, (uint8_t)((flags \& SEQ_TRIG_KEY) != 0u));/if ((flags \& SEQ_TRIG_KEY) != 0u) seq_keyOwnUpdate(voiceNr, 1u);/' \
	  $(GEN)/rc_funcs.c > build/break_rollclass_own/rc_funcs.c
	@grep -q 'if ((flags & SEQ_TRIG_KEY) != 0u) seq_keyOwnUpdate(voiceNr, 1u);' \
	  build/break_rollclass_own/rc_funcs.c || \
	  { echo "seq_rollclass_break_own: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass_own $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_own -lm
	@if ./build/seq_rollclass_break_own >/dev/null 2>&1; then \
	  echo "seq_rollclass_break_own: FAILED (a replaced key hold still released)"; \
	  exit 1; else echo "seq_rollclass_break_own: caught (KH-4 fails as expected)"; fi
	# S106 P9: the stopped live arp drops the step's fraction at each note
	# (the carry replaced by a whole step); LA-2b must fail.
	mkdir -p build/break_rollclass_livearp
	# (S106 P9 Step Multiple: the carry is one repeat, seq_liveArpInterval();
	# the guard first checks the anchor exists, then that it is gone.)
	sed 's/seq_liveArpRem\[track\] + seq_liveArpInterval(track) - 256u;/seq_liveArpInterval(track);/' \
	  $(GEN)/rc_funcs.c > build/break_rollclass_livearp/rc_funcs.c
	@grep -q 'seq_liveArpRem\[track\] + seq_liveArpInterval(track) - 256u' $(GEN)/rc_funcs.c && \
	  ! grep -q 'seq_liveArpRem\[track\] + seq_liveArpInterval(track) - 256u' build/break_rollclass_livearp/rc_funcs.c || \
	  { echo "seq_rollclass_break_livearp: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass_livearp $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_livearp -lm
	@if ./build/seq_rollclass_break_livearp >/dev/null 2>&1; then \
	  echo "seq_rollclass_break_livearp: FAILED (a dropped step fraction was not caught)"; \
	  exit 1; else echo "seq_rollclass_break_livearp: caught (LA-2b fails as expected)"; fi
	# S106 P9 Step Multiple: a step without a repeat does not move the
	# phase on, so a multiple above 1 stalls; LA-8 must fail.
	mkdir -p build/break_rollclass_phase
	sed 's/ph = (uint8_t)(ph - 6u);/ph = (uint8_t)(ph);/' \
	  $(GEN)/rc_funcs.c > build/break_rollclass_phase/rc_funcs.c
	@grep -q 'ph = (uint8_t)(ph);' build/break_rollclass_phase/rc_funcs.c || \
	  { echo "seq_rollclass_break_phase: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_rollclass_phase $(HOSTFLAGS) modules/seq_rollclass.c \
	  $(ROOT)/Core/Sequencer/StepScale.c -o build/seq_rollclass_break_phase -lm
	@if ./build/seq_rollclass_break_phase >/dev/null 2>&1; then \
	  echo "seq_rollclass_break_phase: FAILED (a stalled phase was not caught)"; \
	  exit 1; else echo "seq_rollclass_break_phase: caught (LA-8 fails as expected)"; fi

# S098 P1: Scene switch identity (laws in modules/scene_identity.c). Break:
# comparing whole address entries (pool offsets included) must fail law 1.
scene_identity: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/Preset/presetManager.c \
	  --func preset_trackStepsMatch --func preset_instrumentImageMatches \
	  --out $(GEN)/preset_identity.c
	$(HOSTCC) $(HOSTFLAGS) modules/scene_identity.c -o build/scene_identity
	./build/scene_identity
	mkdir -p build/break_identity
	sed 's/if ((entry_a & PAT_ADDR_TRIGGER_BIT) != (entry_b & PAT_ADDR_TRIGGER_BIT))/if (entry_a != entry_b)/' \
	  $(GEN)/preset_identity.c > build/break_identity/preset_identity.c
	@grep -q 'if (entry_a != entry_b)' build/break_identity/preset_identity.c || \
	  { echo "scene_identity_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_identity $(HOSTFLAGS) modules/scene_identity.c \
	  -o build/scene_identity_break
	@if ./build/scene_identity_break >/dev/null 2>&1; then \
	  echo "scene_identity_break: FAILED (a pool-offset compare was not caught)"; \
	  exit 1; else echo "scene_identity_break: caught (law 1 fails as expected)"; fi

# S106 P4: the PAT4 track header, writer against the shared reader (laws PH-*
# in modules/pat4_trackhdr.c). Break: the reader takes byte 5 for byte 6
# (PH-1 must fail).
pat4_trackhdr: | $(GEN)
	$(EX) --src $(ROOT)/config.h --macro PAT_STACK_SIZE --out $(GEN)/ph_cfg.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Pattern/PatternData.h \
	  --macro NUM_TRACKS --macro NUM_STEPS --macro PATTERN_FILE_VERSION \
	  --macro PATTERN_FILE_FIXED_HEADER_BYTES --macro PATTERN_FILE_PARAMETER_BYTES \
	  --macro PATTERN_FILE_TRACK_HEADER_BYTES --macro PATTERN_FILE_HEADER_BYTES \
	  --typedef pat_scene_region_t --out $(GEN)/ph_pd.h
	$(EX) --src $(ROOT)/Core/Hardware/SD/filesystem.c \
	  --func filesystem_patternBuildHeader --func filesystem_patternApplyTrackHeader \
	  --out $(GEN)/ph_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/pat4_trackhdr.c -o build/pat4_trackhdr -lm
	./build/pat4_trackhdr
	mkdir -p build/break_ph
	sed 's/if (header\[base + 6u\] != 0u)/if (header[base + 5u] != 0u)/' \
	  $(GEN)/ph_funcs.c > build/break_ph/ph_funcs.c
	@! grep -q 'header\[base + 6u\] != 0u' build/break_ph/ph_funcs.c || \
	  { echo "pat4_trackhdr_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_ph $(HOSTFLAGS) modules/pat4_trackhdr.c \
	  -o build/pat4_trackhdr_break -lm
	@if ./build/pat4_trackhdr_break >/dev/null 2>&1; then \
	  echo "pat4_trackhdr_break: FAILED (byte 6 read from byte 5 not caught)"; exit 1; \
	else echo "pat4_trackhdr_break: caught (PH-1 fails as expected)"; fi

# S106 P4: the sustain-mode hold's release decision (laws LH-* in
# modules/liverec_hold.c). Break: R3b and R3c swapped (LH-9 must fail).
liverec_hold: | $(GEN)
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_ROLL_SUS --macro SEQ_ROLL_LEG --macro SEQ_ROLL_SL \
	  --macro SEQ_ROLL_REL --out $(GEN)/lh_roll.h
	$(EX) --src $(ROOT)/Core/Sequencer/LiveRecord.h \
	  --macro LIVEREC_KEY_SOUNDING --out $(GEN)/lh_key.h
	$(EX) --src $(ROOT)/Core/Sequencer/LiveRecord.c \
	  --macro LIVEREC_HOLD --macro LIVEREC_HOLD_OVERLAY --macro LIVEREC_HOLD_SUS \
	  --macro LIVEREC_HOLD_SL --macro LIVEREC_HOLD_MULTI --macro LIVEREC_HOLD_KEEP \
	  --typedef liveRec_holdIn_t --typedef liveRec_holdOut_t \
	  --func liveRec_holdRelPos --func liveRec_holdLen --func liveRec_holdDecide \
	  --func liveRec_holdValue \
	  --out $(GEN)/lh_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/liverec_hold.c -o build/liverec_hold -lm
	./build/liverec_hold
	mkdir -p build/break_lh
	sed 's/if (multi && in->relStep == in->latestStep) {/if (multi \&\& in->relStep != in->latestStep) {/' \
	  $(GEN)/lh_funcs.c > build/break_lh/lh_funcs.c
	@grep -q 'in->relStep != in->latestStep' build/break_lh/lh_funcs.c || \
	  { echo "liverec_hold_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_lh $(HOSTFLAGS) modules/liverec_hold.c -o build/liverec_hold_break -lm
	@if ./build/liverec_hold_break >/dev/null 2>&1; then \
	  echo "liverec_hold_break: FAILED (R3b/R3c swap not caught)"; exit 1; \
	else echo "liverec_hold_break: caught (LH-9 fails as expected)"; fi

# Breaks: the gate without its SELECTOR branch (law 3); the row as
# DTYPE_0B127 (law 4).
instrument_manager: | $(GEN)
	$(EX) --src $(ROOT)/Core/Menu/menu.h --enum Datatypes --out $(GEN)/im_dtypes.inc
	$(EX) --src $(ROOT)/Core/Menu/MenuText.h --macro MENU_OSC_TYPE --out $(GEN)/im_menuid.inc
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumParameters.c \
	  --macro ROW_SELECT_SPECIAL --out $(GEN)/im_rowmacro.inc
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumParameters.c \
	  --macro ROW_SELECT_ONOFF_SPECIAL --out $(GEN)/im_onoffmacro.inc
	$(EX) --src $(ROOT)/Core/Menu/MenuText.h \
	  --macro ONOFF_TAG_OSC_RUN --macro ONOFF_TAG_VOICE_CHAIN \
	  --out $(GEN)/im_onofftag.inc
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumParameters.c \
	  --typedef drum_param_index_t --out $(GEN)/im_index.inc
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.c \
	  --func instrumentManager_targetValid --out $(GEN)/im_gate.c
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.c --func seq_rampDtypeOk \
	  --out $(GEN)/im_ramp.c
	$(HOSTCC) $(HOSTFLAGS) modules/instrument_manager.c -o build/instrument_manager -lm
	./build/instrument_manager
	mkdir -p build/break_gate build/break_row
	sed 's/(descriptor->flags & INSTRUMENT_PARAM_FLAG_SELECTOR)/0/' \
	  $(GEN)/im_gate.c > build/break_gate/im_gate.c
	$(HOSTCC) -Ibuild/break_gate $(HOSTFLAGS) modules/instrument_manager.c \
	  -o build/instrument_manager_break_gate -lm
	@if ./build/instrument_manager_break_gate >/dev/null 2>&1; then \
	  echo "instrument_manager_break_gate: FAILED (selector branch break not caught)"; exit 1; \
	else echo "instrument_manager_break_gate: caught (law 3 fails as expected)"; fi
	sed 's/(uint8_t)(DTYPE_MENU | (menu_ << 4))/(uint8_t)DTYPE_0B127/' \
	  $(GEN)/im_rowmacro.inc > build/break_row/im_rowmacro.inc
	$(HOSTCC) -Ibuild/break_row $(HOSTFLAGS) modules/instrument_manager.c \
	  -o build/instrument_manager_break_row -lm
	@if ./build/instrument_manager_break_row >/dev/null 2>&1; then \
	  echo "instrument_manager_break_row: FAILED (dtype break not caught)"; exit 1; \
	else echo "instrument_manager_break_row: caught (law 4 fails as expected)"; fi
	mkdir -p build/break_onoff
	sed 's/DTYPE_ON_OFF | ((tag_) << 4)/DTYPE_ON_OFF/' \
	  $(GEN)/im_onoffmacro.inc > build/break_onoff/im_onoffmacro.inc
	$(HOSTCC) -Ibuild/break_onoff $(HOSTFLAGS) modules/instrument_manager.c \
	  -o build/instrument_manager_break_onoff -lm
	@if ./build/instrument_manager_break_onoff >/dev/null 2>&1; then \
	  echo "instrument_manager_break_onoff: FAILED (on/off tag break not caught)"; exit 1; \
	else echo "instrument_manager_break_onoff: caught (law 7 fails as expected)"; fi

# S106 P4: the trigger funnel's flags (laws IT-* in modules/im_trigger.c):
# the Colloid's open gate and legato bit, the Tetrakt's layer mask. Break:
# the Tetrakt gets layers unmasked (IT-2 must fail).
im_trigger: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.h \
	  --macro INSTRUMENT_SLOT_COUNT --typedef instrument_type_t --out $(GEN)/imt_types.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h \
	  --macro SCENE_TRACK7_DECAY_LAYERS --out $(GEN)/imt_scene.h
	$(EX) --src $(ROOT)/Core/Sequencer/sequencer.h \
	  --macro SEQ_TRIG_LAYER_MASK --macro SEQ_TRIG_HOLD --macro SEQ_TRIG_LEGATO \
	  --out $(GEN)/imt_flags.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Colloid/ColloidVoice.h \
	  --macro COL_TRIG_FIRST --macro COL_TRIG_LEGATO --out $(GEN)/imt_col.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/InstrumentManager.c \
	  --object instrument_engine_of --func instrumentManager_typeEngine \
	  --func instrumentManager_triggerTrack \
	  --func instrumentManager_colloidAmpSounding \
	  --func instrumentManager_applyPendingRelease --out $(GEN)/imt_funcs.c
	$(HOSTCC) $(HOSTFLAGS) modules/im_trigger.c -o build/im_trigger -lm
	./build/im_trigger
	mkdir -p build/break_imt
	sed 's/(uint8_t)(layers & SEQ_TRIG_LAYER_MASK),/layers,/' \
	  $(GEN)/imt_funcs.c > build/break_imt/imt_funcs.c
	@grep -q '^ *layers,$$' build/break_imt/imt_funcs.c || \
	  { echo "im_trigger_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_imt $(HOSTFLAGS) modules/im_trigger.c -o build/im_trigger_break -lm
	@if ./build/im_trigger_break >/dev/null 2>&1; then \
	  echo "im_trigger_break: FAILED (unmasked Tetrakt layers not caught)"; exit 1; \
	else echo "im_trigger_break: caught (IT-2 fails as expected)"; fi

# Break: the header is published in begin() (after the erase), so an
# uncommitted install no longer reads EMPTY (catalogue law 3 must fail).
samples: | $(GEN)
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.c \
	  --func storage_naturalLower --func storage_naturalCompare \
	  --func storage_displayNameFromLfn --out $(GEN)/samples_order.c
	$(HOSTCC) $(HOSTFLAGS) $(CAT_HOST_INC) modules/samples.c $(CAT_HOST_SRC) \
	  -o build/samples -lm
	./build/samples
	mkdir -p build/break_cat
	sed 's|install_fault = (uint8_t)(sampleFlash_eraseAllSamples() != 0);|install_fault = (uint8_t)(sampleFlash_eraseAllSamples() != 0); { sample_catalogue_header_t bh; uint32_t ba; memset(\&bh, 0, sizeof(bh)); bh.magic = SAMPLE_CATALOGUE_MAGIC; bh.version = SAMPLE_CATALOGUE_VERSION; bh.sample_entry_bytes = SAMPLE_ENTRY_BYTES; bh.wavetable_entry_bytes = WAVETABLE_ENTRY_BYTES; ba = SAMPLE_CATALOGUE_START_ADDRESS; (void)sampleFlash_writeBytes(\&ba, (const uint8_t *)\&bh, sizeof(bh)); }|' \
	  $(ROOT)/Core/SampleRom/SampleInstall.c > build/break_cat/SampleInstall.c
	$(HOSTCC) $(HOSTFLAGS) -I$(ROOT)/Core/SampleRom $(CAT_HOST_INC) \
	  modules/samples.c $(ROOT)/Core/SampleRom/SampleMemory.c \
	  build/break_cat/SampleInstall.c catalogue_host.c \
	  -o build/samples_break -lm
	@if ./build/samples_break >/dev/null 2>&1; then \
	  echo "samples_break: FAILED (early-header break not caught)"; exit 1; \
	else echo "samples_break: caught (catalogue law 3 fails as expected)"; fi
	mkdir -p build/break_rows
	sed 's|#define SAMPLE_INSTALL_ROW_HALF 32 |#define SAMPLE_INSTALL_ROW_HALF 16 |' \
	  $(ROOT)/Core/SampleRom/SampleInstall.c > build/break_rows/SampleInstall.c
	@grep -q 'SAMPLE_INSTALL_ROW_HALF 16 ' build/break_rows/SampleInstall.c || \
	  { echo "samples_break_rows: sed did not apply"; exit 1; }
	$(HOSTCC) $(HOSTFLAGS) -I$(ROOT)/Core/SampleRom $(CAT_HOST_INC) \
	  modules/samples.c $(ROOT)/Core/SampleRom/SampleMemory.c \
	  build/break_rows/SampleInstall.c catalogue_host.c \
	  -o build/samples_break_rows -lm
	@if ./build/samples_break_rows >/dev/null 2>&1; then \
	  echo "samples_break_rows: FAILED (H = 16 kernel not caught)"; exit 1; \
	else echo "samples_break_rows: caught (rows law 4 fails as expected)"; fi

# S107: the host-metadata name predicate (laws HM-* in modules/host_metadata.c),
# extracted from fat_standard.c. Break 1: every hidden verdict returns 0 (HM-1
# must fail). Break 2: exact names also match as prefixes (HM-3 must fail).
host_metadata: | $(GEN)
	$(EX) --src $(ROOT)/Core/Hardware/SD/asyncfatfs/fat_standard.c \
	  --func fat_isHostMetadataName --out $(GEN)/hm_func.c
	$(HOSTCC) $(HOSTFLAGS) modules/host_metadata.c -o build/host_metadata
	./build/host_metadata
	mkdir -p build/break_hm1 build/break_hm2
	sed 's/return 1u;/return 0u;/' $(GEN)/hm_func.c > build/break_hm1/hm_func.c
	@! grep -q 'return 1u;' build/break_hm1/hm_func.c || \
	  { echo "host_metadata_break1: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_hm1 $(HOSTFLAGS) modules/host_metadata.c \
	  -o build/host_metadata_break1
	@if ./build/host_metadata_break1 >/dev/null 2>&1; then \
	  echo "host_metadata_break1: FAILED (hidden names not caught)"; exit 1; \
	else echo "host_metadata_break1: caught (HM-1 fails as expected)"; fi
	sed 's/i < nprefix || \*p == [^)]*)/1)/' $(GEN)/hm_func.c \
	  > build/break_hm2/hm_func.c
	@! grep -q 'i < nprefix ||' build/break_hm2/hm_func.c || \
	  { echo "host_metadata_break2: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_hm2 $(HOSTFLAGS) modules/host_metadata.c \
	  -o build/host_metadata_break2
	@if ./build/host_metadata_break2 >/dev/null 2>&1; then \
	  echo "host_metadata_break2: FAILED (exact names matched as prefixes)"; exit 1; \
	else echo "host_metadata_break2: caught (HM-3 fails as expected)"; fi

# S107 P2: one file type for Basic and Advanced Colloid / Alkaline, laws
# SF-* in modules/storage_family.c. The firmware text under test is
# extracted whole: the registry object, the file family table and its
# accessors, the reset seed, the Instrument file parser and writer, the
# AutoSave stored-cell rule and record apply, and the per-folder name
# cache. Breaks: the parser back to the use-scope key lookup (SF-HOLD-LOAD
# must fail); the AutoSave rule back to descriptor_count (SF-HOLD-AS must
# fail); the filename builder back to the slot token (SF-NAME must fail).
SF_IM  := $(ROOT)/Core/DSP/Instruments/InstrumentManager
SF_COL := $(ROOT)/Core/DSP/Instruments/Colloid/ColloidParameters
SF_ALK := $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineParameters
storage_family: | $(GEN)
	$(EX) --src $(SF_IM).h \
	  --macro INSTRUMENT_PARAM_COUNT --macro INSTRUMENT_SLOT_COUNT \
	  --macro INSTRUMENT_TARGET_TOKEN_OFF --macro INSTRUMENT_TARGET_VOICE_FIRST \
	  --macro INSTRUMENT_TARGET_VOICE_EFFECT \
	  --macro INSTRUMENT_TARGET_VOICE_NAMESPACE_LAST \
	  --macro INSTRUMENT_PARAM_FLAG_MORPHABLE --macro ADV_FX_OFF \
	  --typedef instrument_type_t --typedef instrument_binding_kind_t \
	  --out $(GEN)/sf_imh.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h \
	  --typedef instrument_parameter_images_t --typedef kit_instrument_slot_t \
	  --out $(GEN)/sf_scene.h
	$(EX) --src $(SF_COL).h --macro COLLOID_PARAM_DESCRIPTOR_COUNT \
	  --macro COLLOID_ADV_PARAM_DESCRIPTOR_COUNT --macro COLLOID_FX_ROW_COUNT \
	  --out $(GEN)/sf_colh.h
	$(EX) --src $(SF_ALK).h --macro ALKALINE_PARAM_DESCRIPTOR_COUNT \
	  --macro ALKALINE_ADV_PARAM_DESCRIPTOR_COUNT --macro ALKALINE_FX_ROW_COUNT \
	  --out $(GEN)/sf_alkh.h
	$(EX) --src $(SF_COL).c --typedef colloid_param_index_t \
	  --object colloid_fx_seed --out $(GEN)/sf_colc.c
	$(EX) --src $(SF_ALK).c --typedef alkaline_param_index_t \
	  --object alkaline_fx_seed --out $(GEN)/sf_alkc.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.h \
	  --macro STORAGE_KIT_SLOT_COUNT --macro STORAGE_KIT_MEMBER_FILENAME_MAX \
	  --macro STORAGE_KIT_DISPLAY_NAME_LEN --macro STORAGE_INSTRUMENT_HAT \
	  --typedef storage_status_t --typedef storage_kitset_t \
	  --typedef storage_instrument_state_t \
	  --typedef storage_instrument_save_mode_t \
	  --typedef storage_instrument_write_view_t --out $(GEN)/sf_sth.h
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.h \
	  --macro AUTOSAVE_SCENE_COUNT --macro AUTOSAVE_INSTRUMENTS_PER_KIT \
	  --macro AUTOSAVE_INSTRUMENT_PARAMETER_BYTES \
	  --macro AUTOSAVE_INSTRUMENT_TYPE_OFFSET --macro AUTOSAVE_INSTRUMENT_TYPE_BYTES \
	  --macro AUTOSAVE_INSTRUMENT_NORMAL_OFFSET \
	  --macro AUTOSAVE_INSTRUMENT_MORPH_OFFSET --out $(GEN)/sf_ash.h
	$(EX) --src $(SF_IM).c \
	  --macro INSTRUMENT_REGISTRY_COUNT \
	  --object instrument_registry --object instrument_file_family_of \
	  --func instrumentManager_lower --func instrumentManager_registryEntry \
	  --func instrumentManager_registryCount --func instrumentManager_registryEntryAt \
	  --func instrumentManager_typeFromText --func instrumentManager_filenameMatchesType \
	  --func instrumentManager_storageDirectory --func instrumentManager_descriptor \
	  --func instrumentManager_descriptorIndexByKey \
	  --func instrumentManager_typeFileFamily --func instrumentManager_storageRowCount \
	  --func instrumentManager_storageDescriptorIndexByKey \
	  --func instrumentManager_seedFamilyRows \
	  --typedef instrument_row_seed_t --object instrumentManager_rowSeeds \
	  --func instrumentManager_seedRows --func instrumentManager_resetSlot \
	  --func instrumentManager_descriptorInEntry --out $(GEN)/sf_im.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/storageTypes.c \
	  --macro STORAGE_SECTION_TOP --macro STORAGE_SECTION_PARAMS \
	  --macro STORAGE_SECTION_MORPH --macro STORAGE_INSTRUMENT_KEY_MAX \
	  --func storage_formatLiteral --func storage_formatAssignmentText \
	  --func storage_formatAssignmentU16 --func storage_formatAssignmentU8 \
	  --func storage_streq --func storage_trimLeft --func storage_trimRight \
	  --func storage_splitKeyValue --func storage_parseU8 \
	  --func storage_canonicalInstrumentKey --func storage_instrumentTypeFromText \
	  --func storage_instrumentFilenameMatchesType --func storage_instrumentTypeToText \
	  --func storage_instrumentTypeExtension --func storage_filenameChar \
	  --func storage_displayFilenameChar \
	  --func storage_makeSavedInstrumentDisplayFilename \
	  --func storage_interpolateMorphEndpoint \
	  --func storage_descriptorWritableInSection \
	  --func storage_valueForInstrumentSaveSection \
	  --func storage_formatInstrumentLineView --func storage_kitsetFinalize \
	  --func storage_instrumentStateInit --func storage_instrumentParseLine \
	  --func storage_instrumentFinalize \
	  --func storage_instrumentCopyMainToMorphFallback --out $(GEN)/sf_st.c
	$(EX) --src $(ROOT)/Core/Bank/Scene/Autosave.c \
	  --func autosave_instrumentCellStored --func autosave_applyInstrumentPayload \
	  --out $(GEN)/sf_as.c
	$(EX) --src $(ROOT)/Core/Hardware/SD/filesystem.c \
	  --func filesystem_instrumentTypeFromFilename \
	  --func filesystem_cachedInstrumentCount \
	  --func filesystem_instrumentCacheStemMatches \
	  --func filesystem_instrumentNameCacheLoaded --out $(GEN)/sf_fs.c
	$(HOSTCC) $(HOSTFLAGS) -fshort-enums modules/storage_family.c \
	  -o build/storage_family
	./build/storage_family
	mkdir -p build/break_sf_hold build/break_sf_as build/break_sf_ext
	sed 's/instrumentManager_storageDescriptorIndexByKey(state->expected_type,/instrumentManager_descriptorIndexByKey(state->expected_type,/' \
	  $(GEN)/sf_st.c > build/break_sf_hold/sf_st.c
	@grep -q 'instrumentManager_descriptorIndexByKey(state->expected_type,' \
	  build/break_sf_hold/sf_st.c || \
	  { echo "storage_family_break_hold: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sf_hold $(HOSTFLAGS) -fshort-enums \
	  modules/storage_family.c -o build/storage_family_break_hold
	@if ./build/storage_family_break_hold >/dev/null 2>&1; then \
	  echo "storage_family_break_hold: FAILED (held rows dropped on load not caught)"; exit 1; \
	else echo "storage_family_break_hold: caught (SF-HOLD-LOAD fails as expected)"; fi
	sed 's/descriptor_index >= instrumentManager_storageRowCount(type))/descriptor_index >= entry->descriptor_count)/' \
	  $(GEN)/sf_as.c > build/break_sf_as/sf_as.c
	@grep -q 'descriptor_index >= entry->descriptor_count)' \
	  build/break_sf_as/sf_as.c || \
	  { echo "storage_family_break_as: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sf_as $(HOSTFLAGS) -fshort-enums \
	  modules/storage_family.c -o build/storage_family_break_as
	@if ./build/storage_family_break_as >/dev/null 2>&1; then \
	  echo "storage_family_break_as: FAILED (held rows dropped by AutoSave not caught)"; exit 1; \
	else echo "storage_family_break_as: caught (SF-HOLD-AS fails as expected)"; fi
	sed 's/storage_instrumentTypeToText(instrumentManager_typeFileFamily(type))/storage_instrumentTypeToText(type)/' \
	  $(GEN)/sf_st.c > build/break_sf_ext/sf_st.c
	@grep -q 'return storage_instrumentTypeToText(type);' \
	  build/break_sf_ext/sf_st.c || \
	  { echo "storage_family_break_ext: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sf_ext $(HOSTFLAGS) -fshort-enums \
	  modules/storage_family.c -o build/storage_family_break_ext
	@if ./build/storage_family_break_ext >/dev/null 2>&1; then \
	  echo "storage_family_break_ext: FAILED (token filenames not caught)"; exit 1; \
	else echo "storage_family_break_ext: caught (SF-NAME fails as expected)"; fi

sampleoptimize:
	python3 modules/sampleoptimize.py

# S088 P0: gain-matched retrigger (slopeEg2_retriggerFrom) and the ramped
# post-chains (voicePostChain.h). Break: `currentGain / denom` -> `currentGain`,
# which must make law A1 fail.
run_modes: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/SlopeEg2.h \
	  --typedef SlopeEg2 --out $(GEN)/rm_slope_type.c
	$(EX) --src $(ROOT)/Core/DSPAudio/SlopeEg2.h \
	  --macro EG_STOPPED --macro EG_A --macro EG_D --macro EG_REPEAT \
	  --out $(GEN)/rm_slope_consts.c
	$(EX) --src $(ROOT)/Core/DSPAudio/SlopeEg2.c \
	  --func slopeEg2_setSlope --func slopeEg2_init \
	  --func slopeEg2_trigger \
	  --func slopeEg2_retriggerFrom --func slopeEg2_calcSlopeValue \
	  --func slopeEg2_calc \
	  --out $(GEN)/rm_slope_eg.c
	$(EX) --src $(ROOT)/Core/DSPAudio/SlopeEg2.h \
	  --func slopeEg2_isAudibleGain --out $(GEN)/rm_audible.c
	$(EX) --src $(ROOT)/Core/DSPAudio/BufferTools.h \
	  --func bufferTool_floatToInt16Store --func bufferTool_satAdd16 \
	  --func bufferTool_interpolatedGain --out $(GEN)/rm_buffertools.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voicePostChain.h \
	  --func voicePost_drum --func voicePost_mixAddGainDist \
	  --func voicePost_addGainDist --out $(GEN)/rm_postchain.c
	$(HOSTCC) $(HOSTFLAGS) modules/run_modes.c -o build/run_modes -lm
	./build/run_modes
	mkdir -p build/break_rm
	sed 's|v = currentGain / denom;|v = currentGain;|' \
	  $(GEN)/rm_slope_eg.c > build/break_rm/rm_slope_eg.c
	$(HOSTCC) -Ibuild/break_rm $(HOSTFLAGS) modules/run_modes.c \
	  -o build/run_modes_break -lm
	@if ./build/run_modes_break >/dev/null 2>&1; then \
	  echo "run_modes_break: FAILED (gain-match break not caught)"; exit 1; \
	else echo "run_modes_break: caught (law A1 fails as expected)"; fi

special_tags:
	cd $(ROOT) && python3 tools/dsp_test/check_special_tags.py
	cd $(ROOT) && python3 tools/alkaline/make_init_alk.py --check
	cd $(ROOT) && python3 tools/colloid/make_init_col.py --check
	cd $(ROOT) && python3 tools/tetrakt/make_init_tkt.py --check
	cd $(ROOT) && python3 tools/katran/make_init_kat.py --check
	cd $(ROOT) && python3 tools/katran/gen_kat_tables.py --check

stock_tables: stock_rows
	cd $(ROOT) && python3 tools/plots/gen_stock_tables.py --check

# ---------------------------------------------------------------------------
# S101 (S101_P2_REDUCTIONS.md §B.3 F3): law STOCK-ROWS.
#
# What:       the firmware's stockTableRows[31][1024] (wavetable.c) must hold
#             triTable levels 0..10, recTable levels 1..10 and sawTable levels
#             1..10 of the archived pre-S101 tables
#             (tools/plots/archive/stock_tables_s100.c) byte for byte, in that
#             order. The benches extract whole [11][1024] tables from the
#             archive (STOCK_FULL); this law is what makes that the firmware's
#             data for every level a reader can reach (1..10).
# Break:      stock_rows_check.py --break swaps two rows and must fail.
# Accessors:  make -C tools/dsp_test stock_rows (also run by stock_tables).
STOCK_FULL := $(ROOT)/tools/plots/archive/stock_tables_s100.c
stock_rows:
	python3 stock_rows_check.py --fw $(ROOT)/Core/DSPAudio/wavetable.c --archive $(STOCK_FULL)
	@if python3 stock_rows_check.py --fw $(ROOT)/Core/DSPAudio/wavetable.c --archive $(STOCK_FULL) --break >/dev/null 2>&1; then \
	  echo "stock_rows_break: FAILED (a swapped row was not caught)"; exit 1; \
	else echo "stock_rows_break: caught (law STOCK-ROWS fails as expected)"; fi

# S089 P2: the real voiceFold.c (ITCM sections stripped) against reference
# models; break proof: dropping the bias DC term ("t * p - kC" in
# voiceFold_sinLoop(), S089 P2 F4) must fail law F3.
voicefold: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/transientGenerator.h \
	  --typedef TransientGenerator --out $(GEN)/vf_transient.c
	$(EX) --src $(ROOT)/Core/DSPAudio/snapEg.h --typedef SnapEg --out $(GEN)/vf_snap.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFold.h --body --out $(GEN)/voiceFold.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFold.c --body --out $(GEN)/voiceFold.host.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFoldTables.c --body \
	  --out $(GEN)/voiceFoldTables.host.c
	$(HOSTCC) $(HOSTFLAGS) -Wno-unknown-attributes modules/voicefold.c \
	  -o build/voicefold -lm
	./build/voicefold
	mkdir -p build/break_vf
	sed 's/(t \* p - kC)/(t * p)/' $(GEN)/voiceFold.host.c \
	  > build/break_vf/voiceFold.host.c
	$(HOSTCC) -Ibuild/break_vf $(HOSTFLAGS) -Wno-unknown-attributes \
	  modules/voicefold.c -o build/voicefold_break -lm
	@if ./build/voicefold_break >/dev/null 2>&1; then \
	  echo "voicefold_break: FAILED (DC-term break not caught)"; exit 1; \
	else echo "voicefold_break: caught (law F3 fails as expected)"; fi

# S093 P0: the Alkaline engine (DiodeLadder.c, AlkalineControl.c,
# AlkalineVoice.c, the generated tables) over the whole real Oscillator.c and
# the real sawTable. Laws AL-B, AL-R, AL-S, AL-N, AL-AB (modules/alkaline.c).
# Break: the legato rule ignored (every note retriggers) must fail AL-S.
ALK := $(ROOT)/Core/DSP/Instruments/Alkaline
ALK_GEN := $(GEN)/DiodeLadder.host.h $(GEN)/DiodeLadder.host.c \
           $(GEN)/AlkalineControl.host.h $(GEN)/AlkalineControl.host.c \
           $(GEN)/AlkalineTables.host.h $(GEN)/AlkalineTables.host.c \
           $(GEN)/AlkalineSquareTable.host.c \
	           $(GEN)/AlkalineVoice.host.h $(GEN)/AlkalineVoice.host.c \
	           $(GEN)/AlkalineChop.host.c \
	           $(GEN)/alk_sawTable.c $(GEN)/alk_triTable.c $(GEN)/oscPwmTables.host.h \
	           $(GEN)/oscPwmTables.host.c $(GEN)/oscPwmWarp.host.h \
	           $(GEN)/oscChopTables.host.h $(GEN)/oscChopTables.host.c
# S099 P1: the chop render's own object (Alkaline_renderChop()).
$(GEN)/AlkalineChop.host.c: $(ALK)/AlkalineChop.c | $(GEN)
	$(EX) --src $< --body --out $@
alkaline: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c \
	$(GEN)/oscPwmTables.host.h $(GEN)/oscPwmTables.host.c \
	$(GEN)/oscPwmWarp.host.h $(GEN)/oscChopTables.host.h \
	$(GEN)/oscChopTables.host.c $(GEN)/AlkalineChop.host.c | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/DiodeLadder.h --body --out $(GEN)/DiodeLadder.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/DiodeLadder.c --body --out $(GEN)/DiodeLadder.host.c
	$(EX) --src $(ALK)/AlkalineControl.h --body --out $(GEN)/AlkalineControl.host.h
	$(EX) --src $(ALK)/AlkalineControl.c --body --out $(GEN)/AlkalineControl.host.c
	$(EX) --src $(ALK)/AlkalineTables.h --body --out $(GEN)/AlkalineTables.host.h
	$(EX) --src $(ALK)/AlkalineTables.c --body --out $(GEN)/AlkalineTables.host.c
	$(EX) --src $(ALK)/AlkalinePostTables.h --body --out $(GEN)/AlkalinePostTables.host.h
	$(EX) --src $(ALK)/AlkalinePostTables.c --body --out $(GEN)/AlkalinePostTables.host.c
	$(EX) --src $(ALK)/AlkalineSquareTable.c --body --out $(GEN)/AlkalineSquareTable.host.c
	$(EX) --src $(ALK)/AlkalineVoice.h --body --out $(GEN)/AlkalineVoice.host.h
	$(EX) --src $(ALK)/AlkalineVoice.c --body --out $(GEN)/AlkalineVoice.host.c
	$(EX) --src $(ALK)/AlkalineChop.c --body --out $(GEN)/AlkalineChop.host.c
	$(EX) --src $(STOCK_FULL) --object sawTable --out $(GEN)/alk_sawTable.raw.c
	sed 's/const int16_t sawTable/int16_t sawTable/' $(GEN)/alk_sawTable.raw.c > $(GEN)/alk_sawTable.c
# S094 P4: the real triangle for the Tri laws (AL-XT, AL-PWW).
	$(EX) --src $(STOCK_FULL) --object triTable --out $(GEN)/alk_triTable.raw.c
	sed 's/const int16_t triTable/int16_t triTable/' $(GEN)/alk_triTable.raw.c > $(GEN)/alk_triTable.c
# S094 P1 S5: the pwm read-form reference (ALK_PWM_READ_FORM 0, both reads
# interpolated) renders build/alk_pwm_ref.bin for law AL-PW (P-D6 evidence).
	$(HOSTCC) $(HOSTFLAGS) -DALK_PWM_READ_FORM=0 $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_pwm_ref -lm
	./build/alkaline_pwm_ref --pwm-render build/alk_pwm_ref.bin
# S099 P1: the chop read-form reference (ALK_CHOP_READ_FORM 0, every point
# interpolated) renders build/alk_chop_ref.bin for law AL-CH.
	$(HOSTCC) $(HOSTFLAGS) -DALK_CHOP_READ_FORM=0 $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_chop_ref -lm
	./build/alkaline_chop_ref --chop-render build/alk_chop_ref.bin
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c $(CAT_HOST_SRC) \
	  -o build/alkaline -lm
	./build/alkaline
	mkdir -p build/break_alk
	sed 's/const uint8_t legato = (uint8_t)(voice->slideLatch \&\& voice->gateLeft > 0);/const uint8_t legato = 0u;/' \
	  $(GEN)/AlkalineVoice.host.c > build/break_alk/AlkalineVoice.host.c
	@grep -q 'legato = 0u;' build/break_alk/AlkalineVoice.host.c || \
	  { echo "alkaline_break: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break -lm
	@if ./build/alkaline_break >/dev/null 2>&1; then \
	  echo "alkaline_break: FAILED (legato break not caught)"; exit 1; \
	else echo "alkaline_break: caught (law AL-S fails as expected)"; fi
# S093 P8 revision 3: two break proofs for the wavetable glide and blend.
# (1) the blend's mix held at its start value (no per-sample ramp): law
#     AL-W "slot" must fail (the reference ramps from start to end).
	mkdir -p build/break_alk_wtb
	sed 's/const float ffStep = (end - start) \* (1.0f \/ (float)OUTPUT_DMA_SIZE);/const float ffStep = 0.0f;/' \
	  $(GEN)/AlkalineVoice.host.c > build/break_alk_wtb/AlkalineVoice.host.c
	@grep -q 'const float ffStep = 0.0f;' build/break_alk_wtb/AlkalineVoice.host.c || \
	  { echo "alkaline_break_wtb: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_wtb $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_wtb -lm
	@if ./build/alkaline_break_wtb >/dev/null 2>&1; then \
	  echo "alkaline_break_wtb: FAILED (a blend without its ramp not caught)"; exit 1; \
	else echo "alkaline_break_wtb: caught (law AL-W fails as expected)"; fi
# (2) the glide may cross a frame boundary inside a block (the boundary
#     one frame further on): the position law of AL-W must fail.
	mkdir -p build/break_alk_glide
	sed 's/const float k = floorf(start) + 1.0f;/const float k = floorf(start) + 2.0f;/' \
	  $(GEN)/AlkalineVoice.host.c > build/break_alk_glide/AlkalineVoice.host.c
	@grep -q 'floorf(start) + 2.0f;' build/break_alk_glide/AlkalineVoice.host.c || \
	  { echo "alkaline_break_glide: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_glide $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_glide -lm
	@if ./build/alkaline_break_glide >/dev/null 2>&1; then \
	  echo "alkaline_break_glide: FAILED (a glide across a frame boundary not caught)"; exit 1; \
	else echo "alkaline_break_glide: caught (law AL-W fails as expected)"; fi
# S094 P1 S4 breaks for P9-D7 (AL-OD0 must fail): (1) the tone not open at
# 127 (c + 0.001); (2) the overdrive gain not exactly 1 at 0 (x 1.0001).
	mkdir -p build/break_alk_tone build/break_alk_ovd
	sed 's/alkToneC\[ti\])/alkToneC[ti] + 0.001f)/' \
	  $(GEN)/AlkalineVoice.host.c > build/break_alk_tone/AlkalineVoice.host.c
	@grep -q 'alkToneC\[ti\] + 0.001f' build/break_alk_tone/AlkalineVoice.host.c || \
	  { echo "alkaline_break_tone: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_tone $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_tone -lm
	@if ./build/alkaline_break_tone >/dev/null 2>&1; then \
	  echo "alkaline_break_tone: FAILED (a closed tone at 127 not caught)"; exit 1; \
	else echo "alkaline_break_tone: caught (law AL-OD0 fails as expected)"; fi
	sed 's/alkOvdGain\[oi\],/alkOvdGain[oi] * 1.0001f,/' \
	  $(GEN)/AlkalineVoice.host.c > build/break_alk_ovd/AlkalineVoice.host.c
	@grep -q 'alkOvdGain\[oi\] \* 1.0001f' build/break_alk_ovd/AlkalineVoice.host.c || \
	  { echo "alkaline_break_ovd: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_ovd $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_ovd -lm
	@if ./build/alkaline_break_ovd >/dev/null 2>&1; then \
	  echo "alkaline_break_ovd: FAILED (an overdrive gain off 1 at 0 not caught)"; exit 1; \
	else echo "alkaline_break_ovd: caught (law AL-OD0 fails as expected)"; fi
# S094 P4 breaks: a swapped warp (ra / rb) must fail AL-PWW; the Tri wav
# read on the Saw row must fail AL-XT.
	mkdir -p build/break_alk_pwmw
	sed 's/osc_pwmWarp(ph, wPh, wRa, wRb)/osc_pwmWarp(ph, wPh, wRb, wRa)/' \
	  $(GEN)/DiodeLadder.host.c > build/break_alk_pwmw/DiodeLadder.host.c
	@grep -q 'osc_pwmWarp(ph, wPh, wRb, wRa)' build/break_alk_pwmw/DiodeLadder.host.c || \
	  { echo "alkaline_break_pwmw: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_pwmw $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_pwmw -lm
	@if ./build/alkaline_break_pwmw >/dev/null 2>&1; then \
	  echo "alkaline_break_pwmw: FAILED (a swapped warp not caught)"; exit 1; \
	else echo "alkaline_break_pwmw: caught (law AL-PWW fails as expected)"; fi
	mkdir -p build/break_alk_tri
	sed 's/\[1024\])triTable/[1024])sawTable/' \
	  $(GEN)/AlkalineVoice.host.c > build/break_alk_tri/AlkalineVoice.host.c
	@grep -qF 'ALK_WAVE_TRI) ? (const int16_t (*)[1024])sawTable' \
	  build/break_alk_tri/AlkalineVoice.host.c || \
	  { echo "alkaline_break_tri: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_tri $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_tri -lm
	@if ./build/alkaline_break_tri >/dev/null 2>&1; then \
	  echo "alkaline_break_tri: FAILED (a Tri read on the Saw row not caught)"; exit 1; \
	else echo "alkaline_break_tri: caught (law AL-XT fails as expected)"; fi
# S099 P1 breaks (law AL-CH must fail each): (1) the ramp wrapped at the
# cycle end (no 2^29 offset); (2) the gate's floor offset missing (chC 0);
# (3) the gate a sum (sign +1).
	mkdir -p build/break_alk_chwrap build/break_alk_chc build/break_alk_chsign
	sed 's/const uint32_t iv = (ph + 0x20000000u) >> 22;/const uint32_t iv = ph >> 22;/' \
	  $(GEN)/DiodeLadder.host.c > build/break_alk_chwrap/DiodeLadder.host.c
	@grep -q 'const uint32_t iv = ph >> 22;' build/break_alk_chwrap/DiodeLadder.host.c || \
	  { echo "alkaline_break_chwrap: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_chwrap $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_chwrap -lm
	@if ./build/alkaline_break_chwrap >/dev/null 2>&1; then \
	  echo "alkaline_break_chwrap: FAILED (a wrap at the cycle end not caught)"; exit 1; \
	else echo "alkaline_break_chwrap: caught (law AL-CH fails as expected)"; fi
	sed 's/const float g = (float)(row\[itg\] - row\[ib\]) + chC;/const float g = (float)(row[itg] - row[ib]);/' \
	  $(GEN)/DiodeLadder.host.c > build/break_alk_chc/DiodeLadder.host.c
	@grep -q 'const float g = (float)(row\[itg\] - row\[ib\]);' build/break_alk_chc/DiodeLadder.host.c || \
	  { echo "alkaline_break_chc: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_chc $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_chc -lm
	@if ./build/alkaline_break_chc >/dev/null 2>&1; then \
	  echo "alkaline_break_chc: FAILED (a gate without its floor offset not caught)"; exit 1; \
	else echo "alkaline_break_chc: caught (law AL-CH fails as expected)"; fi
	sed 's/const float g = (float)(row\[itg\] - row\[ib\]) + chC;/const float g = (float)(row[itg] + row[ib]) + chC;/' \
	  $(GEN)/DiodeLadder.host.c > build/break_alk_chsign/DiodeLadder.host.c
	@grep -q 'row\[itg\] + row\[ib\]' build/break_alk_chsign/DiodeLadder.host.c || \
	  { echo "alkaline_break_chsign: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_alk_chsign $(HOSTFLAGS) $(OSC_HOST_INC) modules/alkaline.c \
	  $(CAT_HOST_SRC) -o build/alkaline_break_chsign -lm
	@if ./build/alkaline_break_chsign >/dev/null 2>&1; then \
	  echo "alkaline_break_chsign: FAILED (a summed gate not caught)"; exit 1; \
	else echo "alkaline_break_chsign: caught (law AL-CH fails as expected)"; fi

alkaline_tables:
	cd $(ROOT) && python3 tools/alkaline/gen_alk_tables.py --check

# ---------------------------------------------------------------------------
# S095 P2: the Colloid.
#
# What:       colloid builds modules/colloid.c on the real ColloidTables.c,
#             ColloidOsc.c and ColloidVoice.c (extracted, the ITCM section
#             removed), the real stock tables and PWM width table and the
#             real catalogue code, and runs laws CO-OSC .. CO-WTB; then eight
#             break builds, each of which must fail its law:
#               side   the second oscillator's position from the low half
#                      (SMLAWB for SMLAWT)                       -> CO-OSC
#               frac   a 16-bit fraction (>> 6, >> 16)           -> CO-OSC
#               sus    the sustain stage ignores the switch      -> CO-EG
#               snap   the ramp does not start on the target     -> CO-SVF
#               wlaw   w(f) held at 1                            -> CO-W
#               slew   the pwm width jumps                       -> CO-PWM
#               latch  wtb frames follow pos mid-note            -> CO-WTB
#               mx     the right side panned by panL (step 2)   -> MX-ST
#               rng    a hardware read per oscillator draw      -> CO-RND
#             S095 P3 (legato removed with the tie row):
#               slew0  slw 0 slews instead of landing            -> CO-SLEW
#               group  every oscillator on the root's group      -> CO-INT
#               fold   the pwm width fold without the modulo     -> CO-PWM
#               rte    the right filter ignores fro              -> CO-RTE
#               tone   a k-form tone, not exact when open        -> CO-POST
#               sign   Saw played as Rec                         -> CO-PWM
#             S095 P5 (user 2026-11-14):
#               join   rejoining oscillators glide, not land      -> CO-JOIN
#             S106 P4:
#               leg    a legato note that re-draws                -> CO-LEG
#             colloid_tables checks ColloidTables.c against its generator;
#             colloid_cpu_check prints the linked counts (colloid_cpu.py),
#             against COL_BASE when given.
# Accessors:  make -C tools/dsp_test colloid | colloid_tables |
#             colloid_cpu_check [COL_COUNT=10] [COL_BASE=baselines/s095p2/colloid_cpu.txt].
COL := $(ROOT)/Core/DSP/Instruments/Colloid
COL_GEN := $(GEN)/ColloidTables.host.h $(GEN)/ColloidTables.host.c \
           $(GEN)/ColloidOsc.host.h $(GEN)/ColloidOsc.host.c \
           $(GEN)/ColloidVoice.host.h $(GEN)/ColloidVoice.host.c
COL_COUNT ?= 10   # S096 P3: COL_OSC_COUNT 10 (was 12)
colloid: $(GEN)/Oscillator.host.h $(GEN)/oscPwmTables.host.h $(GEN)/oscPwmTables.host.c \
	$(GEN)/oscPwmWarp.host.h $(GEN)/oscChopTables.host.h \
	$(GEN)/oscChopTables.host.c | $(GEN)
	$(EX) --src $(ALK)/AlkalineControl.h --body --out $(GEN)/AlkalineControl.host.h
	$(EX) --src $(ALK)/AlkalinePostTables.h --body --out $(GEN)/AlkalinePostTables.host.h
	$(EX) --src $(ALK)/AlkalinePostTables.c --body --out $(GEN)/AlkalinePostTables.host.c
	for f in ColloidTables.h ColloidTables.c ColloidOsc.h ColloidOsc.c ColloidVoice.h ColloidVoice.c; do \
	  $(EX) --src $(COL)/$$f --body --out $(GEN)/$${f%.*}.host.$${f##*.} || exit 1; \
	done
	for t in sine_table sawTable triTable recTable; do \
	  src=$(STOCK_FULL); [ $$t = sine_table ] && src=$(ROOT)/Core/DSPAudio/wavetable.c; \
	  $(EX) --src $$src --object $$t --out $(GEN)/col_$$t.raw.c && \
	  sed "s/const int16_t $$t/int16_t $$t/" $(GEN)/col_$$t.raw.c > $(GEN)/col_$$t.c || exit 1; \
	done
	$(EX) --src $(ROOT)/Core/DSPAudio/mixer.c --func mixer_addVoiceInt16ToOutput \
	  --func mixer_addVoiceInt16ToOutputAndFx --func mixer_addVoiceStereoToOutput \
	  --func mixer_addVoiceStereoToOutputAndFx --func mixer_floatToMxScaled \
	  --func mixer_addFxReturnToOutput --out $(GEN)/col_mixer_funcs.c
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c $(CAT_HOST_SRC) -o build/colloid -lm
	./build/colloid
	mkdir -p build/break_col_side
	sed 's/busS\[n\] = col_smlawt(s1, posPair, col_smulwb(s0, posPair));/busS[n] = col_smlawb(s1, posPair, col_smulwb(s0, posPair));/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_side/ColloidOsc.host.c
	@grep -q 'col_smlawb(s1, posPair, col_smulwb' build/break_col_side/ColloidOsc.host.c || \
	  { echo "colloid_break_side: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_side $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_side -lm
	@if ./build/colloid_break_side >/dev/null 2>&1; then \
	  echo "colloid_break_side: FAILED (the second position from the low half not caught)"; exit 1; \
	else echo "colloid_break_side: caught (law CO-OSC fails as expected)"; fi
	mkdir -p build/break_col_frac
	sed 's/return a + (((row\[na\] - a) \* (int32_t)((ph >> 7) \& 0x7FFFu)) >> 15);/return a + (((row[na] - a) * (int32_t)((ph >> 6) \& 0xFFFFu)) >> 16);/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_frac/ColloidOsc.host.c
	@grep -q '(ph >> 6) \& 0xFFFFu)) >> 16' build/break_col_frac/ColloidOsc.host.c || \
	  { echo "colloid_break_frac: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_frac $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_frac -lm
	@if ./build/colloid_break_frac >/dev/null 2>&1; then \
	  echo "colloid_break_frac: FAILED (a 16-bit fraction not caught)"; exit 1; \
	else echo "colloid_break_frac: caught (law CO-OSC fails as expected)"; fi
	mkdir -p build/break_col_sus
	sed 's/if (!held \&\& e->stage != COL_EG_IDLE)/if (0 \&\& e->stage != COL_EG_IDLE)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_sus/ColloidVoice.host.c
	@grep -q 'if (0 && e->stage != COL_EG_IDLE)' build/break_col_sus/ColloidVoice.host.c || \
	  { echo "colloid_break_sus: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_sus $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_sus -lm
	@if ./build/colloid_break_sus >/dev/null 2>&1; then \
	  echo "colloid_break_sus: FAILED (a sustain that ignores the switch not caught)"; exit 1; \
	else echo "colloid_break_sus: caught (law CO-EG fails as expected)"; fi
	mkdir -p build/break_col_snap
	sed 's/	f->a1 = f->t1;/	(void)0;/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_snap/ColloidVoice.host.c
	@grep -q '(void)0;' build/break_col_snap/ColloidVoice.host.c || \
	  { echo "colloid_break_snap: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_snap $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_snap -lm
	@if ./build/colloid_break_snap >/dev/null 2>&1; then \
	  echo "colloid_break_snap: FAILED (a ramp that does not start on its target not caught)"; exit 1; \
	else echo "colloid_break_snap: caught (law CO-SVF fails as expected)"; fi
	mkdir -p build/break_col_wlaw
	sed 's/\* (1.0f \/ COL_W_OCTAVES));/* (1.0f \/ COL_W_OCTAVES)) * 0.0f + 1.0f;/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_wlaw/ColloidVoice.host.c
	@grep -q '0.0f + 1.0f' build/break_col_wlaw/ColloidVoice.host.c || \
	  { echo "colloid_break_wlaw: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_wlaw $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_wlaw -lm
	@if ./build/colloid_break_wlaw >/dev/null 2>&1; then \
	  echo "colloid_break_wlaw: FAILED (w(f) held at 1 not caught)"; exit 1; \
	else echo "colloid_break_wlaw: caught (law CO-W fails as expected)"; fi
	mkdir -p build/break_col_slew
	sed 's/if (dw > OSC_PWM_SLEW_STEPS)/if (0)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_slew/ColloidVoice.host.c
	@grep -q 'if (0)' build/break_col_slew/ColloidVoice.host.c || \
	  { echo "colloid_break_slew: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_slew $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_slew -lm
	@if ./build/colloid_break_slew >/dev/null 2>&1; then \
	  echo "colloid_break_slew: FAILED (a pwm width that jumps not caught)"; exit 1; \
	else echo "colloid_break_slew: caught (law CO-PWM fails as expected)"; fi
	mkdir -p build/break_col_leg
	sed 's/if (legato)$$/if (0)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_leg/ColloidVoice.host.c
	@grep -q 'if (0)$$' build/break_col_leg/ColloidVoice.host.c || \
	  { echo "colloid_break_leg: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_leg $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_leg -lm
	@if ./build/colloid_break_leg >/dev/null 2>&1; then \
	  echo "colloid_break_leg: FAILED (a legato note that re-draws not caught)"; exit 1; \
	else echo "colloid_break_leg: caught (law CO-LEG fails as expected)"; fi
	mkdir -p build/break_col_latch
	sed 's/const uint32_t fr = (voice->frame\[i\] < frames) ? voice->frame\[i\] : (frames - 1u);/const uint32_t fr = (osc->position * (frames - 1u)) \/ 127u;/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_latch/ColloidVoice.host.c
	@grep -q 'osc->position \* (frames' build/break_col_latch/ColloidVoice.host.c || \
	  { echo "colloid_break_latch: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_latch $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_latch -lm
	@if ./build/colloid_break_latch >/dev/null 2>&1; then \
	  echo "colloid_break_latch: FAILED (frames that follow pos mid-note not caught)"; exit 1; \
	else echo "colloid_break_latch: caught (law CO-WTB fails as expected)"; fi
	mkdir -p build/break_col_mx
	sed 's/(sample_mx_t)((float)smR \* panR)/(sample_mx_t)((float)smR * panL)/' \
	  $(GEN)/col_mixer_funcs.c > build/break_col_mx/col_mixer_funcs.c
	@grep -q 'smR \* panL' build/break_col_mx/col_mixer_funcs.c || \
	  { echo "colloid_break_mx: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_mx $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_mx -lm
	@if ./build/colloid_break_mx >/dev/null 2>&1; then \
	  echo "colloid_break_mx: FAILED (a right side panned by panL not caught)"; exit 1; \
	else echo "colloid_break_mx: caught (law MX-ST fails as expected)"; fi
	# S101 P2: a return ramp scale of 2^23 must fail MX-E1.
	mkdir -p build/break_col_e1
	sed 's/const float lastKL = mixer_fx_return_last_gain\[0\] \* 8388352.0f;/const float lastKL = mixer_fx_return_last_gain[0] * 8388608.0f;/' $(GEN)/col_mixer_funcs.c > build/break_col_e1/col_mixer_funcs.c
	@grep -q '8388608.0f' build/break_col_e1/col_mixer_funcs.c || \
	  { echo "colloid_break_e1: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_e1 $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_e1 -lm
	@if ./build/colloid_break_e1 2>&1 | grep -Eq 'MX-E1 +failures: [1-9]'; then \
	  echo "colloid_break_e1: caught (law MX-E1 fails as expected)"; \
	else echo "colloid_break_e1: FAILED (a return ramp scale of 2^23 not caught)"; exit 1; fi
	mkdir -p build/break_col_rng
	sed 's/voice->rnd\[i\] = (int16_t)(col_rngNext(\&rng) >> 16);/voice->rnd[i] = GetRngValue();/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_rng/ColloidVoice.host.c
	@grep -q 'voice->rnd\[i\] = GetRngValue();' build/break_col_rng/ColloidVoice.host.c || \
	  { echo "colloid_break_rng: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_rng $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_rng -lm
	@if ./build/colloid_break_rng >/dev/null 2>&1; then \
	  echo "colloid_break_rng: FAILED (per-oscillator RNG reads not caught)"; exit 1; \
	else echo "colloid_break_rng: caught (law CO-RND fails as expected)"; fi

	mkdir -p build/break_col_slew0
	sed 's/step = (voice->slew == 0u) ? 1.0e9f/step = (voice->slew == 0u) ? 1.0e-3f/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_slew0/ColloidVoice.host.c
	@grep -q '1.0e-3f' build/break_col_slew0/ColloidVoice.host.c || \
	  { echo "colloid_break_slew0: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_slew0 $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_slew0 -lm
	@if ./build/colloid_break_slew0 >/dev/null 2>&1; then \
	  echo "colloid_break_slew0: FAILED (a slw 0 that slews not caught)"; exit 1; \
	else echo "colloid_break_slew0: caught (law CO-SLEW fails as expected)"; fi
	# S095 P5 (user, 2026-11-14): rejoining oscillators glide instead of
	# landing (the oscLive test removed from the pitch slew) -> CO-JOIN.
	mkdir -p build/break_col_join
	sed 's/if (jump || i >= live || fabsf(d) <= step)/if (jump || fabsf(d) <= step)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_join/ColloidVoice.host.c
	@grep -q 'if (jump || fabsf(d) <= step)' build/break_col_join/ColloidVoice.host.c || \
	  { echo "colloid_break_join: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_join $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_join -lm
	@if ./build/colloid_break_join >/dev/null 2>&1; then \
	  echo "colloid_break_join: FAILED (rejoining oscillators that glide not caught)"; exit 1; \
	else echo "colloid_break_join: caught (law CO-JOIN fails as expected)"; fi
	mkdir -p build/break_col_group
	sed 's/iv\[COL_GROUP(i)\]/iv[0]/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_group/ColloidVoice.host.c
	@grep -q 'base + iv\[0\]' build/break_col_group/ColloidVoice.host.c || \
	  { echo "colloid_break_group: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_group $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_group -lm
	@if ./build/colloid_break_group >/dev/null 2>&1; then \
	  echo "colloid_break_group: FAILED (every oscillator on the root not caught)"; exit 1; \
	else echo "colloid_break_group: caught (law CO-INT fails as expected)"; fi
	mkdir -p build/break_col_fold
	sed 's/int32_t v = (pos + (int32_t)((float)rnd \* scale)) % 254;/int32_t v = pos + (int32_t)((float)rnd * scale);/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_fold/ColloidVoice.host.c
	@grep -q 'int32_t v = pos + (int32_t)((float)rnd \* scale);' build/break_col_fold/ColloidVoice.host.c || \
	  { echo "colloid_break_fold: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_fold $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_fold -lm
	@if ./build/colloid_break_fold >/dev/null 2>&1; then \
	  echo "colloid_break_fold: FAILED (a width fold without the modulo not caught)"; exit 1; \
	else echo "colloid_break_fold: caught (law CO-PWM fails as expected)"; fi
	mkdir -p build/break_col_rte
	sed 's/cutR = col_clamp01(voice->cut + (voice->cutOfs - 63.0f \/ 127.0f));/cutR = col_clamp01(voice->cut);/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_rte/ColloidVoice.host.c
	@grep -q 'cutR = col_clamp01(voice->cut);' build/break_col_rte/ColloidVoice.host.c || \
	  { echo "colloid_break_rte: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_rte $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_rte -lm
	@if ./build/colloid_break_rte >/dev/null 2>&1; then \
	  echo "colloid_break_rte: FAILED (a right filter that ignores fro not caught)"; exit 1; \
	else echo "colloid_break_rte: caught (law CO-RTE fails as expected)"; fi
	@# S096 P2 F5: the pulse's second read without its glide, and the warp
	@# without its W glide, must fail CO-PWG.
	mkdir -p build/break_col_pwg build/break_col_wpg
	sed 's/const uint32_t j0 = i0 - (uint32_t)(((int32_t)width\[0\] - (int32_t)width0\[0\]) \* 131072);/const uint32_t j0 = i0;/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_pwg/ColloidOsc.host.c
	@grep -q 'const uint32_t j0 = i0;' build/break_col_pwg/ColloidOsc.host.c || \
	  { echo "colloid_break_pwg: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_pwg $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_pwg -lm
	@if ./build/colloid_break_pwg >/dev/null 2>&1; then \
	  echo "colloid_break_pwg: FAILED (a pulse width that steps not caught)"; exit 1; \
	else echo "colloid_break_pwg: caught (law CO-PWG fails as expected)"; fi
	sed 's/w += (uint32_t)dW;    \/\* S096 P2 F5: the glide \*\//(void)dW;/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_wpg/ColloidOsc.host.c
	@grep -q '(void)dW;' build/break_col_wpg/ColloidOsc.host.c || \
	  { echo "colloid_break_wpg: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_wpg $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_wpg -lm
	@if ./build/colloid_break_wpg >/dev/null 2>&1; then \
	  echo "colloid_break_wpg: FAILED (a warp boundary that jumps not caught)"; exit 1; \
	else echo "colloid_break_wpg: caught (law CO-PWG fails as expected)"; fi
	mkdir -p build/break_col_tone
	sed 's/tzL = ol + tc \* (tzL - ol);/tzL = tzL + (1.0f - tc) * (ol - tzL);/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_tone/ColloidVoice.host.c
	@grep -q 'tzL = tzL + (1.0f - tc)' build/break_col_tone/ColloidVoice.host.c || \
	  { echo "colloid_break_tone: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_tone $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_tone -lm
	@if ./build/colloid_break_tone >/dev/null 2>&1; then \
	  echo "colloid_break_tone: FAILED (a k-form tone not caught)"; exit 1; \
	else echo "colloid_break_tone: caught (law CO-POST fails as expected)"; fi
	mkdir -p build/break_col_sign
	sed 's/const int32_t sign = (form == COL_PWM_SAW) ? 1 : -1;/const int32_t sign = -1;/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_sign/ColloidVoice.host.c
	@grep -q 'const int32_t sign = -1;' build/break_col_sign/ColloidVoice.host.c || \
	  { echo "colloid_break_sign: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_sign $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_sign -lm
	@if ./build/colloid_break_sign >/dev/null 2>&1; then \
	  echo "colloid_break_sign: FAILED (Saw played as Rec not caught)"; exit 1; \
	else echo "colloid_break_sign: caught (law CO-PWM fails as expected)"; fi
	@# S099 P1 §15: an attack that outlives the gate (the removed S096 P3
	@# amp-attack minimum) must fail CO-GATE;
	@# a roll retrigger resetting the gate must fail CO-ROLLGATE.
	mkdir -p build/break_col_atk build/break_col_roll
	sed 's/if (!held \&\& e->stage != COL_EG_IDLE)/if (!held \&\& e->stage != COL_EG_IDLE \&\& e->stage != COL_EG_ATTACK)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_atk/ColloidVoice.host.c
	@grep -q 'e->stage != COL_EG_ATTACK)' build/break_col_atk/ColloidVoice.host.c || \
	  { echo "colloid_break_atk: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_atk $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_atk -lm
	@if ./build/colloid_break_atk >/dev/null 2>&1; then \
	  echo "colloid_break_atk: FAILED (an attack that outlives the gate not caught)"; exit 1; \
	else echo "colloid_break_atk: caught (law CO-GATE fails as expected)"; fi
	@# S106 P4: the reset flag is bit 0 (COL_TRIG_FIRST), so the break
	@# turns that bit test into an always-true gate.
	sed 's/if ((first \& COL_TRIG_FIRST) != 0u)/if (1)/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_roll/ColloidVoice.host.c
	@grep -q 'if (1)' build/break_col_roll/ColloidVoice.host.c || \
	  { echo "colloid_break_roll: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_roll $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_roll -lm
	@if ./build/colloid_break_roll >/dev/null 2>&1; then \
	  echo "colloid_break_roll: FAILED (a roll retrigger resetting the gate not caught)"; exit 1; \
	else echo "colloid_break_roll: caught (law CO-ROLLGATE fails as expected)"; fi
	@# S096 P3 C2c: the scan blend without its g step must fail CO-SCAN.
	mkdir -p build/break_col_scan
	sed 's/g0 += (uint32_t)d0;/g0 = g0;/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_scan/ColloidOsc.host.c
	@grep -q 'g0 = g0;' build/break_col_scan/ColloidOsc.host.c || \
	  { echo "colloid_break_scan: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_scan $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_scan -lm
	@if ./build/colloid_break_scan >/dev/null 2>&1; then \
	  echo "colloid_break_scan: FAILED (a stepping scan blend not caught)"; exit 1; \
	else echo "colloid_break_scan: caught (law CO-SCAN fails as expected)"; fi
	@# S103 P6: the mono route's filter mix. monofeed feeds B from A's output
	@# always (no dry feed: spr 127 must still be B alone, CO-MONO fails);
	@# monoramp drops the mix's per-sample ramps (a spr step must land at the
	@# block's end, CO-MONO fails).
	mkdir -p build/break_col_monofeed build/break_col_monoramp
	sed 's/uB = col_drive((1.0f - cx) \* yAg + (cx \* rD) \* px);/uB = col_drive(yAg);/' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_monofeed/ColloidVoice.host.c
	@grep -q 'uB = col_drive(yAg);' build/break_col_monofeed/ColloidVoice.host.c || \
	  { echo "colloid_break_monofeed: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_monofeed $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_monofeed -lm
	@if ./build/colloid_break_monofeed >/dev/null 2>&1; then \
	  echo "colloid_break_monofeed: FAILED (B fed from A in parallel not caught)"; exit 1; \
	else echo "colloid_break_monofeed: caught (law CO-MONO fails as expected)"; fi
	sed -e '/cx += cxS;/d' -e '/oa += oaS;/d' -e '/ob += obS;/d' \
	  $(GEN)/ColloidVoice.host.c > build/break_col_monoramp/ColloidVoice.host.c
	@! grep -q 'cx += cxS;' build/break_col_monoramp/ColloidVoice.host.c || \
	  { echo "colloid_break_monoramp: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_monoramp $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_monoramp -lm
	@if ./build/colloid_break_monoramp >/dev/null 2>&1; then \
	  echo "colloid_break_monoramp: FAILED (a mix without its ramps not caught)"; exit 1; \
	else echo "colloid_break_monoramp: caught (law CO-MONO fails as expected)"; fi
# S099 P1 breaks (law CO-CHP must fail each): the ramp wrapped at the cycle
# end; the gate's floor offset missing; the gate a sum.
	mkdir -p build/break_col_chwrap build/break_col_chc build/break_col_chsign
	sed 's/curve\[(p0 + 0x20000000u) >> 22\]/curve[p0 >> 22]/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_chwrap/ColloidOsc.host.c
	@grep -q 'curve\[p0 >> 22\]' build/break_col_chwrap/ColloidOsc.host.c || \
	  { echo "colloid_break_chwrap: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_chwrap $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_chwrap -lm
	@if ./build/colloid_break_chwrap >/dev/null 2>&1; then \
	  echo "colloid_break_chwrap: FAILED (a wrap at the cycle end not caught)"; exit 1; \
	else echo "colloid_break_chwrap: caught (law CO-CHP fails as expected)"; fi
	sed 's/ + (int32_t)(((p0 << 1) - q0) >> 16);/;/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_chc/ColloidOsc.host.c
	@! grep -q '((p0 << 1) - q0) >> 16' build/break_col_chc/ColloidOsc.host.c || \
	  { echo "colloid_break_chc: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_chc $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_chc -lm
	@if ./build/colloid_break_chc >/dev/null 2>&1; then \
	  echo "colloid_break_chc: FAILED (a gate without its floor not caught)"; exit 1; \
	else echo "colloid_break_chc: caught (law CO-CHP fails as expected)"; fi
	sed 's/- r0\[q0 >> 22\];/+ r0[q0 >> 22];/' \
	  $(GEN)/ColloidOsc.host.c > build/break_col_chsign/ColloidOsc.host.c
	@grep -q '+ r0\[q0 >> 22\];' build/break_col_chsign/ColloidOsc.host.c || \
	  { echo "colloid_break_chsign: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_col_chsign $(HOSTFLAGS) $(OSC_HOST_INC) modules/colloid.c \
	  $(CAT_HOST_SRC) -o build/colloid_break_chsign -lm
	@if ./build/colloid_break_chsign >/dev/null 2>&1; then \
	  echo "colloid_break_chsign: FAILED (a summed gate not caught)"; exit 1; \
	else echo "colloid_break_chsign: caught (law CO-CHP fails as expected)"; fi

colloid_tables:
	cd $(ROOT) && python3 tools/colloid/gen_col_tables.py --check

colloid_cpu_check:
	python3 colloid_cpu.py --elf $(FW_ELF) --count $(COL_COUNT) $(if $(COL_BASE),--baseline $(COL_BASE))

# ---------------------------------------------------------------------------
# S096 P1: the Tetrakt.
#
# What:       tetrakt builds modules/tetrakt.c on the real TetraktVoice.c and
#             TetraktTables.c (extracted), the real Oscillator.c read and bind,
#             colEgK[] (ColloidTables.c), squareRootLut[] and the sample
#             catalogue, and runs laws TK-TRIG .. TK-VEL; then three break
#             builds, each of which must fail its law:
#               fade   R1 restarts at once (FADE becomes START in the trigger)
#                                                                  -> TK-TRIG
#               bias   the clip(b) subtraction removed             -> TK-DRV
#               srr    the 127 entry read through the formula (0.99999)
#                                                                  -> TK-SRR
#               guard  the ring guard's copy removed (S096 P1 §17)
#                                                                  -> TK-RING
#               gain   the read without the bound sample's gain (§19)
#                                                                  -> TK-READ
#               frac   the read without its interpolation (§19)    -> TK-READ
#             tetrakt_tables checks TetraktTables.c against its generator;
#             tetrakt_cpu_check prints the linked counts (tetrakt_cpu.py).
# Accessors:  make -C tools/dsp_test tetrakt | tetrakt_tables | tetrakt_cpu_check.
TKT := $(ROOT)/Core/DSP/Instruments/Tetrakt
tetrakt: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c $(GEN)/oscPwmTables.host.h \
	$(GEN)/oscPwmTables.host.c $(GEN)/oscPwmWarp.host.h | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineControl.h --body \
	  --out $(GEN)/AlkalineControl.host.h
	$(EX) --src $(COL)/ColloidTables.h --body --out $(GEN)/ColloidTables.host.h
	$(EX) --src $(COL)/ColloidTables.c --body --out $(GEN)/ColloidTables.host.c
	$(EX) --src $(ROOT)/Core/DSPAudio/squareRootLut.c --object squareRootLut \
	  --out $(GEN)/tkt_squareRootLut.c
	for f in TetraktTables.h TetraktTables.c TetraktVoice.h TetraktVoice.c; do \
	  $(EX) --src $(TKT)/$$f --body --out $(GEN)/$${f%.*}.host.$${f##*.} || exit 1; \
	done
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c $(CAT_HOST_SRC) -o build/tetrakt -lm
	./build/tetrakt
	mkdir -p build/break_tkt_fade
	sed 's/L->stage = TKT_STAGE_FADE;/L->stage = TKT_STAGE_START;/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_fade/TetraktVoice.host.c
	@grep -q 'TKT_STAGE_PLAY \&\& L->env >= TKT_QUIET)' build/break_tkt_fade/TetraktVoice.host.c || \
	  { echo "tetrakt_break_fade: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_fade $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_fade -lm
	@if ./build/tetrakt_break_fade >/dev/null 2>&1; then \
	  echo "tetrakt_break_fade: FAILED (a restart without the fade not caught)"; exit 1; \
	else echo "tetrakt_break_fade: caught (law TK-TRIG fails as expected)"; fi
	mkdir -p build/break_tkt_bias
	sed 's/d = tkt_clip(x \* dG + dB) - dCB;/d = tkt_clip(x * dG + dB);/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_bias/TetraktVoice.host.c
	@grep -q 'd = tkt_clip(x \* dG + dB);' build/break_tkt_bias/TetraktVoice.host.c || \
	  { echo "tetrakt_break_bias: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_bias $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_bias -lm
	@if ./build/tetrakt_break_bias >/dev/null 2>&1; then \
	  echo "tetrakt_break_bias: FAILED (a drive offset not caught)"; exit 1; \
	else echo "tetrakt_break_bias: caught (law TK-DRV fails as expected)"; fi
	mkdir -p build/break_tkt_srr
	sed 's/L->srrRate = tktSrrRate\[tkt_idx(srr)\];/L->srrRate = 0.9999f;/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_srr/TetraktVoice.host.c
	@grep -q 'L->srrRate = 0.9999f;' build/break_tkt_srr/TetraktVoice.host.c || \
	  { echo "tetrakt_break_srr: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_srr $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_srr -lm
	@if ./build/tetrakt_break_srr >/dev/null 2>&1; then \
	  echo "tetrakt_break_srr: FAILED (an inexact full rate not caught)"; exit 1; \
	else echo "tetrakt_break_srr: caught (law TK-SRR fails as expected)"; fi
	mkdir -p build/break_tkt_guard
	sed 's/line\[0\] = ring\[TKT_RING - 1u\];/(void)0;/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_guard/TetraktVoice.host.c
	@! grep -q 'line\[0\] = ring\[TKT_RING - 1u\];' build/break_tkt_guard/TetraktVoice.host.c || \
	  { echo "tetrakt_break_guard: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_guard $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_guard -lm
	@if ./build/tetrakt_break_guard >/dev/null 2>&1; then \
	  echo "tetrakt_break_guard: FAILED (a stale ring guard not caught)"; exit 1; \
	else echo "tetrakt_break_guard: caught (law TK-RING fails as expected)"; fi
	mkdir -p build/break_tkt_gain
	sed 's/const float rs = L->bindGain \* (1.0f \/ 4096.0f);/const float rs = 1.0f \/ 4096.0f;/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_gain/TetraktVoice.host.c
	@grep -q 'const float rs = 1.0f / 4096.0f;' build/break_tkt_gain/TetraktVoice.host.c || \
	  { echo "tetrakt_break_gain: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_gain $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_gain -lm
	@if ./build/tetrakt_break_gain >/dev/null 2>&1; then \
	  echo "tetrakt_break_gain: FAILED (a missing bind gain not caught)"; exit 1; \
	else echo "tetrakt_break_gain: caught (law TK-READ fails as expected)"; fi
	mkdir -p build/break_tkt_frac
	sed 's/(int32_t)(ph \& 0xFFFu) \* /0 * /' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_frac/TetraktVoice.host.c
	@grep -q '0 \* ((int32_t)data' build/break_tkt_frac/TetraktVoice.host.c || \
	  { echo "tetrakt_break_frac: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_frac $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_frac -lm
	@if ./build/tetrakt_break_frac >/dev/null 2>&1; then \
	  echo "tetrakt_break_frac: FAILED (a read without interpolation not caught)"; exit 1; \
	else echo "tetrakt_break_frac: caught (law TK-READ fails as expected)"; fi
	# S101 P2 B1: coefficients that jump to the ramp's end (no ramp) must fail
	# TK-TONE.
	mkdir -p build/break_tkt_sub
	sed 's/	float a1 = L->a1 + 0.5f \* (float)TKT_SUB_BLOCK \* da1;/	float a1 = L->a1 + 128.0f * da1;/; s/	float a2 = L->a2 + 0.5f \* (float)TKT_SUB_BLOCK \* da2;/	float a2 = L->a2 + 128.0f * da2;/; s/	float a3 = L->a3 + 0.5f \* (float)TKT_SUB_BLOCK \* da3;/	float a3 = L->a3 + 128.0f * da3;/; s/	a1 += (float)TKT_SUB_BLOCK \* da1;/	(void)0;/; s/	a2 += (float)TKT_SUB_BLOCK \* da2;/	(void)0;/; s/	a3 += (float)TKT_SUB_BLOCK \* da3;/	(void)0;/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_sub/TetraktVoice.host.c
	@grep -q 'float a1 = L->a1 + 128.0f \* da1;' build/break_tkt_sub/TetraktVoice.host.c || \
	  { echo "tetrakt_break_sub: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_sub $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_sub -lm
	@if ./build/tetrakt_break_sub 2>&1 | grep -Eq 'TK-TONE +failures: [1-9]'; then \
	  echo "tetrakt_break_sub: caught (law TK-TONE fails as expected)"; \
	else echo "tetrakt_break_sub: FAILED (an unramped coefficient jump not caught)"; exit 1; fi
	# S101 P2 A2q: a carry that holds the envelope must fail TK-A2Q.
	mkdir -p build/break_tkt_a2q
	sed 's/	L->env \*= L->envMul;/	(void)L->envMul;/' $(GEN)/TetraktVoice.host.c \
	  > build/break_tkt_a2q/TetraktVoice.host.c
	@grep -q '(void)L->envMul;' build/break_tkt_a2q/TetraktVoice.host.c || \
	  { echo "tetrakt_break_a2q: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_a2q $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_a2q -lm
	@if ./build/tetrakt_break_a2q 2>&1 | grep -Eq 'TK-A2Q +failures: [1-9]'; then \
	  echo "tetrakt_break_a2q: caught (law TK-A2Q fails as expected)"; \
	else echo "tetrakt_break_a2q: FAILED (a held envelope not caught)"; exit 1; fi
	# S104 P1: no T6-pre-emption on a shared layer must fail TK-T7.
	mkdir -p build/break_tkt_t7
	sed '/if (altDecay \&\& (L->pflags \& TKT_PF_PEND) \&\&/,/continue;/ s/continue;/;/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_t7/TetraktVoice.host.c
	@if cmp -s $(GEN)/TetraktVoice.host.c build/break_tkt_t7/TetraktVoice.host.c; then \
	  echo "tetrakt_break_t7: sed did not apply"; exit 1; fi
	$(HOSTCC) -Ibuild/break_tkt_t7 $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_t7 -lm
	@if ./build/tetrakt_break_t7 2>&1 | grep -Eq 'TK-T7 +failures: [1-9]'; then \
	  echo "tetrakt_break_t7: caught (law TK-T7 fails as expected)"; \
	else echo "tetrakt_break_t7: FAILED (T6 not pre-empting T7 not caught)"; exit 1; fi
	# S104 P1: no seam select must fail TK-LOOP's form-A check.
	mkdir -p build/break_tkt_seam
	sed 's/(form == TKT_FORM_A \&\& idx + 1u == le) ? ls : idx + 1u/idx + 1u/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_seam/TetraktVoice.host.c
	@! grep -q 'TKT_FORM_A && idx + 1u == le' build/break_tkt_seam/TetraktVoice.host.c || \
	  { echo "tetrakt_break_seam: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_seam $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_seam -lm
	@if ./build/tetrakt_break_seam 2>&1 | grep -Eq 'TK-LOOP +failures: [1-9]'; then \
	  echo "tetrakt_break_seam: caught (law TK-LOOP fails as expected)"; \
	else echo "tetrakt_break_seam: FAILED (a missing seam select not caught)"; exit 1; fi
	# S104 P1: never predicting a seam must fail TK-LOOP too (S104 P1
	# assessment: the prediction is the seamPh compare).
	mkdir -p build/break_tkt_predict
	sed 's/L->osc.phase >= L->seamPh/L->osc.phase >= 0xFFFFFFFFu/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_predict/TetraktVoice.host.c
	@grep -q 'L->osc.phase >= 0xFFFFFFFFu' build/break_tkt_predict/TetraktVoice.host.c || \
	  { echo "tetrakt_break_predict: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_predict $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_predict -lm
	@if ./build/tetrakt_break_predict 2>&1 | grep -Eq 'TK-LOOP +failures: [1-9]'; then \
	  echo "tetrakt_break_predict: caught (law TK-LOOP fails as expected)"; \
	else echo "tetrakt_break_predict: FAILED (no seam prediction not caught)"; exit 1; fi
	# S104 P1 assessment: claiming a slot in a restart block must fail
	# TK-LOOP's restart-block check.
	mkdir -p build/break_tkt_restart
	sed 's/if (seamMask != 0u \&\& !anyStart)/if (seamMask != 0u)/' \
	  $(GEN)/TetraktVoice.host.c > build/break_tkt_restart/TetraktVoice.host.c
	@! grep -q 'seamMask != 0u && !anyStart' build/break_tkt_restart/TetraktVoice.host.c || \
	  { echo "tetrakt_break_restart: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_tkt_restart $(HOSTFLAGS) $(OSC_HOST_INC) modules/tetrakt.c \
	  $(CAT_HOST_SRC) -o build/tetrakt_break_restart -lm
	@if ./build/tetrakt_break_restart 2>&1 | grep -Eq 'TK-LOOP +failures: [1-9]'; then \
	  echo "tetrakt_break_restart: caught (law TK-LOOP fails as expected)"; \
	else echo "tetrakt_break_restart: FAILED (a claim in a restart block not caught)"; exit 1; fi

tetrakt_tables:
	cd $(ROOT) && python3 tools/tetrakt/gen_tkt_tables.py --check

# ---------------------------------------------------------------------------
# S103 P1: the Katran.
#
# What:       katran builds modules/katran.c on the real KatranVoice.c,
#             KatranOsc.c and KatranTables.c (extracted), the real stock
#             tables, the real PWM width and warp tables, a synthetic arena
#             and a seeded RNG, and runs laws KA-BOOT .. KA-BND.
#             katran_tables checks KatranTables.c against its generator;
#             katran_cpu_check prints the linked counts (katran_cpu.py).
#             S103 P2: katran also runs two break builds: katran_break_dly
#             drops the delay read's fraction (law KA-DLY must fail) and
#             katran_break_pwm stores the PWM D sum unhalved, the bug B2 form
#             (law KA-RANGE must fail).
#             S103 P4: two more: katran_break_fold drops the 1/32768 from the
#             folded distortion dry gain tw0 (a wrong folded scale: law KA-FOLD
#             must fail) and katran_break_rot (S103 P5) puts wid 0 on the
#             collapsing law (k = +1: law KA-ROT must fail).
#             S105 P1: four more: katran_break_pmclamp removes the FM read's
#             time clamp (law KT-FM must fail), katran_break_band inverts the
#             band's resonance feedback (law KA-FOLD must fail; review R-4)
#             katran_break_ramp holds the delay time at the block's start
#             (law KA-DLY's ramp case must fail; review R-2) and
#             katran_break_warp puts the patch LFO's shape warp back on the
#             rate table (law KT-RATE (f) must fail; review R-1).
#             S109: katran_break_srr freezes the SRR hold at its entry value
#             (law KA-SRR must fail).
# Accessors:  make -C tools/dsp_test katran | katran_tables | katran_cpu_check.
KAT := $(ROOT)/Core/DSP/Instruments/Katran
katran: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c $(GEN)/oscPwmTables.host.h \
	$(GEN)/oscPwmTables.host.c $(GEN)/oscPwmWarp.host.h | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineControl.h --body \
	  --out $(GEN)/AlkalineControl.host.h
	$(EX) --src $(KAT)/KatranTables.h --body --out $(GEN)/KatranTables.host.h
	$(EX) --src $(KAT)/KatranTables.c --body --out $(GEN)/KatranTables.host.c
	$(EX) --src $(KAT)/KatranOsc.h --body --out $(GEN)/KatranOsc.host.h
	$(EX) --src $(KAT)/KatranOsc.c --body --out $(GEN)/KatranOsc.host.c
	$(EX) --src $(KAT)/KatranVoice.h --body --out $(GEN)/KatranVoice.host.h
	$(EX) --src $(KAT)/KatranVoice.c --body --out $(GEN)/KatranVoice.host.c
	for t in sine_table sawTable triTable recTable; do \
	  src=$(STOCK_FULL); [ $$t = sine_table ] && src=$(ROOT)/Core/DSPAudio/wavetable.c; \
	  $(EX) --src $$src --object $$t --out $(GEN)/kat_$$t.raw.c && \
	  sed "s/const int16_t $$t/int16_t $$t/" $(GEN)/kat_$$t.raw.c > $(GEN)/kat_$$t.c || exit 1; \
	done
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran -lm
	./build/katran
	mkdir -p build/break_kat_dly build/break_kat_pwm
	sed 's/(int32_t)((pos >> 1) \& 0x7FFFu)/0/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_dly/KatranVoice.host.c
	@grep -q 'const int32_t fr = 0;' build/break_kat_dly/KatranVoice.host.c || \
	  { echo "katran_break_dly: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_dly $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_dly -lm
	@if ./build/katran_break_dly >/dev/null 2>&1; then \
	  echo "katran_break_dly: FAILED (a read without its fraction not caught)"; exit 1; \
	else echo "katran_break_dly: caught (law KA-DLY fails as expected)"; fi
	# S105 P1 A7: the read text carries the feedback offset (+ fo)
	sed 's/sign \* kat_read(row, q\( + fo\)\{0,1\})) >> 1;/sign * kat_read(row, q\1));/g' \
	  $(GEN)/KatranOsc.host.c > build/break_kat_pwm/KatranOsc.host.c
	@! grep -q 'kat_read(row, q[^)]*)) >> 1;' build/break_kat_pwm/KatranOsc.host.c || \
	  { echo "katran_break_pwm: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_pwm $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_pwm -lm
	@if ./build/katran_break_pwm >/dev/null 2>&1; then \
	  echo "katran_break_pwm: FAILED (an unhalved PWM D sum not caught)"; exit 1; \
	else echo "katran_break_pwm: caught (law KA-RANGE fails as expected)"; fi
	mkdir -p build/break_kat_fold build/break_kat_rot
	sed 's/(1.0f - v->tWet) \* KAT_INV_32768;/(1.0f - v->tWet);/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_fold/KatranVoice.host.c
	@! grep -q '(1.0f - v->tWet) \* KAT_INV_32768;' build/break_kat_fold/KatranVoice.host.c || \
	  { echo "katran_break_fold: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_fold $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_fold -lm
	@if ./build/katran_break_fold >/dev/null 2>&1; then \
	  echo "katran_break_fold: FAILED (a wrong folded scale not caught)"; exit 1; \
	else echo "katran_break_fold: caught (law KA-FOLD fails as expected)"; fi
	sed 's/k = -1.0f;$$/k = 1.0f;/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_rot/KatranVoice.host.c
	@! grep -q 'k = -1.0f;$$' build/break_kat_rot/KatranVoice.host.c || \
	  { echo "katran_break_rot: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_rot $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_rot -lm
	@if ./build/katran_break_rot >/dev/null 2>&1; then \
	  echo "katran_break_rot: FAILED (a collapsing wid 0 not caught)"; exit 1; \
	else echo "katran_break_rot: caught (law KA-ROT fails as expected)"; fi
	# S105 P1: the FM clamp removed; KT-FM must catch a read of the current
	# block's unwritten samples.
	mkdir -p build/break_kat_pmclamp
	sed 's/KAT_TIME_MIN + ((c == 0u) ? pmA : 0.0f)/KAT_TIME_MIN/; s/KAT_TIME_MIN_H + pmB/KAT_TIME_MIN_H/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_pmclamp/KatranVoice.host.c
	@! grep -q 'KAT_TIME_MIN + ((c' build/break_kat_pmclamp/KatranVoice.host.c || \
	  { echo "katran_break_pmclamp: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_pmclamp $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_pmclamp -lm
	@if ./build/katran_break_pmclamp >/dev/null 2>&1; then \
	  echo "katran_break_pmclamp: FAILED (an unwritten-sample read not caught)"; exit 1; \
	else echo "katran_break_pmclamp: caught (law KT-FM fails as expected)"; fi
	# S105 P1 (C1.50, review R-4): the band's resonance feedback inverted;
	# KA-FOLD's band reference must catch it.
	mkdir -p build/break_kat_band
	sed 's/const float xb = mk \* xin + rres \* sL;/const float xb = mk * xin - rres * sL;/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_band/KatranVoice.host.c
	@! grep -q 'mk \* xin + rres \* sL;' build/break_kat_band/KatranVoice.host.c || \
	  { echo "katran_break_band: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_band $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_band -lm
	@if ./build/katran_break_band >/dev/null 2>&1; then \
	  echo "katran_break_band: FAILED (an inverted resonance not caught)"; exit 1; \
	else echo "katran_break_band: caught (law KA-FOLD fails as expected)"; fi
	# S105 P1 (review R-2): the delay read's per-sample time ramp removed (the
	# block-held T of the first step-4 form); KA-DLY's ramp case must catch it.
	mkdir -p build/break_kat_ramp
	sed 's/const uint32_t stepq = 65536u - sq;/const uint32_t stepq = 65536u;/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_ramp/KatranVoice.host.c
	@! grep -q 'stepq = 65536u - sq;' build/break_kat_ramp/KatranVoice.host.c || \
	  { echo "katran_break_ramp: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_ramp $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_ramp -lm
	@if ./build/katran_break_ramp >/dev/null 2>&1; then \
	  echo "katran_break_ramp: FAILED (a block-held delay time not caught)"; exit 1; \
	else echo "katran_break_ramp: caught (law KA-DLY fails as expected)"; fi
	# S105 P1 (review R-1): the patch LFO's shape warp reads the rate table's
	# 1 / ticks again instead of the inverted output; KT-RATE (f) must catch it.
	mkdir -p build/break_kat_warp
	sed 's/0.45f \* lfm \* invCv/0.45f * lfm * inv/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_warp/KatranVoice.host.c
	@! grep -q 'lfm \* invCv' build/break_kat_warp/KatranVoice.host.c || \
	  { echo "katran_break_warp: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_warp $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_warp -lm
	@if ./build/katran_break_warp >/dev/null 2>&1; then \
	  echo "katran_break_warp: FAILED (a warp off the inverted output not caught)"; exit 1; \
	else echo "katran_break_warp: caught (law KT-RATE fails as expected)"; fi
	# S109: the SRR hold frozen at its entry value; KA-SRR must catch it.
	mkdir -p build/break_kat_srr
	sed 's/hold = wrap ? posq : hold;/hold = hold;/' \
	  $(GEN)/KatranVoice.host.c > build/break_kat_srr/KatranVoice.host.c
	@grep -q 'hold = hold;' build/break_kat_srr/KatranVoice.host.c || \
	  { echo "katran_break_srr: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_kat_srr $(HOSTFLAGS) $(OSC_HOST_INC) -DWAVETABLE_ROW_POINTS=1024u \
	  modules/katran.c -o build/katran_break_srr -lm
	@if ./build/katran_break_srr 2>&1 | grep -q 'KA-SRR'; then \
	  echo "katran_break_srr: caught (law KA-SRR fails as expected)"; \
	else echo "katran_break_srr: FAILED"; exit 1; fi

katran_tables:
	cd $(ROOT) && python3 tools/katran/gen_kat_tables.py --check

katran_cpu_check:
	python3 katran_cpu.py --elf $(FW_ELF) $(if $(KAT_BASE),--baseline $(KAT_BASE))

# ---------------------------------------------------------------------------
# S109: the Drum engine (modules/drum.c, laws DR-ZERO .. DR-MIXF). DR-ZERO
# compares each configuration's CRC with baselines/s109/drum_zero.txt,
# recorded at S109 step 3 before any Drum change; DRUM_RECORD=1 rewrites it
# (only at that step). One break: osc2_mod_base read as 1/127 extra on the
# fm path must fail DR-ZERO.
drum: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c $(GEN)/oscPwmTables.host.h \
	$(GEN)/oscPwmTables.host.c $(GEN)/oscPwmWarp.host.h | $(GEN)
	$(EX) --src $(ROOT)/Core/DSPAudio/Decay.h --body --out $(GEN)/drum_decay_type.c
	$(EX) --src $(ROOT)/Core/DSPAudio/SlopeEg2.h --body --out $(GEN)/drum_slope_type.c
	$(EX) --src $(ROOT)/Core/DSPAudio/transientGenerator.h --body --out $(GEN)/vf_transient.c
	$(EX) --src $(ROOT)/Core/DSPAudio/snapEg.h --body --out $(GEN)/vf_snap.c
	$(EX) --src $(ROOT)/Core/DSPAudio/dither.h --body --out $(GEN)/drum_dither.h
	$(EX) --src $(ROOT)/Core/DSPAudio/Decay.c --body --out $(GEN)/drum_decay.c
	$(EX) --src $(ROOT)/Core/DSPAudio/SlopeEg2.c --body --out $(GEN)/drum_slope.c
	$(EX) --src $(ROOT)/Core/DSPAudio/snapEg.c --body --out $(GEN)/drum_snap.c
	$(EX) --src $(ROOT)/Core/DSPAudio/transientGenerator.c --body --out $(GEN)/drum_transient.c
	$(EX) --src $(ROOT)/Core/DSPAudio/distortion.c --body --out $(GEN)/drum_distortion.c
	$(EX) --src $(ROOT)/Core/DSPAudio/distortion.h --func distortion_curveSampleF --out $(GEN)/drum_distcurve.c
	$(EX) --src $(ROOT)/Core/DSPAudio/distortion.h --func distortion_curveSample16 --out $(GEN)/drum_distcurve16.c
	$(EX) --src $(ROOT)/Core/DSPAudio/distortionMakeup.c --body --out $(GEN)/drum_distortion_makeup.c
	$(EX) --src $(ROOT)/Core/DSPAudio/dither.c --body --out $(GEN)/drum_dither.c
	$(EX) --src $(ROOT)/Core/DSPAudio/BufferTools.c --body --out $(GEN)/drum_buffertools.c
	$(EX) --src $(ROOT)/Core/DSPAudio/BufferTools.h --body --out $(GEN)/drum_buffertools.h
	$(EX) --src $(ROOT)/Core/DSPAudio/1PoleLp.c --body --out $(GEN)/drum_onepole.c
	$(EX) --src $(ROOT)/Core/DSPAudio/1PoleLp.h --body --out $(GEN)/drum_onepole.h
	$(EX) --src $(ROOT)/Core/DSPAudio/ResonantFilter.c --body --out $(GEN)/drum_resonantfilter.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voicePostChain.h --body --out $(GEN)/drum_postchain.h
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceSpace.h --body --out $(GEN)/voiceSpace.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceSpace.c --body --out $(GEN)/voiceSpace.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Tetrakt/TetraktTables.c --object tktFbLpK --out $(GEN)/vs_tables.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFold.h --body --out $(GEN)/voiceFold.host.h
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFoldTables.c --body --out $(GEN)/voiceFoldTables.host.c
	$(EX) --src $(ROOT)/Core/DSPAudio/voiceFold.c --body --out $(GEN)/voiceFold.host.c
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumVoice.h --body --out $(GEN)/DrumVoice.host.h
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Drum/DrumVoice.c --body --out $(GEN)/DrumVoice.host.c
	for t in sine_table sawTable triTable recTable; do \
	  src=$(STOCK_FULL); [ $$t = sine_table ] && src=$(ROOT)/Core/DSPAudio/wavetable.c; \
	  $(EX) --src $$src --object $$t --out $(GEN)/drum_$$t.raw.c && \
	  sed "s/const int16_t $$t/int16_t $$t/" $(GEN)/drum_$$t.raw.c > $(GEN)/drum_$$t.c || exit 1; \
	done
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) -Wno-unknown-attributes modules/drum.c -o build/drum -lm
	./build/drum $(if $(DRUM_RECORD),--record,--check) baselines/s109/drum_zero.txt
	mkdir -p build/break_drum_base
	sed 's/const float c = voice->fmModBase;/const float c = voice->fmModBase + (1.0f \/ 127.0f);/' \
	  $(GEN)/DrumVoice.host.c > build/break_drum_base/DrumVoice.host.c
	@grep -q 'voice->fmModBase + (1.0f / 127.0f)' build/break_drum_base/DrumVoice.host.c || \
	  { echo "drum_break_base: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_drum_base $(HOSTFLAGS) $(OSC_HOST_INC) -Wno-unknown-attributes \
	  modules/drum.c -o build/drum_break_base -lm
	@if ./build/drum_break_base --check baselines/s109/drum_zero.txt >/dev/null 2>&1; then \
	  echo "drum_break_base: FAILED (a base-depth misread not caught)"; exit 1; \
	else echo "drum_break_base: caught (law DR-ZERO fails as expected)"; fi

# S096 P2 F6: the bus compressor's sidechain duck (law BC-SC), and a break
# build whose duck always lands in one block (it must fail BC-SC).
buscomp: | $(GEN)
	$(EX) --src $(ROOT)/Core/Bank/Scene/SceneData.h --typedef scene_bus_comp_field_t \
	  --macro SCENE_BUS_COMP_MODE_OFF --macro SCENE_BUS_COMP_MODE_ST1 \
	  --macro SCENE_BUS_COMP_MODE_ST2 --macro SCENE_BUS_COMP_SIDECHAIN_OFF \
	  --out $(GEN)/sc_scene.c
	$(EX) --src $(ROOT)/Core/DSPAudio/BusCompressor.c --body \
	  --out $(GEN)/BusCompressor.host.c
	$(HOSTCC) $(HOSTFLAGS) modules/buscomp.c -o build/buscomp -lm
	./build/buscomp
	mkdir -p build/break_bc_sc
	sed 's/const float n = busComp_scAttackBlocks(t \* 127.0f);/const float n = 0.0f * busComp_scAttackBlocks(t * 127.0f);/' \
	  $(GEN)/BusCompressor.host.c > build/break_bc_sc/BusCompressor.host.c
	@grep -q 'const float n = 0.0f \* busComp_scAttackBlocks' build/break_bc_sc/BusCompressor.host.c || \
	  { echo "buscomp_break_sc: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_bc_sc $(HOSTFLAGS) modules/buscomp.c -o build/buscomp_break_sc -lm
	@if ./build/buscomp_break_sc >/dev/null 2>&1; then \
	  echo "buscomp_break_sc: FAILED (a duck that always snaps not caught)"; exit 1; \
	else echo "buscomp_break_sc: caught (law BC-SC fails as expected)"; fi

tetrakt_cpu_check:
	python3 tetrakt_cpu.py --elf $(FW_ELF) $(if $(TKT_BASE),--baseline $(TKT_BASE))

# S094 P1 S4: the post-filter and A3 tables (generator mirror and neutral
# entries).
alk_post_tables:
	cd $(ROOT) && python3 tools/alkaline/gen_alk_post_tables.py --check

# ---------------------------------------------------------------------------
# S093 P4: linked-image loop gates for the Alkaline integration.
#
# What:       elf_p4_snapshot writes the baseline loop dumps of a known-good
#             image (the P3 image, before any Alkaline code is linked):
#               - every oscillator, filter, transient and fold symbol
#                 (P4_OSC_SYMS), with elf_loopdump.py;
#               - mixer_calcNextSampleBlock(), whose voice renders are inlined.
#             elf_p4_check dumps the current image the same way and compares:
#               - elf_loopdump.py --compare: 0 MISSING per-sample loops
#                 (RENAMED passes; dispatch fragments may move);
#               - elf_hotloops.py --compare on the mixer: 0 GREW. LTO re-lays
#                 the mixer out when the set of inlined engines changes
#                 (P3 §2.3), so a GREW is checked by source pairing on the -g
#                 twins (elf_loopsrc.py, S093_P5 §3.2) before it is accepted or
#                 rejected.
# Why:        MEMORY.md (S089 ceiling): adding Alkaline must not lengthen any
#             other engine's per-sample loop. The S086 targets were removed in
#             f3805478; this is their replacement against a P4 baseline.
# Inputs:     FW_ELF (default: the firmware build output); P4BASE (the tracked
#             baseline folder).
# Outputs:    $(P4BASE)/osc.txt, $(P4BASE)/mixer.txt; build/p4_*_now.txt;
#             exit 1 on a MISSING or GREW.
# Accessors:  make -C tools/dsp_test elf_p4_snapshot | elf_p4_check.
# Affiliates: elf_loopdump.py, elf_hotloops.py, elf_loopsrc.py; S093_P3 §2.3.
FW_ELF ?= $(ROOT)/build/lxr02.elf
# The baselines are records, so they live in the tree, not in a build folder:
# the root `make clean` removes $(ROOT)/build (S093 P5). S093 P8 re-baselines
# the ten wavetable readers: removing their 8-bit copies (D9) and using the
# fixed 1,024-point read replaces their P4 loops by design.
# S096 P1 §17 (D4) re-baselines from the accepted Tetrakt image: the
# Tetrakt's osc_renderTyped() call moved the LTO partitions, so 16 loops
# changed register text at equal instruction counts and osc_wtbPlanBlock
# unrolled (worst block 199 -> 120); the mixer's 58 loops are equal.
# S106 P7 (assessment A4): the default follows the newest accepted baseline,
# B-1 of S106 P7 (c22a5607). The S096 P1 baseline no longer matched the tree
# before P7 (89 loops, 68 exact at c22a5607), so the bare target failed and
# every session passed P4BASE by hand. Pass P4BASE to compare another phase.
# S109: the default moves to the S109 image (baselines/s109/p4base): S109
# shortened osc_slpFmRampBlock's two loops (51 / 50 -> 49 / 48, the register
# form, law FR3) and nothing else in the oscillator set; the mixer's hot loops
# equal the S106 P7 / S108 ones (elf_hotloops: 38 equal, 0 grew).
P4BASE ?= baselines/s109/p4base
P4_OSC_SYMS := SVF_calcBlockZDF calcFmBlock calcNextOscSampleBlock \
  calcNextOscSampleRingBlock calcNextOscSampleSyncBlock calcNoiseRingBlock \
  calcSampleOscFmBlock calcSampleOscRingBlock calcSampleOscSyncBlock \
  calcSineRingBlock calcSineSyncBlock calcWavetableOscRingBlock \
  calcWavetableOscSyncBlock oscSection_renderOldCarrier osc_buildLoopSyncList \
  osc_buildSyncList osc_renderTypedFmRamp osc_setFreq osc_slpFmBlock \
  osc_slpFmRampBlock osc_slpPlainBlock osc_slpRingBlock osc_slpSyncBlock \
  osc_smpFmBlock osc_smpFmRampBlock osc_smpPlainBlock osc_smpRingBlock \
  osc_smpSyncBlock osc_wtbBlendBlock osc_wtbFmBlendBlock osc_wtbFmBlendRampBlock \
  osc_wtbFmBlock osc_wtbFmRampBlock osc_wtbPlainBlock osc_wtbPlanBlock \
  osc_wtbRingBlendBlock osc_wtbRingBlock osc_wtbSyncBlendBlock osc_wtbSyncBlock \
  transient_calcUserBlock voiceFold_asnLoop voiceFold_chbLoop voiceFold_fd2Loop \
  voiceFold_process voiceFold_sinLoop voiceFold_triLoop busComp_processBlock \
  osc_pwmDPlainBlock osc_pwmWtPlainBlock \
  osc_pwmDFmBlock osc_pwmWtFmBlock \
  osc_pwmDFmRampBlock osc_pwmWtFmRampBlock \
  osc_pwmDRingBlock osc_pwmWtRingBlock \
  osc_pwmDSyncBlock osc_pwmWtSyncBlock
# S094 P1 S3: the fifteen PWM loops (.itcm.s094p1) join the gate from the s3
# snapshot on, so S4/S5 must leave them unchanged. S099 P1 §15.10: the five
# WS (pwm Sin) loops left with the form; a baseline that has them reports
# them MISSING.

elf_p4_snapshot:
	mkdir -p $(P4BASE)
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(P4_OSC_SYMS),--sym $(s)) \
	  --out $(P4BASE)/osc.txt
	python3 elf_loopdump.py --elf $(FW_ELF) --sym mixer_calcNextSampleBlock \
	  --out $(P4BASE)/mixer.txt

elf_p4_check:
	mkdir -p build
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(P4_OSC_SYMS),--sym $(s)) \
	  --out build/p4_osc_now.txt
	python3 elf_loopdump.py --compare $(P4BASE)/osc.txt build/p4_osc_now.txt
	python3 elf_loopdump.py --elf $(FW_ELF) --sym mixer_calcNextSampleBlock \
	  --out build/p4_mixer_now.txt
	python3 elf_hotloops.py --compare $(P4BASE)/mixer.txt build/p4_mixer_now.txt

# ---------------------------------------------------------------------------
# S099 P1: the engines' loop identity (the Alkaline's B2R wrappers, the
# Colloid's oscillator and filter loops, the Tetrakt's sync block), against a
# snapshot taken before the phase. elf_p4_check covers the oscillator and
# mixer loops; this covers the engines elf_p4_check does not.
#
# What:       elf_s099_snapshot writes $(S099BASE)/engines.txt; elf_s099_check
#             dumps the same symbols from $(FW_ELF) and compares (exit 1 on a
#             MISSING or GREW).
# Accessors:  make -C tools/dsp_test elf_s099_snapshot | elf_s099_check
#             [S099BASE=baselines/s099p1/<phase>].
# S106 P7 (assessment A4): the default is S106 P7's B-1 (c22a5607); the S099
# P1 "pre" baseline no longer matched the tree before P7 (15 loops, 14 exact).
S099BASE ?= baselines/s106p7/s099
S099_SYMS := DiodeLadder_renderB2Osc DiodeLadder_renderB2Osc2 \
  DiodeLadder_renderB2OscPwm DiodeLadder_renderB2OscPwmWt alk_renderWav alk_renderWtb \
  col_oscPairStore col_oscPairAdd col_pwmPairStore col_pwmPairAdd col_warpStore \
  col_warpAdd col_scanPairStore col_scanPairAdd col_renderPar col_renderSer \
  Colloid_calcVoiceAsync Tetrakt_calcVoiceSyncBlock

elf_s099_snapshot:
	mkdir -p $(S099BASE)
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(S099_SYMS),--sym $(s)) \
	  --out $(S099BASE)/engines.txt

elf_s099_check:
	mkdir -p build
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(S099_SYMS),--sym $(s)) \
	  --out build/s099_engines_now.txt
	python3 elf_loopdump.py --compare $(S099BASE)/engines.txt build/s099_engines_now.txt

# ---------------------------------------------------------------------------
# S108 P0: the UI_OS gate (the cold UI / storage sources at -Os, root Makefile).
#
# What:       ui_os_snapshot records, from $(FW_ELF), every loop of
#             UI_OS_LOOP_SYMS (the oscillator set, the engines' set, the
#             mixer, the Katran wrappers, the Spc spatializer, CrumpBit's grain
#             function and the Space delay) and the longest straight path
#             (elf_blockpath.py) of UI_OS_PATH_SYMS (every interrupt handler
#             that reaches the sequencer, MIDI, USB or the front panel; the
#             render function; TIM3's scheduler; the MIDI dispatch; the
#             front-panel service; every voice's async and trigger) into
#             $(UIOSBASE). ui_os_check takes the same from the current
#             $(FW_ELF) into $(UIOSNOW) and prints both comparisons.
# Why:        -Os on code that LTO shares partitions with can move DSP code
#             anywhere; the S108 P0 measurement found a fixed, small set of
#             differences, and this target shows any departure from it. The
#             comparisons do not stop the target (a leading '-'): the
#             expected report is a known, non-empty difference, and the step
#             compares it by eye (one summary line, three path lines).
# Inputs:     FW_ELF (default the root build); UIOSBASE, UIOSNOW (overridable,
#             so a trial can write outside the tree).
# Accessors:  make -C tools/dsp_test ui_os_snapshot | ui_os_check
# Affiliates: root Makefile UI_OS; elf_loopdump.py, elf_blockpath.py;
#             crumpbit_cpu_check, katran_cpu_check, space_cpu_check (run them
#             beside it).
UIOSBASE ?= baselines/s108p0/ui_os
UIOSNOW ?= build
UI_OS_LOOP_SYMS := $(P4_OSC_SYMS) $(S099_SYMS) mixer_calcNextSampleBlock \
  kat_delayReadA kat_delayReadB kat_coreRenderA kat_coreRenderB kat_coreRenderAD \
  kat_coreRenderBD kat_outRender voiceSpace_process voiceSpace_processMix voiceSpace_lp1 \
  crumpBit_runGrain space_delayRun
UI_OS_PATH_SYMS := TIM3_IRQHandler SysTick_Handler TIM6_DAC_IRQHandler TIM7_IRQHandler \
  USART3_IRQHandler OTG_FS_IRQHandler audio_check_and_render seq_processSchedulerTick \
  midiIn_dispatch timebase_serviceFrontPanelInput Drum_calcVoiceAsync Snare_calcAsyncVoice \
  Cymbal_calcAsyncVoice HiHat_calcAsyncVoice Alkaline_calcVoiceAsync Colloid_calcVoiceAsync \
  Tetrakt_calcVoiceAsync Katran_calcVoiceAsync Drum_triggerVoice Snare_triggerVoice \
  Cymbal_triggerVoice HiHat_triggerVoice Alkaline_triggerVoice Colloid_triggerVoice \
  Tetrakt_triggerVoice Katran_triggerVoice

ui_os_snapshot:
	mkdir -p $(UIOSBASE)
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(UI_OS_LOOP_SYMS),--sym $(s)) \
	  --out $(UIOSBASE)/loops.txt
	for s in $(UI_OS_PATH_SYMS); do \
	  python3 elf_blockpath.py --elf $(FW_ELF) --sym $$s | tail -1 | sed 's/; calls.*//'; \
	done > $(UIOSBASE)/paths.txt

ui_os_check:
	mkdir -p $(UIOSNOW)
	python3 elf_loopdump.py --elf $(FW_ELF) $(foreach s,$(UI_OS_LOOP_SYMS),--sym $(s)) \
	  --out $(UIOSNOW)/ui_os_loops_now.txt
	-python3 elf_loopdump.py --compare $(UIOSBASE)/loops.txt $(UIOSNOW)/ui_os_loops_now.txt
	for s in $(UI_OS_PATH_SYMS); do \
	  python3 elf_blockpath.py --elf $(FW_ELF) --sym $$s | tail -1 | sed 's/; calls.*//'; \
	done > $(UIOSNOW)/ui_os_paths_now.txt
	-diff $(UIOSBASE)/paths.txt $(UIOSNOW)/ui_os_paths_now.txt

fold_tables:
	cd $(ROOT) && python3 tools/plots/gen_fold_tables.py --check

pwm_tables:
	cd $(ROOT) && python3 tools/plots/gen_pwm_tables.py --check

# S091 P1/P2/P3: the real CrumpBitEffect.c and its generated tables against
# the references in modules/crumpbit.c (laws CB1-CB22; CB1-CB4, CB10, CB16,
# CB17 and the CB15/CB19 identity laws bit-exact).
# Break proofs:
#   - S091 P6 (replacing the S091 P2 Sync-key break; the Sync search is
#     gone): the `dly` curve's top step ratio with one square root instead
#     of two ((t_max / t_/2)^(1/2), so rows 125..127 all play t_max) must
#     fail CB1;
#   - the AC memory seeded 0 instead of 128 (a full-scale step on the first
#     sample after init) must fail CB4/CB5;
#   - the flat tone weighted (1, 1) instead of (0, 1) (the return would be
#     s + v, not v) must fail CB4;
#   - the seat without its delay clamp (a share shrink leaves the delay
#     longer than the loop) must fail the CB11 seat law (S091 P4: made
#     deterministic; CB4/CB11 met it only by chance);
#   - the Rate-limit search without its eighth probe (seven steps reach
#     only 127 entries, so the whole arena would give 126) must fail CB6;
#   - S091 P3: the `rvb` wet added around the mix stage (mix 0 no longer
#     the dry signal) must fail CB10;
#   - the `grn` freeze ignored (the record line keeps recording) must fail
#     CB14;
#   - the `pit` phase step with its sign flipped (+12 st plays -12) must
#     fail CB13;
#   - a granular row on a `pit` lane must fail CB9;
#   - S091 P4: a grain fade-out that falls twice as fast as its fade-in
#     (back-to-back grains no longer sum to 1) must fail CB14's copy
#     identity;
#   - the left channel's filter built from the right channel's cutoff must
#     fail CB16;
#   - the grain overwrite clamp removed (grains read into unrecorded or
#     overwritten audio) must fail CB14's read-safety law;
#   - S091 P5: the data-line table built with OR instead of EOR (inverted
#     lines forced high) must fail CB17;
#   - the `grn` echo on the shared 0..1.2 curve instead of 0..0.98 (the
#     echo grows) must fail CB18;
#   - the SVF -> one-pole hand-over skipped (the one-pole starts from the
#     band integrator) must fail CB19;
#   - a grain's span not rounded to a block boundary must fail CB14's
#     block-aligned law;
#   - the one-pole's left k taken from the right cutoff must fail CB16 on
#     `rvb`;
#   - the ages of a dropped or retried trigger not put back to the block
#     start (the P4 defect) must fail CB14's block-aligned law;
#   - S091 P5 follow-up: the `pit` window glide removed (the window jumps
#     to each `win` value, as before) must fail CB21's step law;
#   - the `grn` Q3.12 step not held at 32,767 (+36 st overflows int16 and
#     plays reversed at a low pitch) must fail CB20;
#   - `pit`'s fine pitch ignored (the ratio without midiPitch_detune())
#     must fail CB22;
#   - S091 P6: the `dly` knob limit counting the t_max plateau (the search
#     on <= instead of <, so below 42 BPM the knob travels through rows that
#     all play t_max, the dead travel of R6) must fail CB1;
#   - the `grn` tap fade removed (the gain holds its block-start value, so
#     a delay change steps) must fail CB23;
#   - `grn` rows 0..3 all at the 2-sample minimum must fail CB23;
#   - the `grn` tap's two line guards removed (the reseat no longer
#     silences the tap, and the block no longer holds tap_d inside the
#     line), so an old D outlives a shorter line, must fail CB23 (either
#     guard alone keeps D inside the line).
CB_GEN := $(GEN)/cb_fxbuf.c $(GEN)/cb_efftypes.c $(GEN)/cb_effects.c \
          $(GEN)/cb_params.c \
          $(GEN)/cb_stepscale.c $(GEN)/cb_stepscale.h \
          $(GEN)/cb_tables.h $(GEN)/cb_tables.c $(GEN)/cb_midipitch.c \
          $(GEN)/SpaceKit.host.h $(GEN)/SpaceKit.host.c \
          $(GEN)/SpaceKitDsp.host.c \
          $(GEN)/CrumpBitEffect.host.h $(GEN)/CrumpBitEffect.host.c
crumpbit: | $(GEN)
	$(EX) --src $(ROOT)/Core/DSP/Effects/FxBuffer.h \
	  --typedef fx_share_t --typedef fxbuf_handoff_t \
	  --macro FXBUF_ALIGN_BYTES \
	  --macro FXBUF_VOICE_UNIT_COUNT --macro FXBUF_VOICE_UNIT_SAMPLES \
	  --macro FXBUF_VOICE_UNIT_BYTES --macro FXBUF_EFFECT_POINTER_COUNT \
	  --macro FXBUF_HANDOFF_POINTER_COUNT \
	  --macro FXBUF_HANDOFF_EFFECT_POINTER_BASE \
	  --macro FXBUF_STATE_EFFECT_WRITTEN \
	  --macro FXBUF_SEG_SIDE_L --macro FXBUF_SEG_SIDE_R \
	  --macro FXBUF_SEG_SIDE_BOTH --macro FXBUF_SEG_SIDE_MASK \
	  --macro FXBUF_SEG_SIDE_SHIFT --macro FXBUF_UQ15_ONE \
	  --macro FXBUF_OFFSET_NONE --out $(GEN)/cb_fxbuf.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/EffectTypes.h \
	  --macro EFFECT_SEQ_LANE_COUNT --macro EFFECT_TYPE_OFF \
	  --out $(GEN)/cb_efftypes.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/EffectsManager.h \
	  --macro EFFECT_LANE_MORPH_SOURCE --macro EFFECT_LANE_NONE \
	  --macro EFFECT_TYPE_CRUMPBIT \
	  --typedef effect_io_t --typedef effect_type_ops_t \
	  --out $(GEN)/cb_effects.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/CrumpBit/CrumpBitParameters.h \
	  --typedef crumpbit_param_t --macro CRUMPBIT_PARAM_COUNT \
	  --macro CRUMPBIT_ROW_BIT --macro CRUMPBIT_ROWS_SHARED \
	  --macro CRUMPBIT_ROWS_SUBTYPE --macro CRUMPBIT_ROWS_GRN \
	  --macro CRUMPBIT_ROWS_RVB --macro CRUMPBIT_RVB_DAMP_FLAT \
	  --macro CRUMPBIT_SUBTYPE_DELAY --macro CRUMPBIT_SUBTYPE_COMB \
	  --macro CRUMPBIT_SUBTYPE_PITCH --macro CRUMPBIT_SUBTYPE_GRAIN \
	  --macro CRUMPBIT_SUBTYPE_REVERB --macro CRUMPBIT_SUBTYPE_COUNT \
	  --macro CRUMPBIT_TONE_FLAT \
	  --macro CRUMPBIT_PITCH_ROW_MIN --macro CRUMPBIT_PITCH_ROW_MAX \
	  --macro CRUMPBIT_FILTER_LP --macro CRUMPBIT_FILTER_HP \
	  --macro CRUMPBIT_FILTER_BP --macro CRUMPBIT_FILTER_UBP \
	  --macro CRUMPBIT_FILTER_NOTCH --macro CRUMPBIT_FILTER_PEAK \
	  --macro CRUMPBIT_FILTER_LP2 --macro CRUMPBIT_FILTER_OFF \
	  --out $(GEN)/cb_params.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/CrumpBit/CrumpBitTables.h --body \
	  --out $(GEN)/cb_tables.h
	$(EX) --src $(ROOT)/Core/DSP/Effects/CrumpBit/CrumpBitTables.c --body \
	  --out $(GEN)/cb_tables.c
	$(EX) --src $(ROOT)/Core/Sequencer/StepScale.h \
	  --macro STEP_SCALE_COUNT --macro STEP_SCALE_DEFAULT \
	  --out $(GEN)/cb_stepscale.h
	$(EX) --src $(ROOT)/Core/MIDI/MidiPitch.h \
	  --macro MIDI_PITCH_SEMITONE_UP --func midiPitch_detune \
	  --out $(GEN)/cb_midipitch.c
	$(EX) --src $(ROOT)/Core/Sequencer/StepScale.c \
	  --object stepScale_q8Table --func stepScale_ticksQ8 \
	  --out $(GEN)/cb_stepscale.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/Space/SpaceKit.h --body \
	  --out $(GEN)/SpaceKit.host.h
	$(EX) --src $(ROOT)/Core/DSP/Effects/Space/SpaceKit.c --body \
	  --out $(GEN)/SpaceKit.host.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/Space/SpaceKitDsp.c --body \
	  --out $(GEN)/SpaceKitDsp.host.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/CrumpBit/CrumpBitEffect.h --body \
	  --out $(GEN)/CrumpBitEffect.host.h
	$(EX) --src $(ROOT)/Core/DSP/Effects/CrumpBit/CrumpBitEffect.c --body \
	  --out $(GEN)/CrumpBitEffect.host.c
	$(HOSTCC) $(HOSTFLAGS) modules/crumpbit.c -o build/crumpbit -lm
	./build/crumpbit
	mkdir -p build/break_cb1 build/break_cb2
	sed 's/c->q_hi = sqrtf(sqrtf(/c->q_hi = (sqrtf(/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb1/CrumpBitEffect.host.c
	@grep -q 'c->q_hi = (sqrtf(' build/break_cb1/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb1 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break1 -lm
	@if ./build/crumpbit_break1 >/dev/null 2>&1; then \
	  echo "crumpbit_break1: FAILED (dly curve break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break1: caught (law CB1 fails as expected)"; fi
	sed 's/rt->ac_c_l = CRUMPBIT_CODE_MID;/rt->ac_c_l = 0;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb2/CrumpBitEffect.host.c
	@grep -q 'rt->ac_c_l = 0;' build/break_cb2/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb2 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break2 -lm
	@if ./build/crumpbit_break2 >/dev/null 2>&1; then \
	  echo "crumpbit_break2: FAILED (AC-seed break not caught)"; exit 1; \
	else echo "crumpbit_break2: caught (law CB4/CB5 fails as expected)"; fi
	mkdir -p build/break_cb3 build/break_cb4
	sed 's/((t == CRUMPBIT_TONE_FLAT) ? 0.0f : -1.0f)/((t == CRUMPBIT_TONE_FLAT) ? 1.0f : -1.0f)/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb3/CrumpBitEffect.host.c
	@grep -q '(t == CRUMPBIT_TONE_FLAT) ? 1.0f' \
	  build/break_cb3/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb3 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break3 -lm
	@if ./build/crumpbit_break3 >/dev/null 2>&1; then \
	  echo "crumpbit_break3: FAILED (flat-tone break not caught)"; exit 1; \
	else echo "crumpbit_break3: caught (law CB4 fails as expected)"; fi
	sed 's/t->delay = (float)(len - CRUMPBIT_LOOP_GUARD);/(void)0;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb4/CrumpBitEffect.host.c
	@grep -q '(void)0;' build/break_cb4/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb4 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break4 -lm
	@if ./build/crumpbit_break4 >/dev/null 2>&1; then \
	  echo "crumpbit_break4: FAILED (seat delay-clamp break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break4: caught (law CB11 seat fails as expected)"; fi
	mkdir -p build/break_cb5
	sed 's/    count += (table\[count\] <= max_samples) ? 1u : 0u;/    (void)0;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb5/CrumpBitEffect.host.c
	@grep -q '    (void)0;' build/break_cb5/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb5 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break5 -lm
	@if ./build/crumpbit_break5 >/dev/null 2>&1; then \
	  echo "crumpbit_break5: FAILED (Rate-limit probe break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break5: caught (law CB6 fails as expected)"; fi
	mkdir -p build/break_cb6 build/break_cb7 build/break_cb8 build/break_cb9
	sed 's/left\[n\] = crumpBit_mixFrame(hl, mid_k \* (e + o) + side_k \* (e - o),/left[n] = mid_k * (e + o) + crumpBit_mixFrame(hl, side_k * (e - o),/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb6/CrumpBitEffect.host.c
	@grep -q 'left\[n\] = mid_k \* (e + o) + crumpBit_mixFrame' \
	  build/break_cb6/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb6 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break6 -lm
	@if ./build/crumpbit_break6 >/dev/null 2>&1; then \
	  echo "crumpbit_break6: FAILED (wet-around-mix break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break6: caught (law CB10 fails as expected)"; fi
	sed 's/k.rec_w = frozen ? k.dline : b->base;/k.rec_w = b->base;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb7/CrumpBitEffect.host.c
	@grep -q 'k.rec_w = b->base;' build/break_cb7/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb7 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break7 -lm
	@if ./build/crumpbit_break7 >/dev/null 2>&1; then \
	  echo "crumpbit_break7: FAILED (freeze break not caught)"; exit 1; \
	else echo "crumpbit_break7: caught (law CB14 fails as expected)"; fi
	sed 's/((1.0f - crumpBit_ratioOf(semis) \*/((-1.0f + crumpBit_ratioOf(semis) */' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb8/CrumpBitEffect.host.c
	@grep -q '((-1.0f + crumpBit_ratioOf(semis) \*' \
	  build/break_cb8/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb8 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break8 -lm
	@if ./build/crumpbit_break8 >/dev/null 2>&1; then \
	  echo "crumpbit_break8: FAILED (pitch direction break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break8: caught (law CB13 fails as expected)"; fi
	sed 's/        CRUMPBIT_PARAM_AUX, EFFECT_LANE_NONE },/        CRUMPBIT_PARAM_GRAIN_ST2, EFFECT_LANE_NONE },/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb9/CrumpBitEffect.host.c
	@grep -q 'CRUMPBIT_PARAM_GRAIN_ST2, EFFECT_LANE_NONE },' \
	  build/break_cb9/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb9 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break9 -lm
	@if ./build/crumpbit_break9 >/dev/null 2>&1; then \
	  echo "crumpbit_break9: FAILED (lane-map break not caught)"; exit 1; \
	else echo "crumpbit_break9: caught (law CB9 fails as expected)"; fi
	mkdir -p build/break_cb10 build/break_cb11 build/break_cb12
	sed 's/        s->out_a -= CRUMPBIT_GRAIN_FADE_K;/        s->out_a -= 2.0f * CRUMPBIT_GRAIN_FADE_K;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb10/CrumpBitEffect.host.c
	@grep -q 's->out_a -= 2.0f \* CRUMPBIT_GRAIN_FADE_K;' \
	  build/break_cb10/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb10 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break10 -lm
	@if ./build/crumpbit_break10 >/dev/null 2>&1; then \
	  echo "crumpbit_break10: FAILED (grain fade break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break10: caught (law CB14 fails as expected)"; fi
	sed 's/crumpBit_filterCoeffs(crumpBit_filterG\[fl\], r, &a1l/crumpBit_filterCoeffs(crumpBit_filterG[fr], r, \&a1l/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb11/CrumpBitEffect.host.c
	@grep -q 'crumpBit_filterG\[fr\], r, &a1l' \
	  build/break_cb11/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb11 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break11 -lm
	@if ./build/crumpbit_break11 >/dev/null 2>&1; then \
	  echo "crumpbit_break11: FAILED (bal side break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break11: caught (law CB16 fails as expected)"; fi
	sed 's/        span = (span > s_max) ? s_max : span;/        (void)s_max;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb12/CrumpBitEffect.host.c
	@grep -q '        (void)s_max;' build/break_cb12/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb12 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break12 -lm
	@if ./build/crumpbit_break12 >/dev/null 2>&1; then \
	  echo "crumpbit_break12: FAILED (overwrite clamp break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break12: caught (law CB14 fails as expected)"; fi
	mkdir -p build/break_cb13 build/break_cb14 build/break_cb15
	sed 's/        crumpBit_dataLines\[c\] = (uint8_t)((c \& keep) ^ inv);/        crumpBit_dataLines[c] = (uint8_t)((c \& keep) | inv);/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb13/CrumpBitEffect.host.c
	@grep -q '(uint8_t)((c & keep) | inv);' \
	  build/break_cb13/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb13 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break13 -lm
	@if ./build/crumpbit_break13 >/dev/null 2>&1; then \
	  echo "crumpbit_break13: FAILED (data-line table break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break13: caught (law CB17 fails as expected)"; fi
	sed 's/    s.fb = crumpBit_grainFeedbackGain(rt->feedback_raw);/    s.fb = crumpBit_feedbackGain(rt->feedback_raw);/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb14/CrumpBitEffect.host.c
	@grep -q '    s.fb = crumpBit_feedbackGain(rt->feedback_raw);' \
	  build/break_cb14/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb14 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break14 -lm
	@if ./build/crumpbit_break14 >/dev/null 2>&1; then \
	  echo "crumpbit_break14: FAILED (grn echo curve break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break14: caught (law CB18 fails as expected)"; fi
	# S094 P2 AS-13: the one SVF keeps its state across a sub-type switch; a
	# switch that clears it must fail CB19 (c). (Was the S091 P5 F1
	# one-pole hand-over break; that code is gone.)
	sed 's/^    crumpBit_bytePosition(rt, &pos, &written);$$/    crumpBit_bytePosition(rt, \&pos, \&written); rt->svf_l1 = 0.0f;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb15/CrumpBitEffect.host.c
	@grep -q '&written); rt->svf_l1 = 0.0f;' \
	  build/break_cb15/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb15 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break15 -lm
	@if ./build/crumpbit_break15 >/dev/null 2>&1; then \
	  echo "crumpbit_break15: FAILED (filter state on a switch not caught)"; \
	  exit 1; \
	else echo "crumpbit_break15: caught (law CB19 fails as expected)"; fi
	mkdir -p build/break_cb16 build/break_cb17 build/break_cb18
	sed 's/~(CRUMPBIT_GRAIN_MIN_PERIOD - 1u)) - ev;/0xFFFFFFFFu) - ev;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb16/CrumpBitEffect.host.c
	@grep -q '0xFFFFFFFFu) - ev;' \
	  build/break_cb16/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb16 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break16 -lm
	@if ./build/crumpbit_break16 >/dev/null 2>&1; then \
	  echo "crumpbit_break16: FAILED (grain block-end break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break16: caught (law CB14 fails as expected)"; fi
	# break_cb17 (the S091 P5 one-pole's `bal` side) went with the one-pole in
	# S094 P2 AS-13; the SVF's `bal` side break above covers every sub-type.
	sed 's/        age_a = g->age_a;/        (void)0;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb18/CrumpBitEffect.host.c
	@grep -q '        (void)0;' \
	  build/break_cb18/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb18 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break18 -lm
	@if ./build/crumpbit_break18 >/dev/null 2>&1; then \
	  echo "crumpbit_break18: FAILED (dropped-trigger age break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break18: caught (law CB14 fails as expected)"; fi
	mkdir -p build/break_cb19 build/break_cb20
	sed 's/#define CRUMPBIT_PITCH_WIN_GLIDE      0.03563f/#define CRUMPBIT_PITCH_WIN_GLIDE      1.0f/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb19/CrumpBitEffect.host.c
	@grep -q 'CRUMPBIT_PITCH_WIN_GLIDE      1.0f' \
	  build/break_cb19/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb19 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break19 -lm
	@if ./build/crumpbit_break19 >/dev/null 2>&1; then \
	  echo "crumpbit_break19: FAILED (pit window glide break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break19: caught (law CB21 fails as expected)"; fi
	sed 's/        q = (q > 32767) ? 32767 : q;/        (void)0;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb20/CrumpBitEffect.host.c
	@grep -q '        (void)0;' \
	  build/break_cb20/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb20 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break20 -lm
	@if ./build/crumpbit_break20 >/dev/null 2>&1; then \
	  echo "crumpbit_break20: FAILED (grn step guard break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break20: caught (law CB20 fails as expected)"; fi
	mkdir -p build/break_cb21
	sed 's/midiPitch_detune(rt->pit_fine)) \//1.0f) \//' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb21/CrumpBitEffect.host.c
	@grep -q '1.0f) /' build/break_cb21/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb21 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break21 -lm
	@if ./build/crumpbit_break21 >/dev/null 2>&1; then \
	  echo "crumpbit_break21: FAILED (pit fine break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break21: caught (law CB22 fails as expected)"; fi
	mkdir -p build/break_cb22
	sed 's/) < m)/) <= m)/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb22/CrumpBitEffect.host.c
	@test "$$(grep -c ') <= m)' build/break_cb22/CrumpBitEffect.host.c)" = 2
	$(HOSTCC) -Ibuild/break_cb22 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break22 -lm
	@if ./build/crumpbit_break22 >/dev/null 2>&1; then \
	  echo "crumpbit_break22: FAILED (dly plateau limit break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break22: caught (law CB1 fails as expected)"; fi
	mkdir -p build/break_cb23 build/break_cb24 build/break_cb25
	sed 's/k\.tap_inc = ((float)on - s\.tap_g) \* b->per_frame;/k.tap_inc = 0.0f;/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb23/CrumpBitEffect.host.c
	@grep -q 'k.tap_inc = 0.0f;' build/break_cb23/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb23 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break23 -lm
	@if ./build/crumpbit_break23 >/dev/null 2>&1; then \
	  echo "crumpbit_break23: FAILED (grn tap fade break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break23: caught (law CB23 fails as expected)"; fi
	sed 's/d = crumpBit_lowRowSamples(q, row);/d = crumpBit_lowRowSamples(q, 0u);/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb24/CrumpBitEffect.host.c
	@grep -q 'crumpBit_lowRowSamples(q, 0u);' \
	  build/break_cb24/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb24 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break24 -lm
	@if ./build/crumpbit_break24 >/dev/null 2>&1; then \
	  echo "crumpbit_break24: FAILED (grn low rows break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break24: caught (law CB23 fails as expected)"; fi
	sed -e '/S091 P6: the tap restarts silent/{n;s/g->tap_on = 0u;/(void)0;/;}' \
	  -e 's/(!g->tap_on || g->tap_d > len - 2u)/(!g->tap_on)/' \
	  $(GEN)/CrumpBitEffect.host.c > build/break_cb25/CrumpBitEffect.host.c
	@test "$$(grep -c 'g->tap_on = 0u;' build/break_cb25/CrumpBitEffect.host.c)" = 0
	@grep -q '(!g->tap_on) ?' build/break_cb25/CrumpBitEffect.host.c
	$(HOSTCC) -Ibuild/break_cb25 $(HOSTFLAGS) modules/crumpbit.c \
	  -o build/crumpbit_break25 -lm
	@if ./build/crumpbit_break25 >/dev/null 2>&1; then \
	  echo "crumpbit_break25: FAILED (grn reseat tap break not caught)"; \
	  exit 1; \
	else echo "crumpbit_break25: caught (law CB23 fails as expected)"; fi

# S091 P2: the committed CrumpBit tables must equal the generator's output.
crumpbit_tables:
	cd $(ROOT) && python3 tools/plots/gen_crumpbit_tables.py --check

# S091 ARM gate (needs `make all` at the repository root first):
#   - each sub-engine's frame loop (stages 1-3, one symbol each,
#     CRUMPBIT_NOINLINE) at or below its measured longest path, no VDIV
#     (S091 P5 limits, measured on the implemented tree): `dly` 109 (S091
#     P6; P5 111) and `cmb` 109 (engine A with the Q14 read; P4 124), `pit` 106 (drop-sample
#     heads; P4 135), `grn` 114 (two spans around the block's one trigger or
#     steal; no window lower clamp, plain echo; P4 136; S091 P6 the tap
#     gain multiply in place of the gate mask, P5 116; --cond-heads
#     --in-range: its cold blocks close backward branches into the body,
#     which are not frame loops), `rvb` 131 (low-pass damping; P4 145);
#   - crumpBit_process(): the stage-4 output-filter loops, the SVF 31 (S091
#     P2; loop 1) and the one-pole 16 (S091 P5 F1; --rank 2);
#   - the table-limit search crumpBit_tableLimit() at or below 63 (S091
#     P3: the S091 P2 crumpBit_rateLimit() search generalised to every
#     sub-type's table and kept out of line; eight probes, run once per
#     block by effects_service() through effective_max), and (S091 P6)
#     `dly`'s curve-limit search crumpBit_delayLimit() at or below 152 on
#     its longest per-block path (loop-free: eight probes of the curve at
#     the tempo, unrolled; it replaced the Sync search
#     crumpBit_divisionFor(), 117, and the `dly` use of the table search).
crumpbit_elf_check:
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_runDelay --max 109
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_runComb --max 109
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_runPitch --max 106
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_runGrain --cond-heads --in-range --top 2 --max 114
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_runReverb --max 131
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_process --top 2 --max 31
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_process --top 2 --rank 2 --max 16
	python3 elf_blockpath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_delayLimit --max 152
	python3 elf_looppath.py --elf $(ROOT)/build/lxr02.elf \
	  --sym crumpBit_tableLimit --straight --max 63

# S091 P5: the whole CrumpBit Effect at or below 170 instructions per frame
# in every sub-type, worst case (the user's cap): engine loop + filter loop
# + (engine per block + crumpBit_process() per block on that filter's
# branch + the manager's clamps, `dly`'s with its curve-limit search) / 32
# (crumpbit_cpu.py; needs `make all` at the repository root first).
# S094 P2 AS-13: `grn`/`rvb` run the resonant SVF again (the S091 P5 one-pole
# is gone): `grn` measured 180.8 and `rvb` 179.4 per frame (were 165.6 /
# 163.9); `dly`/`cmb`/`pit` 1 lower. The cap moves from S091 P5's 170 to 181,
# inside the Effect's cycle share (16,634 per block,
# S094_P2_ALKALINE_SAVINGS.md §21, §23).
# S095 P1 (S095_P1_IMPLEMENTATION.md §S18): steady cap 184 (the prefix,
# seat fast path and LTO re-layout: `grn` 181.5 -> 183.7 with the fixed
# jump-table tool), and --feed-cap 204: each sub-type plus the type-change
# feed (sk_feedMix) or the growth wait after it, whichever is dearer. The
# feed fits the Effect's own share; nothing is taken from Advanced.
# S095 P1 (§S18): the Space types' host laws (modules/space.c) on the real
# DSP (SpaceEffect.c with the kit and CrumpBit's `dly` curve), after the
# crumpbit target's extractions.
space: crumpbit
	$(EX) --src $(ROOT)/Core/DSP/Effects/EffectsManager.h \
	  --macro EFFECT_TYPE_DELAY --macro EFFECT_TYPE_REVERB \
	  --macro EFFECT_TYPE_ECHO --out $(GEN)/sp_types.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/Space/SpaceParameters.h \
	  --typedef space_delay_param_t --typedef space_reverb_param_t \
	  --typedef space_echo_param_t \
	  --macro SPACE_FREEZE_SHIMMER --macro SPACE_FREEZE_OFF \
	  --macro SPACE_FREEZE_STOPS --macro SPACE_ROUTING_STOPS \
	  --macro SPACE_ROUTING_E2R \
	  --macro SPACE_ROUTING_R2E --macro SPACE_ROUTING_LOOP \
	  --macro SPACE_INTERVAL_ROW_MIN --macro SPACE_INTERVAL_ROW_MAX \
	  --out $(GEN)/sp_params.c
	$(EX) --src $(ROOT)/Core/DSP/Effects/Space/SpaceEffect.h --body \
	  --out $(GEN)/SpaceEffect.host.h
	$(EX) --src $(ROOT)/Core/DSP/Effects/Space/SpaceEffect.c --body \
	  --out $(GEN)/SpaceEffect.host.c
	$(HOSTCC) $(HOSTFLAGS) modules/space.c -o build/space -lm
	./build/space
	@# S096 P2 F1: the stereo linear read without its fraction (back to a
	@# frame-stepped read) must fail SP11 (S100 P2: the mono read is gone).
	mkdir -p build/break_sp_lin2
	sed 's/\*l = al + f \* /*l = al + 0.0f * /' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_lin2/SpaceEffect.host.c
	@grep -q '\*l = al + 0.0f \* ' build/break_sp_lin2/SpaceEffect.host.c || \
	  { echo "space_break_lin2: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_lin2 $(HOSTFLAGS) modules/space.c -o build/space_break_lin2 -lm
	@if ./build/space_break_lin2 >/dev/null 2>&1; then \
	  echo "space_break_lin2: FAILED (a frame-stepped Delay head not caught)"; exit 1; \
	else echo "space_break_lin2: caught (law SP11 fails as expected)"; fi
	@# S100 P2: a side scaled by the coefficient instead of allpassed
	@# (frequency-independent, so not unity: the loop loses where `spr`
	@# sets the heads apart) must fail SP12d; a loop without its band-pass
	@# (the head straight into the clip) must fail SP13a (the DC latch);
	@# the mid halved must fail SP12c (mono level).
	mkdir -p build/break_sp_xfb build/break_sp_band build/break_sp_mono
	sed 's/const float sp = kx \* sd + xs;/const float sp = kx * sd + 0.0f * xs;/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_xfb/SpaceEffect.host.c
	@grep -q 'const float sp = kx \* sd + 0.0f \* xs;' build/break_sp_xfb/SpaceEffect.host.c || \
	  { echo "space_break_xfb: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_xfb $(HOSTFLAGS) modules/space.c -o build/space_break_xfb -lm
	@if ./build/space_break_xfb >/dev/null 2>&1; then \
	  echo "space_break_xfb: FAILED (a non-allpass side not caught)"; exit 1; \
	else echo "space_break_xfb: caught (law SP12 fails as expected)"; fi
	sed 's/const float mid = kc \* (yl + yr);/const float mid = 0.5f * kc * (yl + yr);/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_mono/SpaceEffect.host.c
	@grep -q 'const float mid = 0.5f \* kc \* (yl + yr);' build/break_sp_mono/SpaceEffect.host.c || \
	  { echo "space_break_mono: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_mono $(HOSTFLAGS) modules/space.c -o build/space_break_mono -lm
	@if ./build/space_break_mono >/dev/null 2>&1; then \
	  echo "space_break_mono: FAILED (a lost mid not caught)"; exit 1; \
	else echo "space_break_mono: caught (law SP12 fails as expected)"; fi
	sed 's/y = space_clip1(v1 \* drive);/y = space_clip1(c->play * (1.0f + 0.0f * v1));/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_band/SpaceEffect.host.c
	@grep -q 'c->play \* (1.0f + 0.0f \* v1)' build/break_sp_band/SpaceEffect.host.c || \
	  { echo "space_break_band: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_band $(HOSTFLAGS) modules/space.c -o build/space_break_band -lm
	@if ./build/space_break_band >/dev/null 2>&1; then \
	  echo "space_break_band: FAILED (a loop without its band-pass not caught)"; exit 1; \
	else echo "space_break_band: caught (law SP13 fails as expected)"; fi
	@# S100 P2: each new law must fail on the old or broken law.
	mkdir -p build/break_sp_hold build/break_sp_deg build/break_sp_wow \
	  build/break_sp_str build/break_sp_dark
	sed 's/SPACE_HOLD_RATE \* x \* x/0.0f * x * x/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_hold/SpaceEffect.host.c
	@grep -q '0.0f \* x \* x' build/break_sp_hold/SpaceEffect.host.c || \
	  { echo "space_break_hold: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_hold $(HOSTFLAGS) modules/space.c -o build/space_break_hold -lm
	@if ./build/space_break_hold >/dev/null 2>&1; then \
	  echo "space_break_hold: FAILED (the held loop's growth removed (unity at every row) not caught)"; exit 1; \
	else echo "space_break_hold: caught (law SP8 fails as expected)"; fi
	sed 's/k->makeup = space_degRms(k->dg) \/ space_degRms(1.0f);/k->makeup = 1.0f \/ k->dg;/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_deg/SpaceEffect.host.c
	@grep -q 'k->makeup = 1.0f / k->dg;' build/break_sp_deg/SpaceEffect.host.c || \
	  { echo "space_break_deg: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_deg $(HOSTFLAGS) modules/space.c -o build/space_break_deg -lm
	@if ./build/space_break_deg >/dev/null 2>&1; then \
	  echo "space_break_deg: FAILED (the makeup back to 1 / drive (not equal amplitude) not caught)"; exit 1; \
	else echo "space_break_deg: caught (law SP14 fails as expected)"; fi
	sed 's/(c ? -s : s) \* v1;/(c ? -s : s) * v1 * 0.3f;/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_wow/SpaceEffect.host.c
	@grep -q '(c ? -s : s) \* v1 \* 0.3f;' build/break_sp_wow/SpaceEffect.host.c || \
	  { echo "space_break_wow: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_wow $(HOSTFLAGS) modules/space.c -o build/space_break_wow -lm
	@if ./build/space_break_wow >/dev/null 2>&1; then \
	  echo "space_break_wow: FAILED (the wow swing at 0.3 of its depth (as the glide had filtered it) not caught)"; exit 1; \
	else echo "space_break_wow: caught (law SP15 fails as expected)"; fi
	sed 's/? 0.0f : (str - 63.0f) \* (1.0f \/ 64.0f);/? 0.0f : 0.0f * str;/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_str/SpaceEffect.host.c
	@grep -q '? 0.0f : 0.0f \* str;' build/break_sp_str/SpaceEffect.host.c || \
	  { echo "space_break_str: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_str $(HOSTFLAGS) modules/space.c -o build/space_break_str -lm
	@if ./build/space_break_str >/dev/null 2>&1; then \
	  echo "space_break_str: FAILED (the Delay's taps silent not caught)"; exit 1; \
	else echo "space_break_str: caught (law SP16 fails as expected)"; fi
	sed 's/#define SPACE_SPR_DARK       0.3f/#define SPACE_SPR_DARK       0.0f/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_dark/SpaceEffect.host.c
	@grep -q '#define SPACE_SPR_DARK       0.0f' build/break_sp_dark/SpaceEffect.host.c || \
	  { echo "space_break_dark: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_dark $(HOSTFLAGS) modules/space.c -o build/space_break_dark -lm
	@if ./build/space_break_dark >/dev/null 2>&1; then \
	  echo "space_break_dark: FAILED (no `spr` darkening not caught)"; exit 1; \
	else echo "space_break_dark: caught (law SP17 fails as expected)"; fi
	@# S100 P2 (after the first build): the hold crossfade (undone: one
	@# block and no per-frame ramps, the first build's step), the width
	@# curve and the ducking depth each fail their law when undone.
	mkdir -p build/break_sp_holdxf build/break_sp_wid build/break_sp_dck
	sed 's/#define SPACE_HOLD_XF        69u/#define SPACE_HOLD_XF        1u/; s/            fbk += dfbk;/            fbk += 0.0f * dfbk;/; s/            ing += ding;/            ing += 0.0f * ding;/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_holdxf/SpaceEffect.host.c
	@grep -q '#define SPACE_HOLD_XF        1u' build/break_sp_holdxf/SpaceEffect.host.c || \
	  { echo "space_break_holdxf: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_holdxf $(HOSTFLAGS) modules/space.c -o build/space_break_holdxf -lm
	@if ./build/space_break_holdxf >/dev/null 2>&1; then \
	  echo "space_break_holdxf: FAILED (hold switched in one step, the first build, not caught)"; exit 1; \
	else echo "space_break_holdxf: caught (law SP18 fails as expected)"; fi
	sed 's/exp2f(5.9378f \* (1.0f - (1.0f - w) \* (1.0f - w))));/exp2f(5.9378f * w));/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_wid/SpaceEffect.host.c
	@grep -q 'exp2f(5.9378f \* w));' build/break_sp_wid/SpaceEffect.host.c || \
	  { echo "space_break_wid: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_wid $(HOSTFLAGS) modules/space.c -o build/space_break_wid -lm
	@if ./build/space_break_wid >/dev/null 2>&1; then \
	  echo "space_break_wid: FAILED (the earlier width curve (fast at the top) not caught)"; exit 1; \
	else echo "space_break_wid: caught (law SP19 fails as expected)"; fi
	sed 's/case SPACE_LAW_DCK: k->dck = 2.0f \* g; break;/case SPACE_LAW_DCK: k->dck = g; break;/' \
	  $(GEN)/SpaceEffect.host.c > build/break_sp_dck/SpaceEffect.host.c
	@grep -q 'case SPACE_LAW_DCK: k->dck = g; break;' build/break_sp_dck/SpaceEffect.host.c || \
	  { echo "space_break_dck: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_sp_dck $(HOSTFLAGS) modules/space.c -o build/space_break_dck -lm
	@if ./build/space_break_dck >/dev/null 2>&1; then \
	  echo "space_break_dck: FAILED (the earlier ducking depth not caught)"; exit 1; \
	else echo "space_break_dck: caught (law SP20 fails as expected)"; fi

# S107 P3: the `-init-` Instrument source and the Load browser's `-init-`
# row, laws LI-* in modules/library_init.c. The firmware text under test is
# extracted whole: the HCNAMES source macros (filesystem.h), the row-class
# macros, the validator, parser, resolver and line formatter (filesystem.c),
# and the browser row-count rule (menu.c). Breaks: the parser without its
# `i` branch (LI-TOK must fail); the resolver without INSTRUMENT_INIT in its
# terminal list (LI-RES must fail).
LI_FS := $(ROOT)/Core/Hardware/SD/filesystem
library_init: | $(GEN)
	$(EX) --src $(LI_FS).h \
	  --macro FS_RESIDENT_SOURCE_INHERIT --macro FS_RESIDENT_SOURCE_UNKNOWN \
	  --macro FS_RESIDENT_SOURCE_INSTRUMENT_DIRECT \
	  --macro FS_RESIDENT_SOURCE_PATTERN_AUTOSAVE \
	  --macro FS_RESIDENT_SOURCE_BANK_CHILD_BASE \
	  --macro FS_RESIDENT_SOURCE_BANK_CHILD_END \
	  --macro FS_RESIDENT_SOURCE_EMPTY \
	  --macro FS_RESIDENT_SOURCE_REFRESHED_FLAG \
	  --macro FS_RESIDENT_SOURCE_DIRTY_FLAG \
	  --macro FS_RESIDENT_SOURCE_VALUE_MASK \
	  --macro FS_RESIDENT_SOURCE_INSTRUMENT_INIT \
	  --macro FS_INSTRUMENT_INIT_NAME --out $(GEN)/li_fsh.h
	$(EX) --src $(LI_FS).c \
	  --macro FS_RESIDENT_NAMES_INSTRUMENT_BASE \
	  --macro FS_RESIDENT_NAMES_PATTERN_BASE \
	  --macro FS_RESIDENT_NAMES_EFFECT_BASE --macro FS_RESIDENT_NAMES_KIT_BASE \
	  --macro FS_RESIDENT_NAMES_ROW_COUNT \
	  --macro FS_RESIDENT_SOURCE_DIRECT_SLOT_LIMIT \
	  --func filesystem_residentRowIsPattern \
	  --func filesystem_residentRowIsEffect \
	  --func filesystem_residentInstrumentRow \
	  --func filesystem_residentSourceValid --func filesystem_residentSource \
	  --func filesystem_resolveResidentSource \
	  --func filesystem_parseResidentSourceToken \
	  --func filesystem_residentNameIsBlank \
	  --func filesystem_appendInstrumentTypeField \
	  --func filesystem_formatResidentNameLine --out $(GEN)/li_fs.c
	$(EX) --src $(ROOT)/Core/Menu/menu.c --func menu_instrumentRowCount \
	  --out $(GEN)/li_menu.c
	$(HOSTCC) $(HOSTFLAGS) modules/library_init.c -o build/library_init
	./build/library_init
	mkdir -p build/break_li_tok build/break_li_res
	cp $(GEN)/li_fsh.h $(GEN)/li_menu.c build/break_li_tok/
	cp $(GEN)/li_fsh.h $(GEN)/li_menu.c build/break_li_res/
	sed 's/strcmp(token, "i") == 0/0/' $(GEN)/li_fs.c \
	  > build/break_li_tok/li_fs.c
	@! grep -q 'strcmp(token, "i") == 0' build/break_li_tok/li_fs.c || \
	  { echo "library_init_break_tok: sed did not apply"; exit 1; }
	$(HOSTCC) -Ibuild/break_li_tok $(HOSTFLAGS) modules/library_init.c \
	  -o build/library_init_break_tok
	@if ./build/library_init_break_tok >/dev/null 2>&1; then \
	  echo "library_init_break_tok: FAILED (the i token not caught)"; exit 1; \
	else echo "library_init_break_tok: caught (LI-TOK fails as expected)"; fi
	sed '/^uint16_t filesystem_resolveResidentSource/,/^}/s/source == FS_RESIDENT_SOURCE_INSTRUMENT_INIT ||//' \
	  $(GEN)/li_fs.c > build/break_li_res/li_fs.c
	@cmp -s $(GEN)/li_fs.c build/break_li_res/li_fs.c && \
	  { echo "library_init_break_res: sed did not apply"; exit 1; } || true
	$(HOSTCC) -Ibuild/break_li_res $(HOSTFLAGS) modules/library_init.c \
	  -o build/library_init_break_res
	@if ./build/library_init_break_res >/dev/null 2>&1; then \
	  echo "library_init_break_res: FAILED (the i resolution not caught)"; exit 1; \
	else echo "library_init_break_res: caught (LI-RES fails as expected)"; fi

# S095 P1 (§S18): the Space types' instructions per frame (space_cpu.py).
space_cpu_check:
	python3 space_cpu.py --elf $(ROOT)/build/lxr02.elf

crumpbit_cpu_check:
	python3 crumpbit_cpu.py --elf $(ROOT)/build/lxr02.elf --cap 184 --feed-cap 204

# ---------------------------------------------------------------------------
# S094 P4: dump the shipped pwm and stock waves for the PWM investigation.
#
# What:       builds modules/pwm_dump.c on the real Oscillator.c (host build)
#             and the real stock tables (extracted from wavetable.c, const
#             removed), runs it, and writes build/pwm_dump.csv for
#             tools/plots/plot_s094p4_pwm.py. Not part of `all`: it checks
#             nothing.
# Accessors:  make -C tools/dsp_test pwm_dump.
pwm_dump: $(GEN)/Oscillator.host.h $(GEN)/Oscillator.host.c \
	$(GEN)/oscPwmTables.host.h $(GEN)/oscPwmTables.host.c \
	$(GEN)/oscPwmWarp.host.h | $(GEN)
	for t in sine_table sawTable triTable recTable; do \
	  src=$(STOCK_FULL); [ $$t = sine_table ] && src=$(ROOT)/Core/DSPAudio/wavetable.c; \
	  $(EX) --src $$src --object $$t --out $(GEN)/pd_$$t.raw.c && \
	  sed "s/const int16_t $$t/int16_t $$t/" $(GEN)/pd_$$t.raw.c > $(GEN)/pd_$$t.c || exit 1; \
	done
	$(EX) --src $(ROOT)/Core/DSP/Instruments/Alkaline/AlkalineSquareTable.c --body \
	  --out $(GEN)/AlkalineSquareTable.host.c
	$(HOSTCC) $(HOSTFLAGS) $(OSC_HOST_INC) modules/pwm_dump.c $(CAT_HOST_SRC) \
	  -o build/pwm_dump -lm
	./build/pwm_dump > build/pwm_dump.csv
