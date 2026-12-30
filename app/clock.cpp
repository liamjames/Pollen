// Pollen firmware: the clock (ROADMAP M5). Once a block, in the audio callback: the SYNC
// gate's rising edges into core::ClockTracker, each with its EXTI timestamp
// (kali::GateStamps, decision D1) or, without one, the middle of the block; the CLOCK
// settings from the store; Clock L; and the view for the screen. Also the glitch's
// timing (M6): the grid at the block's first sample and FREEZE's edges in it. And MIDI in
// (M7 part 2): its clock into the same tracker by CLOCK -> SOURCE (core::ClockInput), each
// clock at its byte's stamp less the byte's own length; the other messages to core::MidiIn.
//
// Times: sample_now is the time of this block's read. The input the engine processes now
// came in over the block before it, so its first sample is at sample_now - size, and an
// edge stamped c cycles before the read lands at size - c / cycles_per_sample in it.
#include "app/app.h"
#include "core/clock.h"
#include "core/clock_source.h"

namespace pollen::app
{
volatile bool clock_l_high = false;
POLLEN_D2_BSS core::MidiIn midi_in; // DTCM is full

namespace
{
    core::ClockInput   clock_in;
    core::ClockTracker& tracker = clock_in.tracker;
    POLLEN_D2_BSS kali::MidiUart midi_uart;
    core::midi::Parser midi_parser;
    core::ClockOut     clock_out;
    kali::GateStamps   stamps;
    double             sample_now        = 0.0; // the sample time of this block's gate read
    uint32_t           read_cycles       = 0;   // the cycle counter just after the last read
    bool               gate_last         = false, freeze_last = false;
    float              cycles_per_sample = 1.0f;
    float              fs                = 48000.0f;
    int32_t            ppqn_raw = -1, bpm_raw = -1, downbeat_raw = 0;

    void MidiInterrupt() { midi_uart.OnInterrupt(); }

    // The bytes since the last block. after: the cycle counter at sample_now.
    void MidiBlock(uint32_t after)
    {
        namespace midi = core::midi;
        const double byte = static_cast<double>(kali::MidiUart::kByteBits) / kali::MidiUart::kBaud * static_cast<double>(fs);
        kali::MidiUart::Byte b;
        midi::Message        m;
        while(midi_uart.Read(b))
        {
            if(!midi_parser.Byte(b.value, m))
                continue;
            // signed: a byte can come in after the counter was read
            const double t = sample_now - static_cast<double>(static_cast<int32_t>(after - b.cycles)) / static_cast<double>(cycles_per_sample) - byte;
            switch(m.status)
            {
                case midi::kClock: clock_in.MidiClock(t); break;
                case midi::kStart: clock_in.MidiStart(); break;
                case midi::kContinue: clock_in.MidiContinue(); break;
                case midi::kStop: clock_in.MidiStop(); break;
                case midi::kSongPos: clock_in.MidiSongPosition(m.a | (m.b << 7)); break;
                default: midi_in.Handle(m, store); break;
            }
        }
    }
} // namespace

void ClockInit(float sample_rate, float cycles_sample)
{
    fs                = sample_rate;
    cycles_per_sample = cycles_sample;
    bpm_raw           = store.Get(core::ParamId::kIntBpm);
    ppqn_raw          = store.Get(core::ParamId::kClockPpqn);
    clock_in.Init(sample_rate, static_cast<double>(store.Physical(core::ParamId::kIntBpm)), core::kPpqnValues[ppqn_raw]);
    clock_in.SetSource(static_cast<core::ClockSource>(store.Get(core::ParamId::kClockSource)));
    read_cycles = kali::Cycles::Now();
    stamps.Init();
    midi_uart.Init(&MidiInterrupt);
}

core::ClockView ClockBlock(int size, int latency, dsp::glitch::GridIn& grid, dsp::glitch::GateIn& freeze)
{
    using core::ParamId;
    const bool     gate  = hw.GetButton(kali::BUTTON_SYNC);
    const bool     frz   = hw.GetButton(kali::BUTTON_FREEZE);
    const uint32_t after = kali::Cycles::Now();

    // FREEZE (M6): a rise at its stamp (the middle of the block without one); a fall has
    // no stamp, so it lands on the block's first sample
    freeze = dsp::glitch::GateIn{};
    if(frz && !freeze_last)
    {
        uint32_t c;
        int      at = size / 2;
        if(stamps.First(1, read_cycles, after, c))
            at = size - static_cast<int>(static_cast<float>(after - c) / cycles_per_sample + 0.5f);
        freeze.press = at < 0 ? 0 : at >= size ? size - 1 : at;
    }
    else if(!frz && freeze_last)
        freeze.release = 0;
    freeze_last = frz;

    clock_in.SetSource(static_cast<core::ClockSource>(store.Get(ParamId::kClockSource)));
    if(gate && !gate_last)
    {
        uint32_t c;
        double   t = sample_now - 0.5 * size; // block-accurate: the middle of the block
        if(stamps.First(0, read_cycles, after, c))
            t = sample_now - static_cast<double>(after - c) / static_cast<double>(cycles_per_sample);
        clock_in.Sync(t);
    }
    gate_last   = gate;
    read_cycles = after;
    MidiBlock(after);

    const int32_t p = store.Get(ParamId::kClockPpqn);
    if(p != ppqn_raw)
    {
        ppqn_raw = p;
        clock_in.SetSyncPpqn(core::kPpqnValues[p], sample_now);
    }
    const int32_t b = store.Get(ParamId::kIntBpm);
    if(b != bpm_raw)
    {
        bpm_raw = b;
        tracker.SetInternalBpm(static_cast<double>(store.Physical(ParamId::kIntBpm)), sample_now);
    }
    const int32_t d = store.Get(ParamId::kClockDownbeat);
    if(d != downbeat_raw)
    {
        downbeat_raw = d;
        tracker.SetDownbeat(d);
    }
    clock_in.Advance(sample_now);
    grid.beat = tracker.BarBeatAt(sample_now - size);
    grid.spb  = tracker.SamplesPerBeat();
    grid.bar  = static_cast<int>(store.Get(ParamId::kBarLen));

    // OUT DELAY, or AUTO (plan C5): the audio's own delay behind Clock L, the engine's
    // latency (the oversampler and LOOKAHEAD) plus the block the output DMA holds.
    const int32_t dr    = store.Get(ParamId::kClockDelay);
    const double  delay = core::IsAuto(ParamId::kClockDelay, dr)
                              ? static_cast<double>(latency + size)
                              : static_cast<double>(store.Physical(ParamId::kClockDelay)) * 0.001 * static_cast<double>(fs);
    const int     bar   = grid.bar;
    const auto   div   = static_cast<core::ClockDiv>(store.Get(ParamId::kClockOut));
    clock_l_high = clock_out.Process(tracker, sample_now, div, bar, delay);
    hw.SetClockOut(kali::CLOCK_L, clock_l_high);

    core::ClockView v = core::MakeView(clock_in, sample_now, bar);
    v.delay_ms        = static_cast<float>(delay * 1000.0 / static_cast<double>(fs));
    sample_now += size;
    return v;
}

} // namespace pollen::app

// The gate jacks' edge stamps (kali::GateStamps): EXTI lines 13 and 14.
extern "C" void EXTI15_10_IRQHandler(void)
{
    pollen::app::GateStampsInterrupt();
}

void pollen::app::GateStampsInterrupt() { stamps.OnInterrupt(); }
