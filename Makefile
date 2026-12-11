# Makefile — LXR-02 firmware
# STM32F765, bare-metal, arm-none-eabi-gcc

TARGET  = lxr02
BUILD   = build
PREFIX  = arm-none-eabi-
CC      = $(PREFIX)gcc
CP      = $(PREFIX)objcopy
SZ      = $(PREFIX)size

MCU     = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard

CFLAGS  = $(MCU) -O2 -flto -Wall -Wextra -std=gnu11 \
          -fdata-sections -ffunction-sections \
          -MMD -MP \
          -I. \
          -ICore \
          -ICore/Hardware \
          -ICore/Hardware/frontPanel \
          -ICore/Hardware/frontPanel/IO \
          -ICore/Hardware/SD \
          -ICore/Hardware/SD/SPI \
          -ICore/Hardware/SD/asyncfatfs \
          -ICore/Hardware/USB/OTG_Driver/inc \
          -ICore/Hardware/USB/Device_Library/inc \
          -ICore/Hardware/USB/App \
          -ICore/Hardware/USB/OTG_Driver/src \
          -ICore/Menu \
          -ICore/Menu/CopyClear \
          -ICore/Bank \
          -ICore/Bank/Scene/Preset \
          -ICore/MIDI \
          -ICore/DSPAudio \
          -ICore/DSP/Instruments \
          -ICore/DSP/Instruments/Drum \
          -ICore/DSP/Instruments/Snare \
          -ICore/DSP/Instruments/Cymbal \
          -ICore/DSP/Instruments/HiHat \
          -ICore/DSP/Instruments/Alkaline \
          -ICore/DSP/Instruments/Colloid \
          -ICore/DSP/Instruments/Tetrakt \
          -ICore/DSP/Instruments/Katran \
          -ICore/DSP/Instruments/Chorus \
          -ICore/DSP/Effects \
          -ICore/DSP/Effects/CrumpBit \
          -ICore/DSP/Effects/Space \
          -ICore/Bank/Scene \
          -ICore/Bank/Scene/Pattern \
          -ICore/Sequencer \
          -ICore/SampleRom \
          -ICore/compat

ASFLAGS = $(MCU) -Wall -fdata-sections -ffunction-sections

LDFLAGS = $(MCU) \
          -specs=nano.specs -specs=nosys.specs \
          -TSTM32F765VIHx_FLASH.ld \
          -Wl,-Map=$(BUILD)/$(TARGET).map,--cref \
          -Wl,--gc-sections \
          -O2 -flto -lc -lm

SRCS = \
  main.c \
  Core/Hardware/AudioCodecManager.c \
  Core/Hardware/memtest.c \
  Core/Hardware/flashImage.c \
  Core/Hardware/triggerJacks.c \
  Core/Hardware/clocks.c \
  Core/Hardware/timebase.c \
  Core/Hardware/frontPanel/buttonHandler.c \
  Core/Hardware/frontPanel/lcd.c \
  Core/Hardware/frontPanel/ledHandler.c \
  Core/Hardware/frontPanel/IO/adcPots.c \
  Core/Hardware/frontPanel/IO/din.c \
  Core/Hardware/frontPanel/IO/dout.c \
  Core/Hardware/frontPanel/IO/encoder.c \
  Core/Hardware/frontPanel/IO/endlessPots.c \
  Core/Hardware/SD/SPI/spi_sd.c \
  Core/Hardware/SD/SPI/sd_routines.c \
  Core/Hardware/SD/asyncfatfs/asyncfatfs.c \
  Core/Hardware/SD/asyncfatfs/fat_standard.c \
  Core/Hardware/SD/asyncfatfs/sdcard_lxr02.c \
  Core/Hardware/SD/filesystem.c \
  Core/Hardware/SD/storageTypes.c \
  Core/Hardware/USB/OTG_Driver/src/usb_core.c \
  Core/Hardware/USB/OTG_Driver/src/usb_dcd.c \
  Core/Hardware/USB/OTG_Driver/src/usb_dcd_int.c \
  Core/Hardware/USB/Device_Library/src/usbd_core.c \
  Core/Hardware/USB/Device_Library/src/usbd_ioreq.c \
  Core/Hardware/USB/Device_Library/src/usbd_req.c \
  Core/Hardware/USB/App/usb_bsp.c \
  Core/Hardware/USB/App/usb_it.c \
  Core/Hardware/USB/App/usb_manager.c \
  Core/Hardware/USB/App/usb_midi_core.c \
  Core/Hardware/USB/App/usbd_desc.c \
  Core/Hardware/USB/App/usbd_usr.c \
  Core/Menu/menu.c \
  Core/Menu/menuEffects.c \
  Core/Menu/MenuLabels.c \
  Core/Sequencer/StepScale.c \
  Core/Menu/Cc2Text.c \
  Core/Menu/CopyClear/copyClearSession.c \
  Core/Menu/CopyClear/copyOps.c \
  Core/Menu/CopyClear/clearOps.c \
  Core/Menu/CopyClear/copyClearService.c \
  Core/Menu/screensaver.c \
  Core/Menu/SplashAnimation.c \
  Core/Bank/Scene/Preset/presetManager.c \
  Core/Bank/Scene/Preset/presetMorphEngine.c \
  Core/Bank/Scene/Preset/ParameterArray.c \
  Core/Bank/BankData.c \
  Core/Bank/Scene/SceneData.c \
  Core/Bank/Scene/Autosave.c \
  Core/Bank/Scene/AutosaveTrace.c \
  Core/Bank/Scene/Pattern/PatternTrace.c \
  Core/Bank/Scene/SceneModTargets.c \
  Core/DSP/Instruments/InstrumentManager.c \
  Core/DSP/Instruments/Drum/DrumParameters.c \
  Core/DSP/Instruments/Snare/SnareParameters.c \
  Core/DSP/Instruments/Cymbal/CymbalParameters.c \
  Core/DSP/Instruments/HiHat/HiHatParameters.c \
  Core/DSP/Instruments/Alkaline/AlkalineParameters.c \
  Core/DSP/Instruments/Colloid/ColloidParameters.c \
  Core/DSP/Instruments/Tetrakt/TetraktParameters.c \
  Core/DSP/Instruments/Katran/KatranParameters.c \
  Core/DSP/Effects/FxBuffer.c \
  Core/DSP/Effects/EffectsManager.c \
  Core/DSP/Effects/CrumpBit/CrumpBitParameters.c \
  Core/DSP/Effects/CrumpBit/CrumpBitTables.c \
  Core/DSP/Effects/Space/SpaceKit.c \
  Core/DSP/Effects/Space/SpaceParameters.c \
  Core/MIDI/MidiBuffer.c \
  Core/MIDI/MidiDin.c \
  Core/MIDI/MidiTransport.c \
  Core/MIDI/MidiIn.c \
  Core/MIDI/MidiOut.c \
  Core/MIDI/MidiNoteMap.c \
  Core/MIDI/MidiNotes.c \
  Core/MIDI/MidiNoteModes.c \
  Core/MIDI/MidiProgram.c \
  Core/MIDI/MidiControl.c \
  Core/MIDI/MidiLearn.c \
  Core/MIDI/MidiVoiceControl.c \
  Core/Bank/Scene/Pattern/PatternData.c \
  Core/Bank/Scene/Pattern/PatternStackService.c \
  Core/Bank/Scene/Pattern/EuklidGenerator.c \
  Core/Bank/Scene/Pattern/GeneratorEngine.c \
  Core/Bank/Scene/Pattern/GeneratorArp.c \
	  Core/Sequencer/sequencer.c \
	  Core/Sequencer/sequencerTimer.c \
	  Core/Sequencer/clockSync.c \
	  Core/Sequencer/LiveRecord.c \
  Core/SampleRom/SampleMemory.c \
  Core/SampleRom/SampleInstall.c \
  Core/SampleRom/sampleFlash.c \
  Core/Src/startup_stm32f765xx.s

# S089 P2: voiceFold.c (WFd chain DSP, .itcm.s089) and its generated table
# use the Core/DSPAudio -Ofast rule below like every other voice DSP file.
DSP_SRCS = \
  Core/DSPAudio/1PoleLp.c \
  Core/DSPAudio/BufferTools.c \
  Core/DSPAudio/BusCompressor.c \
  Core/DSP/Instruments/Alkaline/AlkalineControl.c \
  Core/DSP/Instruments/Alkaline/AlkalineSquareTable.c \
  Core/DSP/Instruments/Alkaline/AlkalineTables.c \
  Core/DSP/Instruments/Alkaline/AlkalinePostTables.c \
  Core/DSP/Instruments/Alkaline/AlkalineVoice.c \
  Core/DSP/Instruments/Alkaline/AlkalineChop.c \
  Core/DSP/Instruments/Colloid/ColloidOsc.c \
  Core/DSP/Instruments/Colloid/ColloidTables.c \
  Core/DSP/Instruments/Colloid/ColloidVoice.c \
  Core/DSP/Instruments/Tetrakt/TetraktTables.c \
  Core/DSP/Instruments/Tetrakt/TetraktVoice.c \
  Core/DSP/Instruments/Katran/KatranOsc.c \
  Core/DSP/Instruments/Katran/KatranTables.c \
  Core/DSP/Instruments/Katran/KatranVoice.c \
  Core/DSP/Instruments/Cymbal/CymbalVoice.c \
  Core/DSPAudio/Decay.c \
  Core/DSPAudio/DiodeLadder.c \
  Core/DSPAudio/distortion.c \
  Core/DSPAudio/dither.c \
  Core/DSP/Instruments/Drum/DrumVoice.c \
  Core/DSP/Instruments/HiHat/HiHat.c \
  Core/DSP/Effects/CrumpBit/CrumpBitEffect.c \
  Core/DSP/Effects/Space/SpaceKitDsp.c \
  Core/DSP/Effects/Space/SpaceEffect.c \
  Core/DSPAudio/lfo.c \
  Core/DSPAudio/lfoRateTable.c \
  Core/DSPAudio/distortionMakeup.c \
  Core/DSPAudio/mixer.c \
  Core/DSPAudio/modulationNode.c \
  Core/DSPAudio/Oscillator.c \
  Core/DSPAudio/oscPwmTables.c \
  Core/DSPAudio/random.c \
  Core/DSPAudio/ResonantFilter.c \
  Core/DSPAudio/SlopeEg2.c \
  Core/DSPAudio/snapEg.c \
  Core/DSP/Instruments/Snare/Snare.c \
  Core/DSPAudio/squareRootLut.c \
  Core/DSPAudio/transientGenerator.c \
  Core/DSPAudio/voiceFold.c \
  Core/DSPAudio/voiceFoldTables.c \
  Core/DSPAudio/voiceSpace.c \
  Core/DSPAudio/wavetable.c \
  Core/DSPAudio/oscChopTables.c \
  Core/DSP/Instruments/Chorus/BbdChorus.c \
  Core/DSP/Instruments/Chorus/BbdChorusTables.c \
  Core/DSP/Instruments/Chorus/AdvFx.c \
  Core/DSP/Instruments/Chorus/AdvFxTables.c

# -Ofast for DSP: enables -ffast-math (float reordering, NaN/Inf assumptions)
CFLAGS_DSP = $(subst -O2,-Ofast,$(CFLAGS))

# S097 P2 step 1: cold sources compiled for size (-Os). Only sources that never
# run in an ISR, on the render path (audio_check_and_render(), the mixer,
# voiceControl_processPending(), TIM3) or per MIDI message, checked by call
# graph: the FAT engine (main loop, inside filesystem operations), sample
# install (Load:[Samples], audio suspended) and boot-only code. Compile-time
# -Os is kept per function through LTO. Gate (S097_P2_UI_STORAGE_IMPLEMENTATION.md):
# every per-sample loop exact, hot call sets and ISR bodies unchanged. Do not
# add a file here without that gate: a larger shrink moves the LTO partition
# cuts and with them the DSP loops (S097 P0 §3).
# S108 P0: the UI / storage sources of UI_OS_SRCS (below, after FS_OS) are a
# measured exception to the rule above. They are reachable from TIM3 (the
# Follow Scene-change repaint), from the render loop's front-panel service and
# per MIDI message, and are gated by a device timing test instead of by call
# graph. Their DSP gate is the same: see UI_OS.
OS_SRCS = \
  Core/Hardware/SD/asyncfatfs/asyncfatfs.c \
  Core/SampleRom/SampleInstall.c \
  Core/SampleRom/sampleFlash.c \
  Core/Hardware/flashImage.c \
  Core/Menu/SplashAnimation.c

# S097 P2 step 3: filesystem.c with -Os as well (-36 KB, every per-sample loop
# exact with COLD_LAST below). The Scene Load stumble first seen on the
# FS_OS=1 image was a baseline defect, fixed in S097 P3 §8-§9
# (S097_P3_FS_OPTIMIZE_INVESTIGATION.md §10); the §11 image ran clean on the
# device (§12). S101 (user, 2026-11-21: "FS_OS=1 is fine, put that in"): on
# by default, -36,896 B on the S101 logging build, every per-sample loop
# exact (S101_P2_REDUCTIONS.md §B.3). `make all FS_OS=0` builds the -O2
# filesystem. FS_OS_BUILD keeps the helpers reachable from TIM3/MIDI at -O2
# (FS_HOT_O2 in filesystem.c). Changing FS_OS needs `make clean` (compiler
# flags are not object prerequisites).
FS_OS ?= 1
ifeq ($(FS_OS),1)
OS_SRCS += Core/Hardware/SD/filesystem.c
$(BUILD)/Core/Hardware/SD/filesystem.o: CFLAGS += -DFS_OS_BUILD
endif

# S108 P0: the cold UI / storage sources at -Os (UI_OS).
#
# What: UI_OS ?= 1 adds UI_OS_SRCS to OS_SRCS, so they compile at -Os like the
# FAT engine and filesystem.c. They stay inside LTO and in COLD_LAST. This
# block must stay above the OS_SRCS rule (the target-specific -Os append
# further down), which expands OS_SRCS when it is read.
# Why: flash. Measured on the S108 logging build: 735,640 -> 693,828 B
# (-41,812 B; menu.c alone -43 KB, its inlined copies in buttonHandler.c and
# MidiIn.c shrink too). UI_OS=0 builds today's image byte for byte.
# DSP gate (measured): of 178 gated loops, 157 exact, 9 renamed, 12 changed:
# three mixer loops one instruction shorter (entry code, the per-sample body
# identical) and the CrumpBit grain function re-laid out with its worst
# sub-type unchanged (grn 183.6, cap 184; dly +0.1, pit +0.06 a frame).
# Katran, the Space types and every voice's async path unchanged;
# Snare_triggerVoice +20 on its longest path; seq_processSchedulerTick +1.
# These sources do run on hot paths: TIM3 (Follow repaint), the render loop's
# front-panel service and per MIDI message (menu_commitTargetEdit(),
# midiLearn_applySource()). That is accepted on a device timing test (the
# 'p' TIM3 maximum, the mixer and outside-mixer maxima, the 'f' main-loop gap
# and underruns), not on the S097 call-graph rule.
# Not used, measured: per-function optimize("O2") pins on the hot functions
# (they moved SVF_calcBlockZDF's per-sample loops +3 / +5 and CrumpBit to
# 186.1), and these sources outside LTO (CrumpBit 186.1, Drum async +7 a
# block): both change DSP code outside the menu.
# Changing UI_OS needs `make clean` (compiler flags are not object
# prerequisites), as FS_OS does.
# Affiliates: OS_SRCS, COLD_LAST, tools/dsp_test ui_os_snapshot / ui_os_check.
UI_OS ?= 1
UI_OS_SRCS = \
  Core/Hardware/SD/storageTypes.c \
  Core/Hardware/SD/asyncfatfs/fat_standard.c \
  Core/Menu/menu.c \
  Core/Menu/menuEffects.c \
  Core/Menu/CopyClear/copyClearSession.c \
  Core/Menu/CopyClear/copyOps.c \
  Core/Menu/CopyClear/clearOps.c \
  Core/Menu/CopyClear/copyClearService.c \
  Core/MIDI/MidiLearn.c
ifeq ($(UI_OS),1)
OS_SRCS += $(UI_OS_SRCS)
endif

# S097 P2: cold UI/storage objects are linked after the DSP objects.
#
# What: COLD_LAST sources move from their SRCS position to the end of the link.
# Why: LTO's balanced partitioner fills partitions in object order. With these
# sources before the DSP objects, any change in their size moved the partition
# cuts through the voice renders and the mixer, and so changed per-sample loops
# (S097 P0 §3: ±1 instruction "jitter"). Linked last, they share partitions
# only with each other. Measured on the S097 P1 image: every oscillator and
# mixer loop exact, hot call sets and ISR bodies unchanged, -1,096 B; and
# filesystem.c at -Os then leaves every loop exact (S097_P2_UI_STORAGE_
# IMPLEMENTATION.md). Keep new cold UI/storage sources in this list.
# S106 P7 (R-2): Core/MIDI/MidiLearn.c moved here after a linked trial: -160 B, hot bodies unchanged.
# S108 P0: with the UI / storage sources at -Os as well (UI_OS), linked last
# keeps the oscillator, engine and Space loops exact; the mixer loses one
# instruction in three loop entries and CrumpBit's grain function is re-laid
# out with its worst sub-type unchanged. Keep them here.
COLD_LAST = \
  Core/Hardware/SD/filesystem.c \
  Core/Hardware/SD/storageTypes.c \
  Core/Hardware/SD/asyncfatfs/asyncfatfs.c \
  Core/Hardware/SD/asyncfatfs/fat_standard.c \
  Core/Menu/menu.c \
  Core/Menu/menuEffects.c \
  Core/Menu/CopyClear/copyClearSession.c \
  Core/Menu/CopyClear/copyOps.c \
  Core/Menu/CopyClear/clearOps.c \
  Core/Menu/CopyClear/copyClearService.c \
  Core/MIDI/MidiLearn.c

OBJS = $(patsubst %.c,$(BUILD)/%.o,$(patsubst %.s,$(BUILD)/%.o,$(filter-out $(COLD_LAST),$(SRCS)))) \
       $(patsubst %.c,$(BUILD)/%.o,$(DSP_SRCS)) \
       $(patsubst %.c,$(BUILD)/%.o,$(COLD_LAST))

-include $(OBJS:.o=.d)

# -----------------------------------------------------------------------
all: $(BUILD)/$(TARGET).bin
	$(SZ) $(BUILD)/$(TARGET).elf
	# Link budget (Session 072): flash headroom vs the 736 KiB application
	# region (S073) and the DTCM FX arena size. Report only; the linker ASSERTs
	# in STM32F765VIHx_FLASH.ld are the enforcing guards.
	python3 tools/diagnostic_tools/link_budget.py $(PREFIX)nm $(BUILD)/$(TARGET).elf

# The .bin is the raw objcopy output. `make img` stamps the image check and
# packages it (tools/build_lxrv2_img.py).
$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(CP) -O binary -S $< $@

# The linker script is a prerequisite so layout edits relink without a clean.
$(BUILD)/$(TARGET).elf: $(OBJS) STM32F765VIHx_FLASH.ld
	$(CC) $(OBJS) $(LDFLAGS) -o $@

# DSP sources compiled with -Ofast (more specific rule wins over the generic one below)
$(BUILD)/Core/DSPAudio/%.o: Core/DSPAudio/%.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@

# Moved instrument render sources retain the DSP fast-math policy. Descriptor
# and registry control files remain in SRCS and use ordinary -O2 semantics.
$(BUILD)/Core/DSP/Instruments/Drum/DrumVoice.o: Core/DSP/Instruments/Drum/DrumVoice.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
$(BUILD)/Core/DSP/Instruments/Snare/Snare.o: Core/DSP/Instruments/Snare/Snare.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
$(BUILD)/Core/DSP/Instruments/Cymbal/CymbalVoice.o: Core/DSP/Instruments/Cymbal/CymbalVoice.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
$(BUILD)/Core/DSP/Instruments/HiHat/HiHat.o: Core/DSP/Instruments/HiHat/HiHat.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@

# S093 P4: the Alkaline engine and its control path are DSP: -Ofast like the
# other engines (the P3 counts and the constant-cost loops assume it). The two
# table files are data; -Ofast changes nothing for them and keeps them with
# their users.
$(BUILD)/Core/DSP/Instruments/Alkaline/AlkalineVoice.o: Core/DSP/Instruments/Alkaline/AlkalineVoice.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
# S099 P1: the chopped waves' render (Alkaline_renderChop()) is its own object,
# -fno-lto for the S095 P2 reason (the Makefile comment above the Colloid
# rules): in the LTO unit it re-partitioned the unit and ten Drum-family loops
# changed, two of them +1. Outside it no loop grows (the ten that differ are
# shorter or an equal-length twin; baselines/s099p1/p4_lengths_b.txt). The
# render is a noinline call from alk_renderPwm(), so it loses nothing from LTO.
$(BUILD)/Core/DSP/Instruments/Alkaline/AlkalineChop.o: Core/DSP/Instruments/Alkaline/AlkalineChop.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
# S099 P1: the ladder (mode 5's body copy) is -fno-lto as well. With only
# AlkalineChop.c outside the unit, the new copy of dl_renderB2Body() still
# re-partitioned it (fourteen Drum loops changed, two of them +1). Outside, no
# loop grows and the four existing B2R wrappers are
# instruction-identical to the Phase 0 snapshot (elf_s099_check); the ladder
# loses nothing from LTO (its wrappers are noinline).
$(BUILD)/Core/DSPAudio/DiodeLadder.o: Core/DSPAudio/DiodeLadder.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Alkaline/AlkalineControl.o: Core/DSP/Instruments/Alkaline/AlkalineControl.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
$(BUILD)/Core/DSP/Instruments/Alkaline/AlkalineTables.o: Core/DSP/Instruments/Alkaline/AlkalineTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
$(BUILD)/Core/DSP/Instruments/Alkaline/AlkalineSquareTable.o: Core/DSP/Instruments/Alkaline/AlkalineSquareTable.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
# S094 P1 S4: the post-filter and A3 tables (data, with their user).
$(BUILD)/Core/DSP/Instruments/Alkaline/AlkalinePostTables.o: Core/DSP/Instruments/Alkaline/AlkalinePostTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@
# S095 P2: the Colloid engine, its oscillator loops and its tables are DSP:
# -Ofast like the Alkaline (the measured counts and the constant-cost loops
# assume it). ColloidParameters.c stays in SRCS (-O2), as the other tables.
#
# -fno-lto on these three objects (S095 P2, measured): with them in the LTO
# unit, the larger program shifted LTO's partitioning and ten Drum-family PWM
# loops (osc_pwmWt/Ws Fm, FmRamp, Ring, Sync; osc_smpFm, smpFmRamp) were
# re-laid as predicated forms, 1 to 3 instructions longer per sample, though
# their source is unchanged. Outside the LTO unit the Colloid leaves every
# other engine's code generation as it was: every oscillator loop equal to
# the step 0 image, the mixer 0 grew, the Alkaline ladder loops equal. The
# Colloid loses nothing it needs from LTO: its entry points are noinline
# calls from InstrumentManager, and its helpers are its own. Cost: +544 B of
# flash and +24 B of ITCM against the LTO build.
$(BUILD)/Core/DSP/Instruments/Colloid/ColloidVoice.o: Core/DSP/Instruments/Colloid/ColloidVoice.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Colloid/ColloidOsc.o: Core/DSP/Instruments/Colloid/ColloidOsc.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Colloid/ColloidTables.o: Core/DSP/Instruments/Colloid/ColloidTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto

# S099 P1: the chopped pwm waves' tables (generated, data only). -fno-lto for
# the S095 P2 reason: outside the LTO unit a new object cannot shift LTO's
# partitioning of the other engines' loops (gate: elf_p4_check). The
# Alkaline (in the LTO unit) and the Colloid (-fno-lto) both read them as
# ordinary externals.
$(BUILD)/Core/DSPAudio/oscChopTables.o: Core/DSPAudio/oscChopTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto

# S099 P1: the BBD chorus (the Advanced types' insert) and its tables are DSP:
# -Ofast, and -fno-lto for the S095 P2 reason (a new object outside the LTO
# unit cannot shift the other engines' loops; its entry points are noinline
# calls from InstrumentManager).
$(BUILD)/Core/DSP/Instruments/Chorus/BbdChorus.o: Core/DSP/Instruments/Chorus/BbdChorus.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Chorus/BbdChorusTables.o: Core/DSP/Instruments/Chorus/BbdChorusTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
# S109 P2: the Advanced effect table and its types (AdvFx.c: phs cmb oct and,
# since S109 P3, the Drum's eight fold types) and their tables: DSP, -fno-lto
# for the chorus's reason above (their entry points are indirect calls from
# InstrumentManager's noinline helpers).
$(BUILD)/Core/DSP/Instruments/Chorus/AdvFx.o: Core/DSP/Instruments/Chorus/AdvFx.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Chorus/AdvFxTables.o: Core/DSP/Instruments/Chorus/AdvFxTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto

# S101 P3: the Spc chain's spatializer and the Cymbal/HiHat low-pass
# (voiceSpace.c) are DSP: -Ofast, and -fno-lto for the S095 P2 / S099 P1
# reason (a new object inside the LTO unit can re-partition it and move other
# engines' loops). Every entry point is noinline, so the engines' calls into
# it lose nothing from LTO.
$(BUILD)/Core/DSPAudio/voiceSpace.o: Core/DSPAudio/voiceSpace.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
# S096 P1: the Tetrakt engine and its tables are DSP: -Ofast like the
# Colloid. -fno-lto for the S095 P2 reason (Makefile comment above): outside
# the LTO unit the Tetrakt cannot shift LTO's partitioning of the other
# engines' loops (gated by elf_p4_check, S11); its entry points are noinline
# calls from InstrumentManager, and it calls the platform's
# osc_userBind()/osc_renderTyped() as ordinary externals.
# TetraktParameters.c stays in SRCS (-O2), as the other tables.
$(BUILD)/Core/DSP/Instruments/Tetrakt/TetraktVoice.o: Core/DSP/Instruments/Tetrakt/TetraktVoice.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Tetrakt/TetraktTables.o: Core/DSP/Instruments/Tetrakt/TetraktTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto

# S103 P1: the Katran engine, its oscillator loops and its tables are DSP:
# -Ofast like the Tetrakt, and -fno-lto for the same reason (outside the LTO
# unit the Katran cannot shift LTO's partitioning of the mixer or the other
# engines' loops; gate G-CPU3). Its entry points are noinline calls from
# InstrumentManager. KatranParameters.c stays in SRCS (-O2), as the other
# tables. Flash only: no ITCM section.
$(BUILD)/Core/DSP/Instruments/Katran/KatranVoice.o: Core/DSP/Instruments/Katran/KatranVoice.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Katran/KatranOsc.o: Core/DSP/Instruments/Katran/KatranOsc.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto
$(BUILD)/Core/DSP/Instruments/Katran/KatranTables.o: Core/DSP/Instruments/Katran/KatranTables.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@ -fno-lto

# CrumpBit DSP (S074) runs with the fast-math policy; its
# descriptor, layout and page-hook source stays an ordinary -O2 source in SRCS.
$(BUILD)/Core/DSP/Effects/CrumpBit/CrumpBitEffect.o: Core/DSP/Effects/CrumpBit/CrumpBitEffect.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@

# S095 P1: the Space kit's per-frame half (the feed read, the drain envelope)
# runs with the fast-math policy like CrumpBit. Its init-time half
# (SpaceKit.c) is an ordinary -O2 source in SRCS: a per-file -Os was tried
# on it and left the image byte-identical. That does not hold in general:
# compile-time -Os is kept per function through LTO (S097 P0 §4 A measured
# -135 KB with -Os on every SRCS file).
$(BUILD)/Core/DSP/Effects/Space/SpaceKitDsp.o: Core/DSP/Effects/Space/SpaceKitDsp.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@

# S095 P1: the Space types' DSP and ops, the fast-math policy like CrumpBit;
# their descriptors and page text (SpaceParameters.c) stay in SRCS.
$(BUILD)/Core/DSP/Effects/Space/SpaceEffect.o: Core/DSP/Effects/Space/SpaceEffect.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS_DSP) $< -o $@

$(patsubst %.c,$(BUILD)/%.o,$(OS_SRCS)): CFLAGS += -Os

$(BUILD)/%.o: %.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS) $< -o $@

$(BUILD)/%.o: %.s | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) -c $(ASFLAGS) $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

# One script builds the card image: it stamps the per-sector CRCs that
# flashImage.c checks at every boot (S073) and writes the LXRV2 header. If the
# layout is not what the linker script promises it fails and leaves no image,
# so no unstamped or stale image can be copied to the card (S074).
img: $(BUILD)/$(TARGET).bin
	python3 tools/build_lxrv2_img.py $(PREFIX)nm \
	    $(BUILD)/$(TARGET).elf \
	    $(BUILD)/$(TARGET).bin \
	    $(BUILD)/LXRV2_$(TARGET).img
	@echo ">>> Copy $(BUILD)/LXRV2_$(TARGET).img to SD card root"

clean:
	rm -rf $(BUILD)

.PHONY: all img clean
