// Pollen firmware: what the app's files share (ARCHITECTURE.md, What runs where).
//
//   main.cpp           power-up, then the main loop: input -> UI, frames, autosave
//   audio.cpp          the audio callback (M1: passthrough with IN TRIM, BYPASS and meters)
//   storage_qspi.cpp   core::Storage's flash: 64 KB of the QSPI chip, below its last 64 KB
//   display.cpp        canvas -> OLED, brightness
//   scope.cpp          the spectrum scope: the analyser in the main loop
//   clock.cpp          the clock tracker, Clock L and the gate edge stamps (callback)
//
// Threads: the audio callback (SAI DMA interrupt) and the main loop. The callback only
// reads the ParamStore and drains the CommandQueue; the main loop edits the store, posts
// commands and reads the Meters seqlock.
#pragma once
#include <cstdint>
#include "core/clock.h"
#include "core/commands.h"
#include "core/meters.h"
#include "core/overload.h"
#include "core/params.h"
#include "core/scope.h"
#include "core/scope_ring.h"
#include "core/shift.h"
#include "dsp/glitch/scheduler.h"
#include "kali/kali.h"
#include "ui/canvas.h"

namespace pollen::ui
{
class Ui;
}

namespace pollen::app
{
extern kali::Kali                  hw;
extern core::ParamStore            store;
extern core::CommandQueue<4>       commands;
extern core::Seqlock<core::Meters> meters;
// SHIFT (the left encoder held, core/shift.h): the main loop says when it is down, the
// callback applies it to the knobs.
extern core::ShiftLayer            shift;
// The overload response's level (core/overload.h), set by the main loop, read by the callback.
extern volatile uint8_t overload_level;
// DEBUG: set by the main loop (hold right on DEBUG), cleared by the callback once it has
// reset the CPU peaks.
extern volatile bool reset_cpu_peaks;

// audio.cpp: starts the callback. The output is silent until the first block, then fades
// in over kFadeInMs (ARCHITECTURE.md, Power-up): the store must hold the boot state first.
constexpr float kFadeInMs = 100.0f;
void            StartAudio();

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

// scope.cpp: the callback pushes SCOPE's SOURCE and CHANNEL, mixed to mono, into
// scope_ring (43 ms at 48 kHz); the main loop's RunScope analyses it and hands frames to
// the UI (true if one arrived). callback_cycles: the callback's own cycles, summed, so the
// scope's cost can leave them out.
constexpr int                          kScopeRing = 2048;
extern core::ScopeRing<kScopeRing>     scope_ring;
extern volatile uint32_t               callback_cycles;
void                                   InitScope(float sample_rate);
bool                                   RunScope(ui::Ui& ui);
float                                  ScopeCpu(); // the analyser's share of the CPU, over the last second
// Reference slots (M4): what CAPTURE takes (FROM: the average, or a preset curve; false
// with no frame yet), and a slot's trace for the UI (RunScope sends it with the next call).
bool ScopeCapture(int from, core::RefTrace& out);
void SetScopeReference(int slot, bool valid, const core::RefTrace& t);

// clock.cpp (M5): ClockInit before the audio starts (it also arms the gate edge stamps and
// lowers the audio DMA's interrupt priority below them, kali::GateStamps); ClockBlock once
// a block in the callback, after the controls are read: SYNC's edges into the tracker,
// Clock L, and the view for the meters; and for the glitch (M6) the grid at the block's
// first sample and FREEZE's edges in the block.
void            ClockInit(float sample_rate, float cycles_per_sample);
core::ClockView ClockBlock(int size, int latency, dsp::glitch::GridIn& grid,
                           dsp::glitch::GateIn& freeze); // latency: the engine's, in samples
void            GateStampsInterrupt();

// display.cpp
void ShowFrame(const ui::Canvas& c); // skipped by the driver if nothing changed
void SetBrightness(int32_t level);   // SYSTEM -> BRIGHTNESS, 1-16
void ShowFrameBytewise(const ui::Canvas& c); // diagnostics: one I2C transaction per byte

} // namespace pollen::app
