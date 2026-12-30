# Pollen: top-level build.
#
#   make host-test               build and run the host tests (C++17, ASan + UBSan)
#   make host-test CXX=clang++   the same with clang
#   make strict                  compile the DSP headers with the firmware's warning set
#   make arm-check               the same with arm-none-eabi-g++ for the Cortex-M7 (toolchain on PATH)
#   make render                  build/host/render: WAV in -> Pollen -> WAV out (render --list for presets)
#   make screens                 every page drawn by the real ui/ code -> build/screens/*.png
#   make saver-gif               the screen saver's frames -> docs/ux/saver*.gif (Pillow)
#   make manual                  the user manual and quick reference as HTML -> build/manual (pip install markdown)
#   make manual-check            the manual against the code: ranges, defaults, screens, every parameter
#   make manual-update           copy the manual's screens into docs/manual/img, regenerate its appendix
#   make match                   build/host/match: the rolling targets on real tracks (measure, drill, comp)
#   make match-sim               build/host/match_sim: the module's MATCH loop on a track (targets, band fit, MATCH presses)
#   make ref-targets             core/ref_targets.h, MATCH's built-in targets, from the reference tracks (ffmpeg)
#   make renders                 the listening corpus (tools/make_corpus.py) through every preset -> build/renders
#   make glitch-renders          the corpus's drums and mix through every glitch type, held, at VARIATION
#                                0 / 50 / 100% (M7, TARGETS.md) -> build/renders/glitch
#   make cpu-host                time each block on this computer (a sanity check, not the module)
#   make cpu-emu                 count instructions per block on a Cortex-M7 in Unicorn (pip install unicorn)
#   make arm-test                the engine built as the firmware builds it, run on an emulated Cortex-M7
#                                with its double-precision FPU (qemu-system-arm), against the host's figures
#   make probe                   the hardware check (app/probe.cpp: MIDI pins, CV volts, test tone), build/probe/Pollen.bin
#   make firmware                libDaisy, then build/firmware/Pollen.bin (BOOT_SRAM), with the 450 KB check
#                                (arm-none-eabi-gcc on PATH; lib/libDaisy's submodules initialised)
#   make flash                   build, then upload over USB to the Daisy bootloader (dfu-util)
#   make clean

CXX       ?= c++
BUILD     := build/host
WARN      := -Wall -Wextra -Wpedantic -Werror
SANITIZE  ?= -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
HOST_FLAGS = -std=c++17 -O2 -g $(WARN) -I. $(SANITIZE) -pthread
STRICT_FLAGS = -std=c++17 -O2 $(WARN) -Wdouble-promotion -Wfloat-conversion -Wshadow \
               -fno-exceptions -fno-rtti -I.

TEST_SRC  := $(wildcard host/tests/*.cpp)
TEST_SRC  := $(filter-out host/tests/strict_check.cpp,$(TEST_SRC))
HEADERS   := $(wildcard dsp/*.h dsp/*/*.h core/*.h ui/*.h host/tests/*.h host/*.h)


.PHONY: host-test strict arm-check arm-test render match match-sim ref-targets renders glitch-renders screens saver-gif manual manual-check manual-update manual-pdf cpu-host cpu-emu firmware probe libdaisy flash clean

host-test: $(BUILD)/tests strict
	$(BUILD)/tests

$(BUILD)/tests: $(TEST_SRC) $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(HOST_FLAGS) -o $@ $(TEST_SRC) -lm

strict: $(BUILD)/strict_check.o

$(BUILD)/strict_check.o: host/tests/strict_check.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(STRICT_FLAGS) -c -o $@ $<

ARM_CXX   ?= arm-none-eabi-g++
ARM_FLAGS  = -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb $(subst -std=c++17,-std=gnu++17,$(STRICT_FLAGS))

arm-check: host/tests/strict_check.cpp $(HEADERS)
	@mkdir -p build/arm
	$(ARM_CXX) $(ARM_FLAGS) -c -o build/arm/strict_check.o $<
	arm-none-eabi-size build/arm/strict_check.o

# ---- renders and CPU figures

TOOL_FLAGS = -std=c++17 -O2 $(WARN) -I.

render: $(BUILD)/render

$(BUILD)/render: host/render.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) -o $@ host/render.cpp -lm

match: $(BUILD)/match

match-sim: $(BUILD)/match_sim

$(BUILD)/match_sim: host/match_sim.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) -o $@ host/match_sim.cpp -lm

ref-targets: $(BUILD)/match
	tools/ref_targets.sh $(REFS)

$(BUILD)/match: host/match.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) -o $@ host/match.cpp -lm

CORPUS  := build/corpus
PRESETS := bypass vca fet opto clean glue punch warm bright loud split live

renders: $(BUILD)/render
	python3 tools/make_corpus.py $(CORPUS)
	@mkdir -p build/renders
	@for f in $(CORPUS)/*.wav; do b=$$(basename $$f .wav); \
	  for p in $(PRESETS); do $(BUILD)/render $$f build/renders/$$b-$$p.wav --preset $$p --pcm24 || exit 1; done; done

GLITCH_TYPES := repeat roll reverse stop start pitch skip grain chop crush

# CHANCE 50% on every beat (LENGTH 1/4), GRID 1/16, VARIATION 50%, at the corpus's 108 BPM;
# ROLL over 2 bars from 1/8 (so it halves), STOP and START a beat long. The chain is
# bypassed, so what's heard is the glitch; the same seed puts the glitches in the same
# places for every type.
glitch-renders: $(BUILD)/render
	python3 tools/make_corpus.py $(CORPUS)
	@mkdir -p build/renders/glitch
	@# held as FREEZE plays it (TARGETS.md): 1 beat at 1.5 s, 2 bars at 4 s; VARIATION 0, 50, 100%
	@for f in drums mix; do for t in $(GLITCH_TYPES) random; do for v in 0 50 100; do \
	  case $$t in roll) x="--grid 1/8";; random) x="--random 100";; *) x="";; esac; \
	  case $$t in random) y="";; *) y="--type $$t";; esac; \
	  $(BUILD)/render $(CORPUS)/$$f.wav build/renders/glitch/$$f-$$t-$$v.wav --preset bypass --pcm24 \
	    --bpm 108 --grid 1/16 --hold 1.5:2.0556,4.0:8.4444 --var $$v $$y $$x || exit 1; done; done; done

screens: $(BUILD)/screens
	@mkdir -p build/screens
	$(BUILD)/screens build/screens

saver-gif: $(BUILD)/saver_frames
	python3 tools/saver_gif.py $(BUILD)/saver_frames docs/ux

$(BUILD)/saver_frames: host/saver_frames.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) -o $@ host/saver_frames.cpp -lm

$(BUILD)/screens: host/screens.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) '-DPOLLEN_VERSION="0.4"' -o $@ host/screens.cpp -lm # the mock-ups' version

$(BUILD)/param_dump: host/param_dump.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) -o $@ host/param_dump.cpp

build/manual/params.json: $(BUILD)/param_dump
	@mkdir -p build/manual
	$(BUILD)/param_dump > $@

manual: build/manual/params.json screens
	python3 tools/manual/manual.py build

manual-check: build/manual/params.json screens
	python3 tools/manual/manual.py check

manual-update: build/manual/params.json screens
	python3 tools/manual/manual.py update

manual-pdf: manual
	node tools/manual/pdf.js build/manual

cpu-host: $(BUILD)/cpu_host
	$(BUILD)/cpu_host

$(BUILD)/cpu_host: host/profile/cpu_host.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(TOOL_FLAGS) -o $@ host/profile/cpu_host.cpp -lm

# Flags the firmware build must add for the DSP code (M1): newlib-nano, which libDaisy
# links, has a byte-at-a-time memmove/memcpy, and without this GCC turns plain copy
# loops into calls to them (measured: about 340 instructions per sample in the
# crossover's copies alone).
FIRMWARE_DSP_FLAGS = -fno-tree-loop-distribute-patterns

# Unicorn's M7 has no double-precision FPU, so the bench does doubles in software and
# cpu_emu.py counts each soft-double call as one instruction.
ARM_LINK = -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb -nostartfiles \
           --specs=nano.specs --specs=nosys.specs -T host/profile/bench.ld -Wl,--gc-sections

# CMSIS-DSP's real FFT, as the firmware builds it: only the 1024-point tables.
CMSIS_DSP       := lib/libDaisy/Drivers/CMSIS-DSP
CMSIS_FFT_SRC   := $(addprefix $(CMSIS_DSP)/Source/TransformFunctions/,arm_rfft_fast_f32.c arm_rfft_fast_init_f32.c \
                     arm_cfft_f32.c arm_cfft_init_f32.c arm_cfft_radix8_f32.c arm_bitreversal2.c) \
                   $(addprefix $(CMSIS_DSP)/Source/CommonTables/,arm_common_tables.c arm_const_structs.c)
CMSIS_FFT_DEFS  := -DARM_DSP_CONFIG_TABLES -DARM_FFT_ALLOW_TABLES -DARM_TABLE_TWIDDLECOEF_F32_512 \
                   -DARM_TABLE_BITREVIDX_FLT_512 -DARM_TABLE_TWIDDLECOEF_RFFT_F32_1024
CMSIS_FFT_INC   := -I$(CMSIS_DSP)/Include -I$(CMSIS_DSP)/PrivateInclude -Ilib/libDaisy/Drivers/CMSIS_5/CMSIS/Core/Include

cpu-emu: build/arm/bench.elf
	python3 host/profile/cpu_emu.py build/arm/bench.elf

build/arm/bench.elf: host/profile/bench.cpp host/profile/bench.ld $(HEADERS)
	@mkdir -p build/arm
	$(ARM_CXX) $(subst fpv5-d16,fpv5-sp-d16,$(ARM_FLAGS)) $(FIRMWARE_DSP_FLAGS) -g -ffunction-sections -fdata-sections \
	  $(subst fpv5-d16,fpv5-sp-d16,$(ARM_LINK)) $(CMSIS_FFT_DEFS) $(CMSIS_FFT_INC) -o $@ host/profile/bench.cpp \
	  -x c -std=gnu11 -w $(CMSIS_FFT_SRC) -x none -lm

# QEMU's mps2-an500 is a Cortex-M7 with FPv5-D16, as on the module: the filter designs run
# in hardware double precision here, with newlib-nano's libm, as in the firmware.
ARM_RDIMON = $(shell $(ARM_CXX) -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb -print-file-name=rdimon-crt0.o)

arm-test: build/arm/engine_check.elf
	timeout 300 qemu-system-arm -M mps2-an500 -nographic -monitor none -serial none \
	  -semihosting-config enable=on,target=native -kernel $< | tee build/arm/engine_check.log
	grep -q 'ARM CHECK PASSED' build/arm/engine_check.log

build/arm/engine_check.elf: host/arm/engine_check.cpp host/arm/start.s host/arm/link.ld $(HEADERS)
	@mkdir -p build/arm
	$(ARM_CXX) $(ARM_FLAGS) $(FIRMWARE_DSP_FLAGS) -ffunction-sections -fdata-sections \
	  -nostartfiles --specs=nano.specs --specs=rdimon.specs -T host/arm/link.ld -Wl,--gc-sections \
	  -Wl,--no-warn-rwx-segments -u _printf_float $(CMSIS_FFT_DEFS) $(CMSIS_FFT_INC) -o $@ host/arm/start.s $(ARM_RDIMON) \
	  host/arm/engine_check.cpp -x c -std=gnu11 -w $(CMSIS_FFT_SRC) -x none -lm

clean:
	rm -rf build

# ---- firmware

LIBDAISY   := lib/libDaisy
FW_BUILD   := build/firmware
FW_LIMIT   := 460800 # 450 KB: the SRAM the Daisy bootloader leaves an app, with room to spare
DTCM_LIMIT := 114688 # 112 KB of DTCM's 128 for .data and .bss: 16 KB stay for the stacks

libdaisy:
	$(MAKE) -C $(LIBDAISY)

firmware: libdaisy
	@mkdir -p $(FW_BUILD) # libDaisy's Makefile makes only the last level
	$(MAKE) -C app BUILD_DIR=../$(FW_BUILD)
	@size=$$(wc -c < $(FW_BUILD)/Pollen.bin); \
	 echo "Pollen.bin: $$size bytes of $(strip $(FW_LIMIT))"; \
	 test $$size -le $(FW_LIMIT) || { echo "firmware over the 450 KB limit"; exit 1; }
	@dtcm=$$(arm-none-eabi-size -A $(FW_BUILD)/Pollen.elf | awk '$$1 == ".data" || $$1 == ".bss" || $$1 == ".dtcmram_bss" { n += $$2 } END { print n }'); \
	 echo "DTCM: $$dtcm bytes of $(strip $(DTCM_LIMIT)) (.data and .bss; the rest is the stack)"; \
	 test $$dtcm -le $(DTCM_LIMIT) || { echo "DTCM over its limit: the stack would have under 16 KB"; exit 1; }

probe: libdaisy
	@mkdir -p build/probe
	$(MAKE) -C app BUILD_DIR=../build/probe POLLEN_PROBE=1

flash: firmware
	$(MAKE) -C app BUILD_DIR=../$(FW_BUILD) program-dfu
