// Pollen core: which clock the tracker follows (CLOCK -> SOURCE, U7). Platform-free.
//
//   SYNC   the gate on SYNC, at PPQN, and taps on its button
//   MIDI   MIDI clock, 24 to the beat; SYNC does nothing
//   AUTO   MIDI clock while it arrives, else SYNC
//
// The tracker keeps its grid when the source changes: it runs on at the tempo it had until
// the new clock locks, which starts a new bar, as any new clock does.
//
// MIDI also says where the song is: Start puts beat 1 on the next clock; a song position
// and Continue (a DAW starting mid-song) puts the grid at that place; Stop leaves the grid
// running (the tempo holds, and 2 s after the clocks stop too, the tracker says so).
#pragma once
#include <cstdint>
#include "core/clock.h"

namespace pollen::core
{
enum class ClockSource : int32_t
{
    kAuto,
    kSync,
    kMidi,
};

class ClockInput
{
  public:
    static constexpr int kMidiPpqn = 24;

    ClockInput() {}

    void Init(double fs, double int_bpm, int sync_ppqn)
    {
        fs_        = fs;
        sync_ppqn_ = sync_ppqn;
        midi_      = false;
        pending_ = running_ = false;
        song_      = 0;
        last_sync_ = last_midi_ = -1e18;
        tracker.Init(fs, int_bpm);
        tracker.SetPpqn(sync_ppqn, 0.0);
    }

    // The SOURCE setting. The input itself changes at the next edge of the one wanted.
    void SetSource(ClockSource s) { want_ = s; }
    void SetSyncPpqn(int ppqn, double now)
    {
        sync_ppqn_ = ppqn;
        if(!midi_)
            tracker.SetPpqn(ppqn, now);
    }

    // A rise on SYNC at sample time t.
    void Sync(double t)
    {
        last_sync_ = t;
        if(want_ == ClockSource::kMidi || (want_ == ClockSource::kAuto && midi_ && Recent(last_midi_, t)))
            return;
        Follow(false);
        tracker.Edge(t);
    }

    // MIDI's clock messages; the clock at sample time t.
    void MidiClock(double t)
    {
        last_midi_ = t;
        if(running_)
            ++song_;
        if(want_ == ClockSource::kSync)
        {
            Placed();
            return;
        }
        Follow(true);
        tracker.Edge(t);
        if(pending_)
            tracker.Locate(t, song_);
        Placed();
    }
    void MidiStart()
    {
        song_ = 0;
        Run();
    }
    void MidiContinue()
    {
        if(!running_ && !pending_)
            Run();
    }
    void MidiStop()
    {
        if(running_)
            ++song_; // Continue's first clock is the one after the last played
        running_ = pending_ = false;
    }
    // In sixteenths (six clocks each) from the song's start. Only sent while stopped.
    void MidiSongPosition(int sixteenths)
    {
        song_ = static_cast<int64_t>(sixteenths) * 6;
        if(running_)
            Run();
    }

    // Once a block.
    void Advance(double now) { tracker.Advance(now); }

    bool OnMidi() const { return midi_; } // the tracker follows MIDI clock
    // Pulses in the last 2 s, whether or not they are followed.
    bool SyncArriving(double now) const { return Recent(last_sync_, now); }
    bool MidiArriving(double now) const { return Recent(last_midi_, now); }

    ClockTracker tracker;

  private:
    bool Recent(double last, double now) const { return now - last <= ClockTracker::kHoldSeconds * fs_; }
    // Start or Continue: the next clock is pulse song_.
    void Run()
    {
        running_ = false;
        pending_ = true;
    }
    void Placed()
    {
        if(pending_)
            running_ = true;
        pending_ = false;
    }
    void Follow(bool midi)
    {
        if(midi == midi_)
            return;
        midi_ = midi;
        tracker.Restart(midi ? kMidiPpqn : sync_ppqn_, !midi);
    }

    ClockSource want_      = ClockSource::kAuto;
    double      fs_        = 48000.0;
    int         sync_ppqn_ = 4;
    bool        midi_      = false;
    bool        running_ = false, pending_ = false; // the song plays; Start came, its first clock hasn't
    int64_t     song_    = 0;                       // the pulse the song is at
    double      last_sync_ = -1e18, last_midi_ = -1e18;
};

// The screen's view, with which clock it is and which ones arrive.
inline ClockView MakeView(const ClockInput& c, double now, int bar)
{
    ClockView v = MakeView(c.tracker, now, bar);
    v.midi      = c.OnMidi();
    v.sync_on   = c.SyncArriving(now);
    v.midi_on   = c.MidiArriving(now);
    return v;
}

} // namespace pollen::core
