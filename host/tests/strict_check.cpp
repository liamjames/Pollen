// Compiled (not run) with the firmware's warning set: -Wdouble-promotion,
// -Wfloat-conversion, no exceptions, no RTTI. Instantiates every DSP block so
// their headers are checked as the module will build them.
#include "dsp/master/crossover.h"
#include "dsp/master/eq.h"

void StrictCheck(float* const* ch, float* const* l, float* const* m, float* const* h, int n)
{
    static pollen::dsp::Eq        eq;
    static pollen::dsp::Crossover xo;
    eq.Init();
    eq.SetTarget(pollen::dsp::EqSettings{});
    eq.Process(ch, 2, n);
    (void)eq.Response(1000.0f);
    xo.Init();
    xo.SetTarget(100.0f, 3000.0f);
    xo.Process(ch, l, m, h, 2, n);
}

#include "dsp/master/multiband.h"

void StrictCheckMultiband(float* l, float* r, int n)
{
    static pollen::dsp::Multiband mb;
    mb.Init();
    mb.SetTarget(pollen::dsp::MultibandSettings{});
    mb.Process(l, r, n);
    (void)mb.GainReductionDb(0);
}

#include "dsp/master/limiter.h"

void StrictCheckLimiter(float* l, float* r, int n)
{
    static pollen::dsp::Limiter lim;
    lim.Init();
    lim.Set(pollen::dsp::LimiterSettings{});
    lim.Process(l, r, n);
    (void)lim.Latency();
    (void)lim.TakeGainReductionDb();
    (void)lim.TakeOverRatio();
}

#include "dsp/master/saturator.h"

void StrictCheckSaturator(float* l, float* r, int n)
{
    static pollen::dsp::Saturator sat;
    sat.Init();
    sat.Set(pollen::dsp::SaturatorSettings{});
    sat.Process(l, r, n);
}

#include "dsp/engine.h"

void StrictCheckEngine(const float* const* in, float* const* out, int n)
{
    static pollen::Engine e;
    e.Init();
    e.Set(pollen::EngineParams{});
    pollen::EngineMeters m;
    e.Process(in, out, n, m);
    (void)e.Latency();
}

#include "core/boot.h"
#include "core/commands.h"
#include "core/engine_map.h"
#include "core/presets.h"
#include "core/settings.h"

namespace
{
struct StrictFlash
{
    static constexpr int kSectorSize = 4096, kSectors = 16;
    uint8_t              mem[kSectors * kSectorSize];
    const uint8_t*       Read(int s) const { return mem + s * kSectorSize; }
    bool                 Erase(int s)
    {
        for(int i = 0; i < kSectorSize; ++i)
            mem[s * kSectorSize + i] = 0xFF;
        return true;
    }
    bool Write(int s, int off, const uint8_t* d, int n)
    {
        for(int i = 0; i < n; ++i)
            mem[s * kSectorSize + off + i] &= d[i];
        return true;
    }
};
} // namespace

pollen::EngineParams StrictCheckCore(uint32_t now_ms)
{
    using namespace pollen::core;
    static StrictFlash          flash;
    static Storage<StrictFlash> storage(flash);
    static ParamStore           store;
    static CommandQueue<4>      queue;
    static ParamSet             set;
    static Autosave             autosave;
    const BootResult boot = PowerUp(storage, now_ms == 0, set);
    store.Apply(set);
    if(boot.notice != nullptr && boot.notice[0] == '\0')
        return pollen::EngineParams{};
    if(Command* c = queue.Begin())
    {
        c->values = set;
        LoadFactory(2, c->values);
        c->mask        = flag::kPreset;
        c->preset_slot = 3;
        queue.Commit();
    }
    queue.Drain(store);
    store.Step(ParamId::kLowGain, 1);
    store.Snapshot(set);
    if(autosave.Tick(now_ms, store.Edits()) && storage.SaveSettings(set))
        autosave.Saved();
    storage.SavePreset(0, set, 3);
    storage.LoadPreset(0, set);
    return ToEngine(set, KnobInputs{});
}

#include "core/meters.h"
#include "core/scope_ring.h"
#include "ui/ui.h"

namespace
{
struct StrictHost final : pollen::ui::UiHost
{
    int  n = 0;
    void InitAll() override { ++n; }
    bool LoadPreset(int slot, int) override { return slot > 0; }
    bool SavePreset(int slot) override { return slot > 8; }
    bool UserSlot(int, int& origin) const override
    {
        origin = 0;
        return false;
    }
};
} // namespace

const uint8_t* StrictCheckUi(uint32_t now, bool l, bool r, int ls, int rs, const pollen::EngineMeters& em,
                             const float* mono)
{
    using namespace pollen;
    static core::ParamStore                store;
    static StrictHost                      host;
    static ui::Ui                          u(store, host);
    static ui::InputModel                  input;
    static ui::Canvas                      canvas;
    static core::Seqlock<core::Meters>     meters;
    static core::MeterPublisher            pub;
    static core::ScopeRing<4096>           ring;
    static float                           fft[512];
    pub.Init(0.001f);
    pub.Block(em, 0.5f, meters);
    ring.Push(mono, 48);
    ring.Pop(fft, 512);
    ui::Event ev[ui::InputModel::kMaxEvents];
    ui::RawInput raw;
    raw.left_down   = l;
    raw.right_down  = r;
    raw.left_steps  = ls;
    raw.right_steps = rs;
    const int n     = input.Poll(now, raw, ev);
    for(int i = 0; i < n; ++i)
        u.Input(ev[i], now);
    core::Meters m;
    meters.Read(m);
    u.Draw(canvas, m, now);
    u.DrawBoot(canvas, now);
    return canvas.Data();
}

#include "dsp/analysis/spectrum.h"

float StrictCheckSpectrum(const float* x, int n)
{
    static pollen::dsp::Spectrum<> s;
    s.Init();
    s.SetFall(20.0f);
    s.SetAverage(5.0f);
    (void)s.Push(x, n);
    return s.Raw()[0] + s.Live()[1] + s.Average(2) + pollen::dsp::Spectrum<>::Read(s.Raw()[3], 3, 4.5f);
}

#include "core/clock.h"

bool StrictCheckClock(double t, int ppqn)
{
    static pollen::core::ClockTracker c;
    static pollen::core::ClockOut     out;
    c.Init(48000.0);
    c.SetPpqn(ppqn, t);
    c.SetInternalBpm(120.0, t);
    c.Edge(t);
    c.Advance(t + 48.0);
    const pollen::core::ClockView v = pollen::core::MakeView(c, t, 4);
    return out.Process(c, t, pollen::core::ClockDiv::kQuarter, 4, 0.0) && v.bpm > 0.0f;
}

#include "dsp/glitch/glitch.h"

void StrictCheckGlitch(float* l, float* r, int n, float* ring)
{
    static pollen::dsp::glitch::Glitch g;
    g.Init(48000.0f, ring, 1u << 10);
    g.Set(pollen::dsp::glitch::GlitchSettings{});
    g.Process(l, r, n, pollen::dsp::glitch::GridIn{}, pollen::dsp::glitch::GateIn{});
    (void)g.Playing();
}

#include "core/cv_sources.h"
#include "core/match.h"

float StrictCheckMatch(const float* diff, const bool* valid, float peak, float power, bool moving, uint32_t now)
{
    namespace m = pollen::core::match;
    static m::LimiterWindows w;
    static m::TargetHold     h;
    w.Push(peak, power);
    const m::ToneGains  g = m::FitTone(diff, valid, m::ToneBands{}, m::ToneGains{});
    const m::DriveTarget d = m::SolveLimitDrive(w, 9.0f, 12.0f, 4.0f, -1.0f, 80.0f);
    h.Tick(now, moving, true, d.drive);
    return static_cast<float>(g.tilt) + h.Value() + m::WidthTarget(0.2f, 0.3f) + m::InputGainTarget(-20.0f);
}

#include "core/target.h"

int StrictCheckTarget(const float* raw, float peak, float power)
{
    static pollen::core::TargetTaker tk;
    tk.Window(peak, power, 0.1f * power, power);
    tk.Frame(raw);
    const float gr[3] = {1.0f, 2.0f, 3.0f};
    tk.Gr(gr);
    const pollen::core::Target t = tk.Finish();
    uint8_t v[pollen::core::target::kPairs][4];
    pollen::core::target::Pack(t, v);
    pollen::core::target::Reader r;
    for(int k = 0; k < pollen::core::target::kPairs; ++k)
        r.Take(static_cast<uint16_t>(pollen::core::target::kId0 + k), v[k]);
    pollen::core::Target back;
    return r.Done(back) ? back.plr : 0;
}

#include "core/shift.h"

bool StrictCheckShift(bool down, float k3)
{
    static pollen::core::ParamStore st;
    static pollen::core::ShiftLayer sh;
    pollen::core::KnobInputs        k;
    k[pollen::core::kK3] = k3;
    sh.SetDown(down);
    return sh.Process(k, st);
}

#include "core/clock_source.h"
#include "core/midi.h"

int StrictCheckMidi(uint8_t byte, double now)
{
    static pollen::core::ParamStore   store;
    static pollen::core::MidiIn       midi;
    static pollen::core::midi::Parser parser;
    static pollen::core::ClockInput   clock;
    pollen::core::midi::Message       m;
    clock.Init(48000.0, 120.0, 4);
    clock.SetSource(pollen::core::ClockSource::kAuto);
    clock.SetSyncPpqn(4, now);
    clock.Sync(now);
    if(parser.Byte(byte, m))
        midi.Handle(m, store);
    clock.MidiClock(now);
    clock.MidiStart();
    clock.MidiContinue();
    clock.MidiStop();
    clock.MidiSongPosition(4);
    clock.Advance(now);
    midi.map.Learn(0, 1, pollen::core::ParamId::kLowGain);
    midi.Learning(false);
    return (midi.Next(m) ? 1 : 0) + midi.TakeProgram() + pollen::core::MakeView(clock, now, 4).beat;
}
