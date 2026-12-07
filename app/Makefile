# Pollen firmware (BOOT_SRAM: stored in QSPI by the Daisy bootloader, run from SRAM).
# Build from the top level with `make firmware`, which builds libDaisy first.
TARGET = Pollen
CPP_SOURCES = main.cpp audio.cpp storage_qspi.cpp display.cpp

# libDaisy is a git submodule, pinned to v9.0.0
LIBDAISY_DIR ?= ../lib/libDaisy

APP_TYPE ?= BOOT_SRAM

OPT ?= -O2
CPP_STANDARD = -std=gnu++17
C_INCLUDES += -I.. -I../board
ifdef POLLEN_VERSION
C_DEFS += '-DPOLLEN_VERSION="$(POLLEN_VERSION)"'
endif

# POLLEN_DIAG=1: show each power-up stage on the screen (A-E), for bring-up on the module.
ifdef POLLEN_DIAG
C_DEFS += -DPOLLEN_DIAG
endif

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

# newlib-nano's memmove and memset go a byte at a time: keep GCC from turning loops into them.
CFLAGS += -fno-tree-loop-distribute-patterns
