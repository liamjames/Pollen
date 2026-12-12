// Pollen DSP: when glitches start and stop (ROADMAP M6). Platform-free, header-only.
//
// Once a block, from the clock's grid (the beat at the block's first sample, counted
// from the downbeat, and the samples a beat), FREEZE's edges in the block, and the
// settings, the scheduler hands back what happens in the block and at which sample:
//
//   MOMENT     FREEZE starts a glitch (at the next QUANTISE line) that plays while it
//              is held; letting go ends it at once (decision G8). A tap shorter than
//              that still plays the slice once more: a glitch lasts at least two repeat
//              lengths (the slice as it passes, then one repeat).
//   ONE SHOT   each press starts a glitch of LENGTH at the next QUANTISE line; a press
//              while one plays starts a new one there.
//   QUANTISE   OFF (at once), GRID, BEAT or BAR lines (G10).
//   CHANCE     rolled once on each LENGTH line (G5): a hit starts a glitch of LENGTH on
//              the line, unless one plays, waits, or FREEZE is held.
//
// Times are absolute sample counts. The repeat length (GRID) and LENGTH are taken from
// the tempo when a glitch starts.
#pragma once

#include <cmath>
#include <cstdint>

namespace pollen::dsp::glitch
{
enum class Trigger : uint8_t
{
    kMoment,
    kOneShot,
};
enum class Quantise : uint8_t
{
    kOff,
    kGrid,
    kBeat,
    kBar,
};

struct ScheduleSettings
{
    double   grid_beats   = 0.25; // GRID: the repeat length (1/16)
    double   length_beats = 1.0;  // LENGTH: a ONE SHOT's or a CHANCE glitch's
    Trigger  trigger      = Trigger::kMoment;
    Quantise quantise     = Quantise::kGrid;
    float    chance       = 0.0f; // 0..1, per LENGTH line
};

struct GridIn
{
    double beat = 0.0;     // at the block's first sample, from the downbeat
    double spb  = 24000.0; // samples a beat
    int    bar  = 4;       // beats a bar
};

struct GateIn
{
    int press   = -1; // FREEZE's rising edge: its sample in the block, or -1
    int release = -1; // its falling edge
};

struct Event
{
    enum Kind : uint8_t
    {
        kStart,
        kStop,
    };
    int    at   = 0; // sample in the block
    Kind   kind = kStart;
    double rep  = 0.0; // kStart: the repeat length, samples
};

class Scheduler
{
  public:
    static constexpr int kMaxEvents = 6;
    static constexpr int64_t kOpen  = INT64_MAX;

    Scheduler() {}

    void Init(uint32_t seed = 0x9E3779B9u)
    {
        now_     = 0;
        held_    = waiting_ = playing_ = early_ = false;
        end_     = kOpen;
        line_    = INT64_MIN;
        rng_     = seed ? seed : 1u;
        starts_  = rolls_ = hits_ = 0;
    }

    // The block's events, in order; returns how many.
    int Block(const ScheduleSettings& s, const GridIn& g, const GateIn& gate, int n, Event* ev)
    {
        int        k   = 0;
        const auto add = [&](int at, Event::Kind kind, double rep) {
            if(k < kMaxEvents)
                ev[k++] = Event{at, kind, rep};
        };
        const double spb = g.spb > 1.0 ? g.spb : 1.0;
        const double q   = QuantiseBeats(s, g);

        if(gate.press >= 0)
        {
            const double b = g.beat + gate.press / spb;
            if(s.trigger == Trigger::kMoment)
                held_ = true;
            early_     = false;
            waiting_   = true;
            wait_from_ = b;
            wait_at_   = gate.press;
            wait_beat_ = q > 0.0 ? Ceil(b / q) * q : b;
            wait_len_  = s.trigger == Trigger::kOneShot ? s.length_beats * spb : -1.0;
        }
        if(gate.release >= 0 && s.trigger == Trigger::kMoment)
        {
            held_ = false;
            if(waiting_)
                early_ = true;
            else if(playing_)
            {
                const int64_t at  = now_ + gate.release;
                const int64_t min = start_ + 2 * Round(rep_);
                end_              = at > min ? at : min;
            }
        }

        // a waiting trigger, on its line
        if(waiting_)
        {
            if(q > 0.0 && wait_beat_ - g.beat > q + 1e-9)
                wait_beat_ = Ceil(g.beat / q) * q; // the grid jumped back: the next line
            double off = q > 0.0 ? (wait_beat_ - g.beat) * spb : static_cast<double>(wait_at_);
            int    at  = static_cast<int>(std::ceil(off - 1e-6));
            if(at < 0)
                at = 0;
            if(gate.press >= 0 && at < gate.press)
                at = gate.press;
            if(at < n)
            {
                waiting_ = false;
                const double rep = s.grid_beats * spb;
                double       len = wait_len_;
                if(early_)
                    len = 2.0 * rep;
                Start(at, rep, len, add);
            }
        }

        // CHANCE: a roll on each LENGTH line in the block
        if(s.length_beats > 0.0)
        {
            const double  L     = s.length_beats;
            const int64_t first = static_cast<int64_t>(Ceil(g.beat / L - 1e-9));
            const double  end_b = g.beat + n / spb;
            if(line_ != INT64_MIN && first < line_ - 1)
                line_ = first - 1; // the grid jumped back
            for(int64_t li = first; static_cast<double>(li) * L < end_b; ++li)
            {
                if(li <= line_)
                    continue;
                line_ = li;
                if(s.chance <= 0.0f || held_ || waiting_)
                    continue;
                int at = static_cast<int>(std::ceil((static_cast<double>(li) * L - g.beat) * spb - 1e-6));
                at     = at < 0 ? 0 : at >= n ? n - 1 : at;
                if(playing_ && now_ + at < end_)
                    continue;
                ++rolls_;
                if(Random() < s.chance)
                {
                    ++hits_;
                    Start(at, s.grid_beats * spb, L * spb, add);
                }
            }
        }

        // the end, if it falls in the block
        if(playing_ && end_ != kOpen && end_ < now_ + n)
        {
            const int at = end_ < now_ ? 0 : static_cast<int>(end_ - now_);
            add(at, Event::kStop, 0.0);
            playing_ = false;
            end_     = kOpen;
            // a start later in the same block (ONE SHOT end and a CHANCE line) comes after
        }

        Sort(ev, k);
        now_ += n;
        return k;
    }

    // The glitch ended early (the recorder's length): a held FREEZE stays held, so CHANCE
    // waits for its release, which then does nothing.
    void Stop()
    {
        playing_ = false;
        end_     = kOpen;
    }

    bool     Held() const { return held_; }
    bool     Waiting() const { return waiting_; }
    bool     Playing() const { return playing_; }
    uint32_t Starts() const { return starts_; }
    uint32_t Rolls() const { return rolls_; }
    uint32_t Hits() const { return hits_; }
    int64_t  Now() const { return now_; }
    // The beat a waiting trigger starts on, and the beat it was pressed on.
    double WaitBeat() const { return wait_beat_; }
    double WaitFrom() const { return wait_from_; }

    static double QuantiseBeats(const ScheduleSettings& s, const GridIn& g)
    {
        switch(s.quantise)
        {
            case Quantise::kOff: return 0.0;
            case Quantise::kGrid: return s.grid_beats;
            case Quantise::kBeat: return 1.0;
            case Quantise::kBar: return static_cast<double>(g.bar < 1 ? 1 : g.bar);
        }
        return 0.0;
    }

  private:
    template <typename Add>
    void Start(int at, double rep, double len, Add& add)
    {
        add(at, Event::kStart, rep);
        playing_ = true;
        start_   = now_ + at;
        rep_     = rep;
        end_     = len > 0.0 ? start_ + Round(len) : (held_ ? kOpen : start_ + 2 * Round(rep));
        ++starts_;
    }

    static double  Ceil(double x) { return std::ceil(x - 1e-9); }
    static int64_t Round(double x) { return static_cast<int64_t>(std::floor(x + 0.5)); }

    static void Sort(Event* ev, int k)
    {
        for(int i = 1; i < k; ++i)
            for(int j = i; j > 0 && (ev[j].at < ev[j - 1].at || (ev[j].at == ev[j - 1].at && ev[j].kind == Event::kStop
                                                                   && ev[j - 1].kind == Event::kStart));
                --j)
            {
                const Event t = ev[j];
                ev[j]         = ev[j - 1];
                ev[j - 1]     = t;
            }
    }

    float Random()
    {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
    }

    int64_t  now_ = 0, start_ = 0, end_ = kOpen, line_ = INT64_MIN;
    double   rep_ = 0.0, wait_beat_ = 0.0, wait_from_ = 0.0, wait_len_ = -1.0;
    int      wait_at_ = 0;
    bool     held_ = false, waiting_ = false, playing_ = false, early_ = false;
    uint32_t rng_ = 1u, starts_ = 0, rolls_ = 0, hits_ = 0;
};

} // namespace pollen::dsp::glitch
