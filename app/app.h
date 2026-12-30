// Pollen firmware: what the app's files share (ARCHITECTURE.md, What runs where).
//
//   main.cpp           power-up, then the main loop: input -> UI, frames, autosave
//   audio.cpp          the audio callback (M1: passthrough with IN TRIM, BYPASS and meters)
//   storage_qspi.cpp   core::Storage's flash: 64 KB of the QSPI chip, below its last 64 KB
//   display.cpp        canvas -> OLED, brightness
//   scope.cpp          the spectrum scope: the analyser in the main loop
//   clock.cpp          the clock tracker, Clock L, the gate edge stamps and MIDI in (callback)
//   probe.cpp          the hardware check's own firmware (POLLEN_PROBE=1)
//
// Threads: the audio callback (SAI DMA interrupt) and the main loop. The callback only
// reads the ParamStore and drains the CommandQueue; the main loop edits the store, posts
// commands and reads the Meters seqlock.
#pragma once
#include <cstdint>
#include "core/clock.h"
#include "core/match.h"
#include "core/midi.h"
#include "core/target.h"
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

// Memory: DTCM (.bss) is full and the D2 SRAM's DMA region (.sram1_bss, 32 KB) nearly so.
// POLLEN_D2_BSS puts an object in the rest of the D2 SRAM (RAM_D2, 0x30008000, which only
// the linker script's .heap section maps; nothing here allocates). Cached like any SRAM;
// keep it inside SRAM1 (the first 96 KB), which is clocked from reset like the DMA region,
// so constructors can run there before main(). Not zeroed: constructors set what matters.
#define POLLEN_D2_BSS __attribute__((section(".heap")))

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
// A reference slot's trace for the UI (RunScope sends it with the next call). Since M7 only
// slot 0 is used: the target's spectrum (match.cpp).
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
extern volatile bool clock_l_high; // Clock L's gate as ClockBlock last set it (CLOCK R = CLOCK mirrors it)

// MIDI in (M7 part 2; clock.cpp): ClockBlock reads the bytes, gives the clock's messages to
// the clock and the rest to midi_in, which edits the store for a CC; the main loop shows the
// messages, learns, and loads a program change's preset (main.cpp).
extern core::MidiIn midi_in;

#ifdef POLLEN_PROBE
[[noreturn]] void RunProbe(); // probe.cpp: instead of Pollen, after hw.Init()
#endif

// match.cpp (M7, docs/plans/TARGETS.md): the rolling targets and the target in use. The
// callback pushes 5 ms windows (core::match::WindowSum) into match_ring; the main loop's
// RunMatch keeps the last 8 s, solves the targets and hands them to the UI (`live`: the
// analyser's average of the output, or null, ScopeAverageOut). SetTarget makes a target
// current (TONE's plot shows its spectrum; kUiTarget says whose: `from`); ChooseRefTarget
// one of the built-in reference targets (MATCH -> TARGET; -1 none); BootTarget after
// power-up.
constexpr int kMatchRing = 256; // 1.28 s of windows: the main loop never stalls that long (16 KB)
using MatchRing = core::ItemRing<core::match::Window, kMatchRing>;
extern MatchRing       match_ring;
void                   InitMatch();
void                   RunMatch(ui::Ui& ui, uint32_t now, const core::Meters& m, const float* live);
bool                   ChooseRefTarget(int k);
// The EQ's frequencies drift to fit the target in use (after a new one loads).
void                   FitBands();
// The CV outs' DIFF L / M / H: the target minus the output in each compressor band, dB,
// worked out by RunMatch (4 a second), read by the callback (0 with no target).
extern volatile float  cv_diff_db[3];
core::Target&          CurrentTarget();
void                   SetTarget(const core::Target& t, int32_t from);
void                   BootTarget();
const float*           ScopeAverageOut();

// display.cpp
void ShowFrame(const ui::Canvas& c); // skipped by the driver if nothing changed
void SetBrightness(int32_t level);   // SYSTEM -> BRIGHTNESS, 1-16
void ShowFrameBytewise(const ui::Canvas& c); // diagnostics: one I2C transaction per byte

} // namespace pollen::app
