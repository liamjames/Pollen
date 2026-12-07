// Pollen firmware: what the app's files share (ARCHITECTURE.md, What runs where).
//
//   main.cpp           power-up, then the main loop: input -> UI, frames, autosave
//   audio.cpp          the audio callback (M1: passthrough with IN TRIM, BYPASS and meters)
//   storage_qspi.cpp   core::Storage's flash: 64 KB of the QSPI chip, below its last 64 KB
//   display.cpp        canvas -> OLED, brightness
//
// Threads: the audio callback (SAI DMA interrupt) and the main loop. The callback only
// reads the ParamStore and drains the CommandQueue; the main loop edits the store, posts
// commands and reads the Meters seqlock.
#pragma once
#include <cstdint>
#include "core/commands.h"
#include "core/meters.h"
#include "core/params.h"
#include "kali/kali.h"
#include "ui/canvas.h"

namespace pollen::app
{
extern kali::Kali                  hw;
extern core::ParamStore            store;
extern core::CommandQueue<4>       commands;
extern core::Seqlock<core::Meters> meters;

// audio.cpp: starts the callback. The output is silent until the first block, then fades
// in over kFadeInMs (ARCHITECTURE.md, Power-up): the store must hold the boot state first.
constexpr float kFadeInMs = 100.0f;
void            StartAudio();
// Fades the output to silence over about 10 ms and holds it there (before a reset).
// Returns at once: wait at least kFadeOutMs before stopping anything.
constexpr uint32_t kFadeOutMs = 20;
void               FadeOutAudio();

// storage_qspi.cpp: the Flash concept of core/settings.h on the QSPI chip.
class QspiFlash
{
  public:
    static constexpr int      kSectorSize = 4096, kSectors = 16;
    // The 64 KB below the chip's last 64 KB. Not the last 64 KB: reading the chip's final
    // bytes through the memory map leaves the QUADSPI stuck, so the next read never returns
    // (STM32H750 errata ES0392, "Memory-mapped read of last memory byte fails"; it hung power-up on the
    // module). Nothing may read the last 64 KB through the memory map.
    static constexpr uint32_t kBase = 0x7E0000;
    static_assert(kBase + kSectors * kSectorSize <= 0x800000 - 0x10000, "keep clear of the chip's last 64 KB");

    const uint8_t* Read(int sector) const;
    bool           Erase(int sector);
    bool           Write(int sector, int offset, const uint8_t* data, int n);
};

// display.cpp
void ShowFrame(const ui::Canvas& c); // skipped by the driver if nothing changed
void SetBrightness(int32_t level);   // SYSTEM -> BRIGHTNESS, 1-16
void ShowFrameBytewise(const ui::Canvas& c); // diagnostics: one I2C transaction per byte

} // namespace pollen::app
