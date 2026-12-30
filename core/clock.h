// Pollen core: the clock tracker (ARCHITECTURE.md, Clock tracker). Platform-free.
//
// Edges in (sample times of the gate's rising edges on SYNC), a tempo and a beat grid
// out. The grid is a straight line, beat = anchor_beat + (t - anchor_t) / samples per
// beat, which the tracker moves as edges arrive:
//
//   - Acquiring (from NO CLOCK or HOLD): the first edge is beat 1 of a bar. The second
//     gives an interval: in the tempo range at the set PPQN, it is a clock (LOCKING);
//     slower than that but a tempo as one beat a press, it is a tap (with PPQN 1 a tap
//     and a clock are the same thing). LOCKED once there are a few intervals (2 at PPQN
//     1, 5 at 24) and the newest agrees with their median (within 25%).
//   - LOCKED: a tracker of each pulse's time, the period and the period's change (a
//     PLL of degree 2, so a tempo ramp is followed without lag). Each edge is matched to
//     the nearest predicted pulse; one close to it (6 times the jitter so far, at least
//     0.5 ms or 1% of a pulse) moves the grid, anything else (a SYNC press merged into the
//     clock, a bounce) is a stray and ignored. The gains start as a least-squares
//     parabola through every pulse since the lock, so the tempo settles in a few pulses,
//     and settle at a memory that depends on PPQN (fast pulses carry more timing noise
//     for their length). Residuals that lean one way (a ramp starting or ending) start
//     the fit again from a few pulses.
//   - Re-lock, keeping the bar position, when the clock has clearly changed: 3 strays in
//     a row (a jump in tempo or phase), half of the last 8 edges strays (the tempo
//     doubled) or pulses skipped 4 times running (it halved).
//   - HOLD: no edge for 2 s. The grid keeps the last tempo and freewheels.
//   - NO CLOCK: the internal tempo (INT BPM, or taps), which is also where a tap or an
//     INT BPM change takes the grid from HOLD.
//
// Times are doubles in samples: exact to well under a sample for years at 48 kHz.
// The firmware stamps each edge with the cycle counter in an interrupt (D1); without a
// stamp, the caller passes the middle of the block the gate rose in (within half a block).
#pragma once
#include <cmath>
#include <cstdint>

namespace pollen::core
{
enum class ClockState : uint8_t
{
    kNoClock, // the internal tempo
    kLocking, // edges arriving, not yet trusted
    kLocked,
    kHold, // the clock stopped: the last tempo, freewheeling
};

inline constexpr int kPpqnValues[] = {1, 2, 4, 8, 24}; // the PPQN parameter's values

// CLK OUT: what Clock L carries, as the parameter's raw values.
enum class ClockDiv : int32_t
{
    kOff,
    kBar,
    kHalfNote,
    kQuarter,
    kEighth,
    kSixteenth,
    kThirtySecond,
    kPulse, // the input's own rate (PPQN), re-timed
};

class ClockTracker
{
  public:
    static constexpr double kHoldSeconds     = 2.0;
    static constexpr double kMinBpm          = 40.0;
    static constexpr double kMaxBpm          = 300.0;
    static constexpr double kWindow          = 0.3;  // of a pulse: the most an edge may miss its prediction by
    static constexpr double kWindowMs        = 0.5;  // the least
    static constexpr double kAgree           = 0.25; // LOCKING -> LOCKED: an interval this close to the median
    static constexpr int    kHistory         = 5;
    static constexpr int    kStraysToRelock  = 3;
    static constexpr int    kLog             = 12; // edges remembered for the CLOCK page
    static constexpr int    kRefit           = 6;  // a turn in tempo: the fit starts again from this many pulses
    static constexpr double kLeanMs          = 0.05;

    ClockTracker() {}

    void Init(double fs, double int_bpm = 120.0)
    {
        fs_      = fs;
        state_   = ClockState::kNoClock;
        int_spb_ = SpbFromBpm(int_bpm);
        spb_     = int_spb_;
        anchor_t_ = anchor_beat_ = 0.0;
        acq_n_ = raw_n_ = raw_head_ = strays_run_ = 0;
        tapping_ = false;
        jit2_    = 0.0;
        log_n_ = log_head_ = 0;
        pulses_ = strays_ = taps_ = refits_ = locks_ = locates_ = 0;
        downbeat_  = 0;
        last_edge_ = -1e18;
    }

    // DOWNBEAT (plan C4): Kali has no reset input, so beat 1 is the first pulse after a
    // stop; this moves it by whole beats. The beat grid stays; only the bar moves. Back to
    // 0 at each new lock (Locks() counts them, for the main loop to clear the setting).
    void SetDownbeat(int beats) { downbeat_ = beats; }
    int  Downbeat() const { return downbeat_; }

    // PPQN: pulses a beat. The pulse period stays, so the beat tempo moves; a lock is
    // taken again from the next edges, keeping the bar position.
    void SetPpqn(int ppqn, double now)
    {
        if(ppqn < 1 || ppqn == ppqn_)
            return;
        const bool clocked = state_ == ClockState::kLocked || state_ == ClockState::kLocking;
        if(clocked)
            Reanchor(now, Clamp(spb_ / ppqn_ * ppqn));
        ppqn_  = ppqn;
        acq_n_ = 0;
        if(clocked)
        {
            prior_  = ClockState::kHold;
            state_  = ClockState::kLocking;
            relock_ = true;
        }
    }

    // Another input takes over (core/clock_source.h), at `ppqn`: the grid holds its tempo
    // until the new clock locks, which starts a new bar. taps: slow edges set the tempo.
    void Restart(int ppqn, bool taps)
    {
        ppqn_    = ppqn;
        taps_on_ = taps;
        acq_n_   = 0;
        tapping_ = false;
        relock_  = false;
        if(state_ == ClockState::kLocking)
            state_ = prior_;
        if(state_ == ClockState::kLocked)
            state_ = ClockState::kHold;
    }

    // The edge just given to Edge(), at t, is pulse `pulse` of the song (MIDI's Start: 0). The
    // grid moves there at once; a lock that took the edge stands, else one is taken from it.
    void Locate(double t, int64_t pulse)
    {
        downbeat_ = 0;
        ++locks_; // a new bar: DOWNBEAT back to 0
        ++locates_;
        if(state_ == ClockState::kLocked && strays_run_ == 0)
        {
            last_k_ = pulse;
            Grid();
            return;
        }
        if(state_ == ClockState::kLocked)
        {
            prior_ = ClockState::kHold;
            state_ = ClockState::kLocking;
        }
        anchor_t_    = t;
        anchor_beat_ = static_cast<double>(pulse) / ppqn_;
        tapping_     = false;
        acq_n_       = 1;
        acq_first_ = acq_last_ = t;
        relock_    = true; // Lock() then keeps the grid's place
    }
    uint32_t Locates() const { return locates_; }

    // INT BPM: the tempo with no clock. A change while holding takes the grid back to it.
    void SetInternalBpm(double bpm, double now)
    {
        const double spb = SpbFromBpm(bpm);
        if(std::fabs(spb - int_spb_) < 1e-6 * spb)
            return;
        int_spb_ = spb;
        if(state_ == ClockState::kHold)
            state_ = ClockState::kNoClock;
        if(state_ == ClockState::kNoClock)
            Reanchor(now, int_spb_);
    }

    // A rising edge at sample time t (in order, never before the last).
    void Edge(double t)
    {
        const double d = t - last_edge_;
        if(d <= 0.0)
            return;
        Log(t);
        last_edge_ = t;
        PushRaw(d);

        switch(state_)
        {
            case ClockState::kLocked: Tracked(t); return;
            case ClockState::kLocking: Acquire(t, d); return;
            case ClockState::kNoClock:
            case ClockState::kHold:
                if(tapping_ && Tap(t, d))
                    return;
                Acquire(t, d);
                return;
        }
    }

    // Once a block, with the time now: the clock stopping (HOLD) and acquisitions running out.
    void Advance(double now)
    {
        const double quiet = now - last_edge_;
        if(quiet <= kHoldSeconds * fs_)
            return;
        acq_n_   = 0;
        tapping_ = false;
        relock_  = false;
        if(state_ == ClockState::kLocked)
            state_ = ClockState::kHold;
        else if(state_ == ClockState::kLocking)
            state_ = prior_;
    }

    // ---- the grid

    ClockState State() const { return state_; }
    int        Ppqn() const { return ppqn_; }
    double     SamplesPerBeat() const { return spb_; }
    double     Bpm() const { return 60.0 * fs_ / spb_; }
    double     BeatAt(double t) const { return anchor_beat_ + (t - anchor_t_) / spb_; }
    // The beat counted from the downbeat: BeatAt less DOWNBEAT's whole beats.
    double BarBeatAt(double t) const { return BeatAt(t) - static_cast<double>(downbeat_); }
    // The beat in a bar of `bar` beats at time t, 0-based, from the downbeat.
    int BeatInBar(double t, int bar) const
    {
        const double b = std::floor(BarBeatAt(t));
        const double m = b - std::floor(b / bar) * bar;
        return static_cast<int>(m);
    }

    // ---- what the CLOCK page shows

    // RMS distance of the accepted edges from their predictions (ms): the input's jitter
    // plus the gate reading's own (about 0.3 ms with block-accurate reads).
    double JitterMs() const { return std::sqrt(jit2_) * 1000.0 / fs_; }
    uint32_t Pulses() const { return pulses_; } // edges taken as pulses
    uint32_t Strays() const { return strays_; } // edges ignored
    uint32_t Taps() const { return taps_; }     // counts each tap that set the tempo
    uint32_t Refits() const { return refits_; } // turns in tempo the loop fitted again
    uint32_t Locks() const { return locks_; }   // new locks (from NO CLOCK or HOLD; not re-locks)
    double   IntBpm() const { return 60.0 * fs_ / int_spb_; }
    // The last edges, newest first: i = 0 .. LogCount() - 1. Accepted: taken as a pulse.
    int    LogCount() const { return log_n_; }
    double LogTime(int i) const { return log_t_[Slot(i)]; }
    bool   LogAccepted(int i) const { return log_ok_[Slot(i)]; }

  private:
    double SpbFromBpm(double bpm) const { return 60.0 * fs_ / (bpm < kMinBpm ? kMinBpm : bpm > kMaxBpm ? kMaxBpm : bpm); }
    double Clamp(double spb) const
    {
        const double lo = 60.0 * fs_ / kMaxBpm, hi = 60.0 * fs_ / kMinBpm;
        return spb < lo ? lo : spb > hi ? hi : spb;
    }
    // Keeps the beat at `now` where it is and runs on at `spb`.
    void Reanchor(double now, double spb)
    {
        anchor_beat_ = BeatAt(now);
        anchor_t_    = now;
        spb_         = spb;
    }

    void PushRaw(double d)
    {
        raw_[raw_head_] = d;
        raw_head_       = (raw_head_ + 1) % kHistory;
        if(raw_n_ < kHistory)
            ++raw_n_;
    }
    double RawMedian() const
    {
        double v[kHistory];
        for(int i = 0; i < raw_n_; ++i)
            v[i] = raw_[(raw_head_ - 1 - i + kHistory) % kHistory]; // newest first
        for(int i = 1; i < raw_n_; ++i) // insertion sort: five values
            for(int j = i; j > 0 && v[j - 1] > v[j]; --j)
            {
                const double s = v[j];
                v[j]           = v[j - 1];
                v[j - 1]       = s;
            }
        return raw_n_ % 2 ? v[raw_n_ / 2] : 0.5 * (v[raw_n_ / 2 - 1] + v[raw_n_ / 2]);
    }

    bool InClockRange(double d) const
    {
        const double bpm = 60.0 * fs_ / (d * ppqn_);
        return bpm >= kMinBpm && bpm <= kMaxBpm;
    }
    bool InTapRange(double d) const
    {
        if(!taps_on_)
            return false;
        const double bpm = 60.0 * fs_ / d;
        return bpm >= kMinBpm && bpm <= kMaxBpm;
    }

    // NO CLOCK, HOLD or LOCKING: is this a clock, a tap, or not yet anything?
    void Acquire(double t, double d)
    {
        if(acq_n_ == 0 || d > kHoldSeconds * fs_)
        {
            Start(t);
            return;
        }
        if(acq_n_ == 1)
        {
            if(InClockRange(d))
            {
                if(state_ != ClockState::kLocking)
                    prior_ = state_;
                state_ = ClockState::kLocking;
                raw_n_ = 0;
                PushRaw(d);
            }
            else if(ppqn_ > 1 && InTapRange(d) && state_ != ClockState::kLocking)
            {
                // A tap: the first press was beat 1 of a bar, this is beat 2.
                tapping_   = true;
                tap_n_     = 1;
                tap_sum_   = d;
                tap_beat_  = 1.0;
                state_     = ClockState::kNoClock;
                acq_n_     = 0;
                int_spb_   = d;
                spb_       = d;
                anchor_t_  = t;
                anchor_beat_ = tap_beat_;
                ++taps_;
                return;
            }
            else
            {
                Start(t);
                return;
            }
        }
        // Trusted once there are enough intervals (2 at PPQN 1 and 2, up to 5 at 24: fast
        // pulses are noisier for their length) and the newest agrees with their median.
        ++acq_n_;
        acq_last_ = t;
        const int need = ppqn_ >= 24 ? 5 : ppqn_ >= 8 ? 4 : ppqn_ >= 4 ? 3 : 2;
        if(acq_n_ < need + 1)
            return;
        const double med = RawMedian();
        if(!InClockRange(med) || std::fabs(d - med) > kAgree * med)
            return;
        Lock(t, med);
    }

    // An acquisition from this edge. One that fails while LOCKING from NO CLOCK or HOLD
    // goes back there; a re-lock carries on.
    void Start(double t)
    {
        if(state_ == ClockState::kLocking && !relock_)
            state_ = prior_;
        acq_n_     = 1;
        acq_first_ = t;
        acq_last_  = t;
        tapping_   = false;
    }

    // From LOCKING: the grid's beat 0 is the first edge of the acquisition (a new bar),
    // or, re-locking, the pulse the old grid put nearest to it.
    void Lock(double t, double p)
    {
        const double  first = relock_ ? std::round(BeatAt(acq_first_) * ppqn_) : 0.0;
        if(!relock_)
        {
            ++locks_; // a new bar from this acquisition's first edge: DOWNBEAT back to 0
            downbeat_ = 0;
        }
        const int64_t n     = std::llround((t - acq_first_) / p);
        pulses_ += static_cast<uint32_t>(acq_n_);
        x_          = t;
        v_          = ClampPeriod(p);
        a_          = 0.0;
        last_k_     = static_cast<int64_t>(first) + n;
        fit_n_      = static_cast<int>(n) + 1; // the next pulse's index in the fit
        state_      = ClockState::kLocked;
        acq_n_      = 0;
        strays_run_ = 0;
        hits_       = 0xFF;
        gaps_run_   = 0;
        relock_     = false;
        // the jitter so far: the acquisition's intervals about their median, at least
        // the gate reading's own with block-accurate reads (0.3 ms)
        mean_r_ = 0.0;
        jit2_   = 0.0;
        for(int i = 0; i < raw_n_; ++i)
        {
            const double d = raw_[(raw_head_ - 1 - i + kHistory) % kHistory] - p;
            jit2_ += d * d;
        }
        jit2_ /= raw_n_ > 0 ? raw_n_ : 1;
        const double floor = 0.0003 * fs_;
        if(jit2_ < floor * floor)
            jit2_ = floor * floor;
        var_r_ = jit2_;
        Grid();
        MarkLast(true);
    }

    // How slowly the loop forgets once settled (its poles): fast pulses carry more timing
    // noise for their length, so they are averaged over more of them (about 2 beats at
    // 24 PPQN, 3 at 1).
    double Theta() const
    {
        switch(ppqn_)
        {
            case 1: return 0.6;
            case 2: return 0.75;
            case 4: return 0.85;
            case 8: return 0.93;
            default: break;
        }
        return 0.97;
    }

    double ClampPeriod(double p) const { return Clamp(p * ppqn_) / ppqn_; }

    // The grid from the loop: pulse last_k_ at x_, then the period over the next pulse.
    void Grid()
    {
        anchor_t_    = x_;
        anchor_beat_ = static_cast<double>(last_k_) / ppqn_;
        spb_         = Clamp((v_ + 0.5 * a_) * ppqn_);
    }

    // An edge further than this from its prediction is a stray: 6 times the jitter so
    // far, at least kWindowMs or 1% of a pulse (a slow clock's tempo ramps), at most
    // kWindow of a pulse.
    double Window() const
    {
        double w = 6.0 * std::sqrt(jit2_);
        if(w < kWindowMs * 0.001 * fs_)
            w = kWindowMs * 0.001 * fs_;
        if(w < 0.01 * v_)
            w = 0.01 * v_;
        return w < kWindow * v_ ? w : kWindow * v_;
    }

    // LOCKED: a fading-memory tracker of degree 2 (phase, period and its change, so a
    // tempo ramp is followed without lag), all three poles at Theta().
    void Tracked(double t)
    {
        const int64_t k   = std::llround(BeatAt(t) * ppqn_);
        const auto    gap = static_cast<double>(k - last_k_);
        const double  xp  = x_ + v_ * gap + 0.5 * a_ * gap * gap;
        const double  r   = t - xp; // samples: positive, the edge came late
        const bool    hit = k > last_k_ && std::fabs(r) <= Window();
        if(hit)
        {
            // Young, the gains of a least-squares parabola through every pulse since the
            // lock (exact after three); settled, a fading memory with three poles at Theta().
            const double n  = fit_n_;
            const double dn = (n + 1.0) * (n + 2.0) * (n + 3.0);
            double       g  = 3.0 * (3.0 * n * n + 3.0 * n + 2.0) / dn;
            double       h  = 18.0 * (2.0 * n + 1.0) / dn;
            double       c  = 60.0 / dn;
            const double th = Theta();
            if(g < 1.0 - th * th * th)
            {
                g = 1.0 - th * th * th;
                h = 1.5 * (1.0 - th * th) * (1.0 - th);
                c = (1.0 - th) * (1.0 - th) * (1.0 - th);
            }
            else
                ++fit_n_;
            const double vp = v_ + a_ * gap;
            x_              = xp + g * r;
            v_              = ClampPeriod(vp + h * r / gap);
            a_ += c * r / (gap * gap);
            const double amax = 0.01 * v_; // a ramp of 1% a pulse is already absurd
            a_                = a_ > amax ? amax : a_ < -amax ? -amax : a_;
            last_k_           = k;
            jit2_ += (r * r - jit2_) * (1.0 / 16.0);
            // A turn in tempo (a ramp starting or ending) leaves the residuals leaning one
            // way, which noise doesn't: fit again from a few pulses, so the long memory
            // doesn't drag the turn out.
            mean_r_ += (r - mean_r_) * 0.25;
            var_r_ += ((r - mean_r_) * (r - mean_r_) - var_r_) * (1.0 / 16.0);
            const double lean = 2.0 * std::sqrt(var_r_) + kLeanMs * 0.001 * fs_;
            if(std::fabs(mean_r_) > lean && fit_n_ > kRefit)
            {
                fit_n_  = kRefit;
                mean_r_ = 0.0;
                ++refits_;
            }
            ++pulses_;
            strays_run_ = 0;
            gaps_run_   = gap >= 2.0 ? gaps_run_ + 1 : 0;
            Grid();
        }
        else
        {
            ++strays_;
            ++strays_run_;
        }
        hits_ = static_cast<uint8_t>((hits_ << 1) | (hit ? 1u : 0u));
        MarkLast(hit);

        // Re-lock from this edge, keeping the bar position, when the clock has clearly
        // changed: strays in a row (a jump in tempo or phase), half the last 8 edges
        // strays (the tempo doubled), or pulses skipped again and again (it halved).
        int misses = 0;
        for(int i = 0; i < 8; ++i)
            misses += (hits_ >> i) & 1u ? 0 : 1;
        if(strays_run_ >= kStraysToRelock || misses >= 4 || gaps_run_ >= 4)
        {
            prior_     = ClockState::kHold;
            state_     = ClockState::kLocking;
            acq_n_     = 1;
            acq_first_ = acq_last_ = t;
            relock_    = true;
        }
    }

    // Tapping (from NO CLOCK or HOLD): true if this edge was a tap.
    bool Tap(double t, double d)
    {
        if(!InTapRange(d) || std::fabs(d - tap_sum_ / tap_n_) > 0.3 * (tap_sum_ / tap_n_))
        {
            if(InTapRange(d))
            {
                tap_n_   = 0; // a new tempo: start the average again
                tap_sum_ = 0.0;
            }
            else
            {
                tapping_ = false;
                return false;
            }
        }
        if(tap_n_ == 4)
        {
            tap_sum_ *= 0.75; // the last four taps, near enough
            tap_n_ = 3;
        }
        tap_sum_ += d;
        ++tap_n_;
        tap_beat_ += 1.0;
        int_spb_     = Clamp(tap_sum_ / tap_n_);
        spb_         = int_spb_;
        anchor_t_    = t;
        anchor_beat_ = tap_beat_;
        state_       = ClockState::kNoClock;
        ++taps_;
        return true;
    }

    void Log(double t)
    {
        log_head_         = (log_head_ + 1) % kLog;
        log_t_[log_head_] = t;
        log_ok_[log_head_] = false;
        if(log_n_ < kLog)
            ++log_n_;
    }
    void MarkLast(bool ok) { log_ok_[log_head_] = ok; }
    int  Slot(int i) const { return (log_head_ - i + kLog) % kLog; }

    double     fs_ = 48000.0;
    int        ppqn_ = 4;
    ClockState state_ = ClockState::kNoClock, prior_ = ClockState::kNoClock;

    double spb_ = 24000.0, int_spb_ = 24000.0;
    double anchor_t_ = 0.0, anchor_beat_ = 0.0;
    double last_edge_ = -1e18;

    // acquiring
    int    acq_n_ = 0;
    double acq_first_ = 0.0, acq_last_ = 0.0;
    bool   relock_ = false;
    double raw_[kHistory] = {};
    int    raw_n_ = 0, raw_head_ = 0;

    // locked: pulse last_k_ at x_, the period v_ and its change a pulse a_ (samples)
    double  x_ = 0.0, v_ = 6000.0, a_ = 0.0;
    int64_t last_k_ = 0;
    int     fit_n_ = 2;
    int     strays_run_ = 0, gaps_run_ = 0;
    uint8_t hits_ = 0xFF; // the last 8 edges: 1 a pulse, 0 a stray
    double  jit2_ = 0.0;
    double  mean_r_ = 0.0, var_r_ = 0.0; // the residuals' recent lean and spread
    uint32_t refits_ = 0;

    // tapping
    bool   tapping_ = false, taps_on_ = true;
    int    tap_n_ = 0;
    double tap_sum_ = 0.0, tap_beat_ = 0.0;

    double   log_t_[kLog] = {};
    bool     log_ok_[kLog] = {};
    int      log_n_ = 0, log_head_ = 0;
    uint32_t pulses_ = 0, strays_ = 0, taps_ = 0, locks_ = 0;
    int      downbeat_ = 0;
    uint32_t locates_  = 0;
};

// What the screen shows of the clock (published with the meters, once a block).
struct ClockView
{
    static constexpr int kEdges = ClockTracker::kLog;
    uint8_t  state     = 0; // ClockState
    uint8_t  beat      = 0; // in the bar, 0-based
    uint8_t  edges     = 0; // edge_age entries in use
    bool     midi      = false; // the tracker follows MIDI clock (core/clock_source.h), not SYNC
    bool     sync_on = false, midi_on = false; // pulses in the last 2 s, followed or not
    uint16_t edge_ok   = 0; // bit i: edge i was taken as a pulse
    float    bpm       = 120.0f;
    float    jitter_ms = 0.0f;
    float    int_bpm   = 120.0f; // the internal tempo (INT BPM, or the taps)
    uint32_t taps      = 0;      // counts taps: the main loop stores the tapped tempo in INT BPM
    uint32_t locks     = 0;      // counts new locks: the main loop puts DOWNBEAT back to 0
    float    delay_ms  = 0.0f;   // Clock L's delay in use (OUT DELAY, or AUTO's latency)
    float    edge_age[kEdges] = {}; // pulses since each of the last edges, newest first
};

inline ClockView MakeView(const ClockTracker& c, double now, int bar)
{
    ClockView v;
    v.state     = static_cast<uint8_t>(c.State());
    v.beat      = static_cast<uint8_t>(c.BeatInBar(now, bar < 1 ? 1 : bar));
    v.bpm       = static_cast<float>(c.Bpm());
    v.jitter_ms = static_cast<float>(c.JitterMs());
    v.int_bpm   = static_cast<float>(c.IntBpm());
    v.taps      = c.Taps();
    v.locks     = c.Locks();
    const double pulse = c.SamplesPerBeat() / c.Ppqn();
    v.edges            = static_cast<uint8_t>(c.LogCount());
    for(int i = 0; i < c.LogCount(); ++i)
    {
        v.edge_age[i] = static_cast<float>((now - c.LogTime(i)) / pulse);
        if(c.LogAccepted(i))
            v.edge_ok = static_cast<uint16_t>(v.edge_ok | (1u << i));
    }
    return v;
}

// Clock L: a pulse on every step of the grid, high for half the step. Steps are counted,
// so a small phase correction never fires one twice, and a grid that jumps back (a new
// lock) waits for its next step.
class ClockOut
{
  public:
    ClockOut() {}

    static double StepBeats(ClockDiv div, int ppqn, int bar)
    {
        switch(div)
        {
            case ClockDiv::kOff: break;
            case ClockDiv::kBar: return bar;
            case ClockDiv::kHalfNote: return 2.0;
            case ClockDiv::kQuarter: return 1.0;
            case ClockDiv::kEighth: return 0.5;
            case ClockDiv::kSixteenth: return 0.25;
            case ClockDiv::kThirtySecond: return 0.125;
            case ClockDiv::kPulse: return 1.0 / ppqn;
        }
        return 0.0;
    }

    // The jack's level for the block starting at t. delay: samples the pulses are held back.
    bool Process(const ClockTracker& c, double t, ClockDiv div, int bar, double delay)
    {
        const double step = StepBeats(div, c.Ppqn(), bar);
        if(step <= 0.0)
        {
            high_until_ = 0.0;
            return false;
        }
        const double  x = c.BarBeatAt(t - delay) / step;
        const int64_t s = static_cast<int64_t>(std::floor(x));
        if(!started_ || s < last_ - 1 || c.Downbeat() != downbeat_ || c.Locates() != locates_)
        {
            // first block, the grid jumped back or was placed, or DOWNBEAT moved the bar (the jump itself
            // never fires): a step just begun still fires
            last_    = x - static_cast<double>(s) < 0.05 ? s - 1 : s;
            started_ = true;
        }
        const bool placed = c.Locates() != locates_;
        downbeat_         = c.Downbeat();
        locates_          = c.Locates();
        if(placed && s > last_ && t < high_until_)
        {
            high_until_ = 0.0; // MIDI's Start inside a pulse: low for a block, so its beat is a rise
            return false;
        }
        if(s > last_)
        {
            last_       = s;
            high_until_ = t + 0.5 * step * c.SamplesPerBeat();
        }
        return t < high_until_;
    }

  private:
    bool    started_    = false;
    int     downbeat_   = 0;
    uint32_t locates_   = 0;
    int64_t last_       = 0;
    double  high_until_ = 0.0;
};

} // namespace pollen::core
