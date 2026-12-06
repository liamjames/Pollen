# Pollen: top-level build.
#
#   make host-test               build and run the host tests (C++17, ASan + UBSan)
#   make host-test CXX=clang++   the same with clang
#   make strict                  compile the DSP headers with the firmware's warning set
#   make arm-check               the same with arm-none-eabi-g++ for the Cortex-M7 (toolchain on PATH)
#   make clean
#
# Firmware targets (BOOT_SRAM, libDaisy) arrive with Milestone 1.

CXX       ?= c++
BUILD     := build/host
WARN      := -Wall -Wextra -Wpedantic -Werror
SANITIZE  ?= -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
HOST_FLAGS = -std=c++17 -O2 -g $(WARN) -I. $(SANITIZE)
STRICT_FLAGS = -std=c++17 -O2 $(WARN) -Wdouble-promotion -Wfloat-conversion -Wshadow \
               -fno-exceptions -fno-rtti -I.

TEST_SRC  := $(wildcard host/tests/*.cpp)
TEST_SRC  := $(filter-out host/tests/strict_check.cpp,$(TEST_SRC))
HEADERS   := $(wildcard dsp/*.h dsp/*/*.h host/tests/*.h)

.PHONY: host-test strict arm-check clean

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

clean:
	rm -rf build
