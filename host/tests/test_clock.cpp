// Clock tracker (ROADMAP M5): synthetic clocks read as the firmware reads them, once a
// 48-sample block (D1: block-accurate), through core::ClockTracker.
//
// Done when: lock within 2 beats; grid error under 0.5 ms against a steady clock over
// 10 minutes; a stray pulse (a SYNC press merged into the clock) moves the tempo by no
// more than 0.5%; HOLD keeps the tempo when the clock stops.
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>
#include "core/clock.h"
#include "test.h"

using namespace pollen::core;

namespace
{
constexpr double kFs    = 48000.0;
constexpr int    kBlock = 48;

// A gate signal: pulses (start times and widths) OR'd with presses (start, length).
struct Signal
{
    std::vector<double> t, w;          // pulses
    std::vector<double> press, press_len;
    std::vector<double> beat;          // each pulse's true position in beats (for the grid error)
    std::vector<double> ideal;         // each pulse's time before any jitter
};

// A clock at a tempo that may change: bpm(t in s). Pulses 50% duty, or `width` samples.
template <typename F>
Signal Clock(F bpm, int ppqn, double seconds, double start = 0.1, double width = -1.0)
{
    Signal s;
    double t = start * kFs;
    int    k = 0;
    while(t < seconds * kFs)
    {
        const double p = 60.0 * kFs / (bpm(t / kFs) * ppqn);
        s.t.push_back(t);
        s.ideal.push_back(t);
        s.w.push_back(width > 0 ? width : 0.5 * p);
        s.beat.push_back(static_cast<double>(k) / ppqn);
        t += p;
        ++k;
    }
    return s;
}

struct Run
{
    double lock_beats   = -1;  // beats from the first pulse to the pulse that locked
    double max_err_ms   = 0;   // the grid against the true pulses, after `settle` beats
    double rms_err_ms   = 0;
    double max_bpm_dev  = 0;   // %, against the true tempo, after `settle` beats
    int    relocks      = 0;   // LOCKED -> LOCKING
    int    holds        = 0;
    std::vector<double> out_rises; // Clock L rising edges (samples)
};

struct Opts
{
    bool          stamps = true; // EXTI timestamps (D1); false: block-accurate, the block's middle
    double        settle = 2.0;  // beats before the grid error and tempo are checked
    ClockDiv      div    = ClockDiv::kOff;
    double        delay  = 0.0; // samples
    ClockTracker* keep   = nullptr;
};

// Runs the gate through the tracker block by block, as the firmware does: the gate is
// read at each block's start; a rising edge is passed with its EXTI timestamp (the
// first rise since the last read) or, without stamps, the middle of the block. The grid
// error is measured at every true pulse (before jitter) with the grid as it stood when
// the pulse happened, before the tracker heard of it.
template <typename F>
Run Play(const Signal& s, int ppqn, double seconds, F true_bpm, const Opts& o = Opts())
{
    ClockTracker  local;
    ClockTracker& c = o.keep ? *o.keep : local;
    c.Init(kFs);
    c.SetPpqn(ppqn, 0.0);
    ClockOut   out;
    Run        r;
    size_t     pi = 0, pk = 0, qi = 0, ri = 0, rq = 0;
    bool       last = false, out_last = false;
    double     e2 = 0;
    int        n_err = 0;
    bool       have_k0 = false;
    double     k0      = 0;
    ClockState prev    = c.State();
    const int64_t blocks = static_cast<int64_t>(seconds * kFs / kBlock);
    for(int64_t b = 0; b < blocks; ++b)
    {
        const double B = static_cast<double>(b * kBlock);
        while(pi < s.t.size() && s.t[pi] + s.w[pi] <= B)
            ++pi;
        bool high = pi < s.t.size() && s.t[pi] <= B;
        while(qi < s.press.size() && s.press[qi] + s.press_len[qi] <= B)
            ++qi;
        high = high || (qi < s.press.size() && s.press[qi] <= B);
        // the first rise since the last read: the earliest pulse or press start in it
        double stamp = 1e300;
        while(ri < s.t.size() && s.t[ri] <= B)
        {
            if(s.t[ri] > B - kBlock)
                stamp = std::min(stamp, s.t[ri]);
            ++ri;
        }
        while(rq < s.press.size() && s.press[rq] <= B)
        {
            if(s.press[rq] > B - kBlock)
                stamp = std::min(stamp, s.press[rq]);
            ++rq;
        }
        if(high && !last)
            c.Edge(o.stamps && stamp < 1e300 ? std::round(stamp) : B - kBlock / 2);
        last = high;
        c.Advance(B);

        const ClockState st = c.State();
        if(prev == ClockState::kLocked && st == ClockState::kLocking)
            ++r.relocks;
        if(prev != ClockState::kHold && st == ClockState::kHold)
            ++r.holds;
        if(r.lock_beats < 0 && st == ClockState::kLocked)
        {
            size_t j = 0;
            while(j + 1 < s.t.size() && s.t[j + 1] <= B)
                ++j;
            r.lock_beats = s.beat[j] - s.beat[0];
        }
        prev = st;

        const bool lvl = out.Process(c, B, o.div, 4, o.delay);
        if(lvl && !out_last)
            r.out_rises.push_back(B);
        out_last = lvl;

        for(; pk < s.ideal.size() && s.ideal[pk] < B + kBlock; ++pk)
        {
            if(s.ideal[pk] < B || r.lock_beats < 0 || s.beat[pk] - s.beat[0] < o.settle)
                continue;
            const double x = c.BeatAt(s.ideal[pk]) * ppqn;
            const double k = s.beat[pk] * ppqn;
            if(!have_k0)
            {
                k0      = std::round(x - k);
                have_k0 = true;
            }
            const double p   = 60.0 * kFs / (true_bpm(s.ideal[pk] / kFs) * ppqn);
            const double err = (x - (k + k0)) * p * 1000.0 / kFs;
            r.max_err_ms     = std::max(r.max_err_ms, std::fabs(err));
            e2 += err * err;
            ++n_err;
            const double dev = 100.0 * std::fabs(c.Bpm() / true_bpm(s.ideal[pk] / kFs) - 1.0);
            r.max_bpm_dev    = std::max(r.max_bpm_dev, dev);
        }
    }
    r.rms_err_ms = n_err ? std::sqrt(e2 / n_err) : 0;
    return r;
}

auto Steady(double bpm)
{
    return [bpm](double) { return bpm; };
}

// ±j ms uniform jitter on every pulse; the true beats stay where the clock meant them.
void Jitter(Signal& s, double ms, unsigned seed)
{
    std::mt19937                           rng(seed);
    std::uniform_real_distribution<double> u(-ms, ms);
    for(double& t : s.t)
        t += u(rng) * kFs / 1000.0;
}
} // namespace

TEST(clock_steady_locks_and_holds_the_grid)
{
    // 10 minutes each; 2 beats to settle (the lock criterion), then every pulse checked.
    // With EXTI stamps (D1), and, for the record, with the gate read once a block.
    for(int ppqn : {1, 4, 24})
        for(double bpm : {90.0, 120.0, 174.0})
        {
            const Signal s = Clock(Steady(bpm), ppqn, 600.0);
            const Run    r = Play(s, ppqn, 600.0, Steady(bpm));
            Opts         blk;
            blk.stamps     = false;
            const Run    q = Play(s, ppqn, 600.0, Steady(bpm), blk);
            METRIC("clock steady PPQN %d %.0f BPM: locked after %.2f beats, grid error max %.3f ms rms %.3f ms, "
                   "tempo max %.3f%% off, re-locks %d; block-accurate: grid error max %.3f ms rms %.3f ms",
                   ppqn, bpm, r.lock_beats, r.max_err_ms, r.rms_err_ms, r.max_bpm_dev, r.relocks, q.max_err_ms,
                   q.rms_err_ms);
            CHECK(r.lock_beats >= 0 && r.lock_beats <= 2.0);
            CHECK(r.max_err_ms < 0.5);
            CHECK(r.relocks == 0 && q.relocks == 0);
        }
}

TEST(clock_jitter)
{
    // ±2 ms on every pulse (rms 1.155 ms): the grid against the beats the clock meant.
    for(int ppqn : {1, 4, 24})
    {
        Signal s = Clock(Steady(120.0), ppqn, 600.0);
        Jitter(s, 2.0, 7u + static_cast<unsigned>(ppqn));
        ClockTracker c;
        Opts         o;
        o.settle       = 4.0;
        o.keep         = &c;
        const Run    r = Play(s, ppqn, 600.0, Steady(120.0), o);
        METRIC("clock ±2 ms jitter PPQN %d: grid error max %.3f ms rms %.3f ms (input rms 1.155 ms), tempo max %.3f%% "
               "off, jitter reads %.2f ms, re-locks %d",
               ppqn, r.max_err_ms, r.rms_err_ms, r.max_bpm_dev, c.JitterMs(), r.relocks);
        // One edge a beat (PPQN 1) carries little to average: the grid there is about as
        // steady as the clock. Faster clocks average it well down.
        CHECK(r.rms_err_ms < (ppqn == 1 ? 1.3 : ppqn == 4 ? 0.75 : 0.4));
        CHECK(r.max_bpm_dev < 0.5);
        CHECK(r.relocks == 0);
    }
}

TEST(clock_drift)
{
    // Tempo that moves: an analog clock wandering ±3% (a 20 s cycle), and a DAW's tempo
    // automation, 110 -> 130 BPM over 30 s then held (two sharp turns), and 100 -> 140
    // BPM over a minute and straight back down. The grid predicts each pulse from the
    // ones before, so a slow clock (one edge a beat) that keeps changing is followed less
    // closely than a fast one.
    struct Case
    {
        const char* name;
        double (*bpm)(double);
        double max_err[3]; // PPQN 1, 4, 24 (ms)
    };
    static const Case cases[] = {
        {"wander ±3%", [](double t) { return 120.0 * (1.0 + 0.03 * std::sin(2.0 * M_PI * t / 20.0)); }, {6.0, 1.0, 0.25}},
        {"ramp 110-130 in 30 s", [](double t) { return t < 10.0 ? 110.0 : t < 40.0 ? 110.0 + 20.0 * (t - 10.0) / 30.0 : 130.0; },
         {6.0, 1.0, 0.25}},
        {"ramp 100-140-100 in 2 min",
         [](double t) { return t < 60.0 ? 100.0 + 40.0 * t / 60.0 : 140.0 - 40.0 * (t - 60.0) / 60.0; },
         {6.0, 1.0, 0.25}},
    };
    for(const Case& k : cases)
        for(int i = 0; i < 3; ++i)
        {
            const int    ppqn = i == 0 ? 1 : i == 1 ? 4 : 24;
            const Signal s    = Clock(k.bpm, ppqn, 120.0);
            Opts         o;
            o.settle       = 4.0;
            ClockTracker c;
            o.keep         = &c;
            const Run r    = Play(s, ppqn, 120.0, k.bpm, o);
            METRIC("clock %s, PPQN %d: grid error max %.3f ms rms %.3f ms, tempo max %.3f%% off, refits %u, "
                   "re-locks %d",
                   k.name, ppqn, r.max_err_ms, r.rms_err_ms, r.max_bpm_dev, c.Refits(), r.relocks);
            CHECK(r.max_err_ms < k.max_err[i]);
        }
}

TEST(clock_stray_presses)
{
    // SYNC presses merged into a running clock (one jack, one input): 60-150 ms presses
    // every 2-5 s for 10 minutes. Each adds an edge (if the clock was low) and swallows
    // the pulses under it.
    for(int ppqn : {1, 4, 24})
    {
        Signal       s = Clock(Steady(120.0), ppqn, 600.0);
        std::mt19937 rng(11u + static_cast<unsigned>(ppqn));
        std::uniform_real_distribution<double> gap(2.0, 5.0), len(0.06, 0.15);
        for(double t = 4.0; t < 598.0; t += gap(rng))
        {
            s.press.push_back(t * kFs);
            s.press_len.push_back(len(rng) * kFs);
        }
        ClockTracker c;
        Opts         o;
        o.keep         = &c;
        const Run    r = Play(s, ppqn, 600.0, Steady(120.0), o);
        METRIC("clock with %zu SYNC presses PPQN %d: tempo max %.3f%% off, grid error max %.3f ms, strays %u, "
               "re-locks %d",
               s.press.size(), ppqn, r.max_bpm_dev, r.max_err_ms, c.Strays(), r.relocks);
        CHECK(r.max_bpm_dev <= 0.5);
        CHECK(r.relocks == 0);
    }
}

TEST(clock_dropouts)
{
    // 5% of pulses missing, plus a 1.5 s gap (short of HOLD's 2 s).
    for(int ppqn : {4, 24})
    {
        Signal       full = Clock(Steady(120.0), ppqn, 300.0), s;
        std::mt19937 rng(3);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        for(size_t i = 0; i < full.t.size(); ++i)
        {
            const double sec = full.t[i] / kFs;
            if((sec > 2.0 && u(rng) < 0.05) || (sec > 100.0 && sec < 101.5))
                continue;
            s.t.push_back(full.t[i]);
            s.ideal.push_back(full.ideal[i]);
            s.w.push_back(full.w[i]);
            s.beat.push_back(full.beat[i]);
        }
        const Run r = Play(s, ppqn, 300.0, Steady(120.0));
        METRIC("clock with dropouts PPQN %d: grid error max %.3f ms, tempo max %.3f%% off, re-locks %d, holds %d",
               ppqn, r.max_err_ms, r.max_bpm_dev, r.relocks, r.holds);
        CHECK(r.max_err_ms < 0.5);
        CHECK(r.relocks == 0 && r.holds == 0);
    }
}

TEST(clock_stops_holds_and_restarts)
{
    // 128 BPM at 4 PPQN for 20 s, stopped for 6 s, then restarted at 128 on a new bar.
    Signal a = Clock(Steady(128.0), 4, 20.0), b = Clock(Steady(128.0), 4, 40.0, 26.0);
    ClockTracker c;
    c.Init(kFs);
    c.SetPpqn(4, 0.0);
    bool         last = false;
    double       held_bpm = 0, hold_at = -1, relock_at = -1;
    ClockState   prev = c.State();
    double       beat_at_restart = -1;
    for(double B = 0; B < 40.0 * kFs; B += kBlock)
    {
        const Signal& s  = B < 23.0 * kFs ? a : b;
        bool high = false;
        for(size_t k = 0; k < s.t.size() && s.t[k] <= B; ++k)
            if(B < s.t[k] + s.w[k])
            {
                high = true;
                break;
            }
        if(high && !last)
            c.Edge(B - kBlock / 2);
        last = high;
        c.Advance(B);
        if(prev != ClockState::kHold && c.State() == ClockState::kHold)
        {
            hold_at  = B / kFs;
            held_bpm = c.Bpm();
        }
        if(prev == ClockState::kHold && c.State() != ClockState::kHold && relock_at < 0)
            relock_at = B / kFs;
        if(beat_at_restart < 0 && B >= b.t[0] + 0.25 * kFs && c.State() == ClockState::kLocked)
            beat_at_restart = c.BeatAt(b.t[0]);
        prev = c.State();
        if(c.State() == ClockState::kHold)
            CHECK(std::fabs(c.Bpm() - held_bpm) < 1e-9); // HOLD keeps the tempo
    }
    METRIC("clock stopped at 20 s: HOLD at %.2f s at %.3f BPM (128 true); restarted at 26 s: LOCKING at %.2f s, "
           "the first new pulse is beat %.3f",
           hold_at, held_bpm, relock_at, beat_at_restart);
    CHECK(hold_at > 21.9 && hold_at < 22.1);
    CHECK(std::fabs(held_bpm / 128.0 - 1.0) < 0.001);
    CHECK(relock_at >= 26.0 && relock_at < 26.6);
    CHECK(std::fabs(beat_at_restart) < 0.01); // a restarted clock starts a new bar
    CHECK(c.State() == ClockState::kLocked);
}

TEST(clock_tempo_change)
{
    // 120 -> 140 BPM at once (a new song): followed within a beat at 24 PPQN.
    auto step = [](double t) { return t < 30.0 ? 120.0 : 140.0; };
    for(int ppqn : {1, 4, 24})
    {
        const Signal s = Clock(step, ppqn, 40.0);
        ClockTracker c;
        c.Init(kFs);
        c.SetPpqn(ppqn, 0.0);
        bool   last = false;
        size_t pi   = 0;
        double settled = -1, change = -1;
        for(double B = 0; B < 40.0 * kFs; B += kBlock)
        {
            while(pi < s.t.size() && s.t[pi] + s.w[pi] <= B)
                ++pi;
            const bool high = pi < s.t.size() && s.t[pi] <= B;
            if(high && !last)
                c.Edge(B - kBlock / 2);
            last = high;
            c.Advance(B);
            if(change < 0)
            {
                for(size_t k = 0; k < s.t.size(); ++k)
                    if(s.t[k] >= 30.0 * kFs)
                    {
                        change = s.t[k];
                        break;
                    }
            }
            if(B > change && settled < 0 && c.State() == ClockState::kLocked && std::fabs(c.Bpm() / 140.0 - 1.0) < 0.01)
                settled = (B - change) * 140.0 / (60.0 * kFs);
            if(settled >= 0 && B > change + 2.0 * kFs)
                break;
        }
        METRIC("clock 120 -> 140 BPM PPQN %d: within 1%% after %.2f beats", ppqn, settled);
        CHECK(settled >= 0);
        if(ppqn == 24)
            CHECK(settled <= 1.0);
    }
}

TEST(clock_taps)
{
    // Taps on SYNC with nothing patched, ±15 ms by hand, at 24 PPQN: the internal tempo.
    ClockTracker c;
    c.Init(kFs, 100.0);
    c.SetPpqn(24, 0.0);
    std::mt19937                           rng(5);
    std::uniform_real_distribution<double> u(-0.015, 0.015);
    double                                 t = 1.0;
    double                                 last_tap = 0;
    for(int i = 0; i < 8; ++i, t += 0.5)
    {
        const double tt = (t + u(rng)) * kFs;
        c.Advance(tt);
        c.Edge(tt);
        last_tap = tt;
    }
    METRIC("clock taps at 120 BPM (±15 ms) at PPQN 24: %.2f BPM, state %d, taps %u", c.Bpm(), int(c.State()), c.Taps());
    CHECK(c.State() == ClockState::kNoClock);
    CHECK(std::fabs(c.Bpm() - 120.0) < 2.0);
    CHECK(c.Taps() == 7);
    CHECK(std::fabs(c.BeatAt(last_tap) - 7.0) < 1e-9); // the first tap was beat 0 of a bar
    c.Advance(last_tap + 3.0 * kFs); // and it carries on after the taps stop
    CHECK(c.State() == ClockState::kNoClock);
    CHECK(std::fabs(c.Bpm() - 120.0) < 2.0);

    // INT BPM moves the internal tempo, and takes HOLD back to it.
    c.SetInternalBpm(90.0, last_tap + 3.0 * kFs);
    CHECK(std::fabs(c.Bpm() - 90.0) < 1e-9);

    // With PPQN 1 a tap is a clock pulse: it locks.
    ClockTracker one;
    one.Init(kFs);
    one.SetPpqn(1, 0.0);
    for(int i = 0; i < 4; ++i)
        one.Edge((1.0 + 0.5 * i) * kFs);
    CHECK(one.State() == ClockState::kLocked);
    CHECK(std::fabs(one.Bpm() - 120.0) < 0.01);
}

TEST(clock_out_is_retimed)
{
    // 24 PPQN in, 1/16 out: one rise every 125 ms, none doubled or missed over a minute,
    // ±2 ms jitter in, and DELAY moves them later.
    Signal s = Clock(Steady(120.0), 24, 60.0);
    Jitter(s, 2.0, 9u);
    for(double delay_ms : {0.0, 10.0})
    {
        Opts      o;
        o.div     = ClockDiv::kSixteenth;
        o.delay   = delay_ms * kFs / 1000.0;
        const Run r = Play(s, 24, 60.0, Steady(120.0), o);
        double    worst = 0;
        for(size_t i = 1; i < r.out_rises.size(); ++i)
            if(r.out_rises[i] >= 2.0 * kFs)
                worst = std::max(worst, std::fabs((r.out_rises[i] - r.out_rises[i - 1]) - 6000.0));
        // where the rises sit against the true 16ths (after the 0.1 s start)
        double off = 0;
        int    m   = 0;
        for(double x : r.out_rises)
            if(x > 5.0 * kFs)
            {
                const double rel = std::fmod(x - 0.1 * kFs, 6000.0);
                off += rel > 3000.0 ? rel - 6000.0 : rel;
                ++m;
            }
        off = off / m * 1000.0 / kFs;
        METRIC("clock out 1/16 from 24 PPQN ±2 ms, DELAY %.0f ms: %zu rises, spacing within %.2f ms of 125, "
               "mean %.2f ms after the true 16th",
               delay_ms, r.out_rises.size(), worst * 1000.0 / kFs, off);
        CHECK(worst <= kBlock * 1.01);       // one block's resolution
        CHECK(r.out_rises.size() >= 476 && r.out_rises.size() <= 480); // 60 s of 16ths, from the lock
        CHECK(std::fabs(off - delay_ms) < 1.0);
    }
}

TEST(clock_downbeat_moves_the_bar)
{
    // Plan C4: DOWNBEAT moves beat 1 by whole beats; the beat grid stays; Clock L's bar
    // pulse follows it without a pulse at the jump; a new lock puts it back to 0.
    ClockTracker c;
    ClockOut     out;
    c.Init(kFs);
    c.SetPpqn(1, 0.0);
    const double spb = 0.5 * kFs; // 120 BPM, a pulse a beat
    double       next = 0.1 * kFs;
    std::vector<double> rises;
    bool                was = false;
    int                 beat_at_lock = -1, beat_moved = -1;
    uint32_t            locks_before = 0;
    for(double t = 0; t < 20.0 * kFs; t += kBlock)
    {
        if(t >= 8.0 * kFs && t < 8.0 * kFs + kBlock)
        {
            beat_at_lock = c.BeatInBar(t, 4);
            c.SetDownbeat(1); // beat 1 a beat later: the bar reads one beat earlier
            beat_moved = c.BeatInBar(t, 4);
        }
        if(t >= 12.0 * kFs && t < 12.0 * kFs + kBlock)
            locks_before = c.Locks();
        const bool stopped = t >= 12.0 * kFs && t < 15.0 * kFs; // a stop: HOLD, then a new lock
        while(next < t + kBlock)
        {
            if(!stopped)
                c.Edge(next);
            next += spb;
        }
        c.Advance(t);
        const bool hi = out.Process(c, t, ClockDiv::kBar, 4, 0.0);
        if(hi && !was)
            rises.push_back(t);
        was = hi;
    }
    // bar pulses: every 2 s from the lock; after the move at 8 s, the next one 0.5 s later
    // than it would have been, and none at the move itself
    int    at_move = 0;
    double after   = 0;
    for(double r : rises)
    {
        if(r > 8.0 * kFs && r < 8.0 * kFs + 4 * kBlock)
            ++at_move;
        if(r > 8.0 * kFs && after == 0)
            after = r;
    }
    const double moved_s = (after - 0.1 * kFs) / kFs;
    METRIC("clock DOWNBEAT +1: beat %d reads %d; first bar pulse after the move at %.3f s (bars at 0.1 + 2k s), "
           "pulses at the move %d; DOWNBEAT after a new lock %d (locks %u -> %u)",
           beat_at_lock, beat_moved, moved_s + 0.1, at_move, c.Downbeat(), locks_before, c.Locks());
    CHECK(beat_moved == (beat_at_lock + 3) % 4);
    CHECK(at_move == 0);
    CHECK(std::fabs(std::fmod(moved_s, 2.0) - 0.5) < 0.002); // a beat after the old bar line
    CHECK(c.Locks() == locks_before + 1 && c.Downbeat() == 0);
}
