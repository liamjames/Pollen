# Pollen firmware (BOOT_SRAM: stored in QSPI by the Daisy bootloader, run from SRAM).
# Build from the top level with `make firmware`, which builds libDaisy first.
TARGET = Pollen
CPP_SOURCES = main.cpp audio.cpp storage_qspi.cpp display.cpp scope.cpp clock.cpp match.cpp

# libDaisy is a git submodule, pinned to v9.0.0
LIBDAISY_DIR ?= ../lib/libDaisy

APP_TYPE ?= BOOT_SRAM

OPT ?= -O2
CPP_STANDARD = -std=gnu++17
C_INCLUDES += -I.. -I../board
# The version on the splash and SYSTEM: POLLEN_VERSION if set (CI sets it from a release
# tag), else the newest v* tag git can see, plus the build number when this commit is past
# it: the commits since the tag (0.1+12, the 12th commit after v0.1), so the same commit
# always gets the same number, locally or in CI. Without tags (a shallow clone) ui/ui.h's
# default stands.
ifndef POLLEN_VERSION
POLLEN_TAG := $(shell git describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null)
ifneq ($(POLLEN_TAG),)
POLLEN_BUILD := $(shell git rev-list --count $(POLLEN_TAG)..HEAD 2>/dev/null)
POLLEN_VERSION := $(patsubst v%,%,$(POLLEN_TAG))$(if $(filter-out 0,$(POLLEN_BUILD)),+$(POLLEN_BUILD))
endif
endif
ifdef POLLEN_VERSION
C_DEFS += '-DPOLLEN_VERSION="$(POLLEN_VERSION)"'
endif

# POLLEN_DIAG=1: show each power-up stage on the screen (A-E), for bring-up on the module.
ifdef POLLEN_DIAG
C_DEFS += -DPOLLEN_DIAG
endif

# POLLEN_PROBE=1: the hardware check instead of Pollen (app/probe.cpp): the MIDI pins, the CV
# outs at fixed voltages, a test tone.
ifdef POLLEN_PROBE
C_DEFS += -DPOLLEN_PROBE
CPP_SOURCES += probe.cpp
endif

# CMSIS-DSP's real FFT for the spectrum scope (app/cmsis_fft.h): only the 1024-point
# tables, as the top-level Makefile's CMSIS_FFT_* build it for the bench and QEMU.
CMSIS_DSP = $(LIBDAISY_DIR)/Drivers/CMSIS-DSP
C_SOURCES += $(addprefix $(CMSIS_DSP)/Source/TransformFunctions/,arm_rfft_fast_f32.c arm_rfft_fast_init_f32.c \
               arm_cfft_f32.c arm_cfft_init_f32.c arm_cfft_radix8_f32.c arm_bitreversal2.c) \
             $(addprefix $(CMSIS_DSP)/Source/CommonTables/,arm_common_tables.c arm_const_structs.c)
C_DEFS += -DARM_DSP_CONFIG_TABLES -DARM_FFT_ALLOW_TABLES -DARM_TABLE_TWIDDLECOEF_F32_512 \
          -DARM_TABLE_BITREVIDX_FLT_512 -DARM_TABLE_TWIDDLECOEF_RFFT_F32_1024
C_INCLUDES += -I$(CMSIS_DSP)/PrivateInclude

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

# newlib-nano's memmove and memset go a byte at a time: keep GCC from turning loops into them.
CFLAGS += -fno-tree-loop-distribute-patterns
