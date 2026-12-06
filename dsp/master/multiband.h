// Pollen DSP: 3-band compressor. Platform-free, header-only.
//
//   in -> Crossover (LR4, sums flat) -> per band: detector -> character -> gain -> sum
//
// Stereo:
//   LINK  one detector per band on max(|L|, |R|); both channels get its gain.
//   M/S   the band's mid and side each get their own detector and gain.
// Both are applied in mid/side form, out = gM.M +- gS.S, which in LINK is simply
// g.L, g.R. A mode change crossfades the gains over 20 ms with all three detectors
// running, and a detector that starts up takes the running one's state, so it
// cannot click.
//
// DRIVE (the COMP knob) adds to every detector level: the same as lowering every
// threshold, or as gain into the compressor with the inverse gain after it.
// SC HPF high-passes the low band's detector only (12 dB/oct), so a kick's
// fundamental doesn't pump the low band. OFF parks it at 5 Hz.
// MAKEUP, SOLO and MUTE move through two-stage per-sample smoothers (2 x 5 ms),
// so gain fades start from rest.
//
// Characters: VCA (comp_vca.h). FET and OPTO are still to be built; until then a
// band set to either runs as VCA.
#pragma once
#include "dsp/master/comp_vca.h"
#include "dsp/master/crossover.h"
#include "dsp/util/fastmath.h"
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"
#include "dsp/util/svf.h"

namespace pollen::dsp
{
enum class CompCharacter
{
    kFet,
    kOpto,
    kVca,
};
enum class StereoMode
{
    kLink,
    kMidSide,
};

struct CompBandSettings
{
    CompSettings  comp;
    CompCharacter character = CompCharacter::kVca;
    bool          solo      = false;
    bool          mute      = false;
};

struct MultibandSettings
{
    CompBandSettings band[3];
    float            xover_lo_hz = 120.0f;  // 60-500
    float            xover_hi_hz = 2500.0f; // 1000-10000
    StereoMode       stereo      = StereoMode::kLink;
    float            sc_hpf_hz   = 0.0f; // 0 = off, else 20-200
    float            drive_db    = 0.0f; // 0..24
};

class Multiband
{
  public:
    static constexpr int kBands    = 3;
    static constexpr int kMaxBlock = 64; // longer calls are split

    void Init(float sample_rate = kSampleRate)
    {
        sample_rate_ = sample_rate;
        xo_.Init(sample_rate);
        for(auto& band : det_)
            for(CompVca& d : band)
                d.Init(sample_rate);
        k5_  = comp::TimeCoef(5.0f, sample_rate);
        k20_ = comp::TimeCoef(20.0f, sample_rate);
        SetTarget(MultibandSettings{});
        Snap();
        ResetState();
    }

    void SetTarget(const MultibandSettings& s)
    {
        xo_.SetTarget(s.xover_lo_hz, s.xover_hi_hz);
        bool any_solo = false;
        for(const CompBandSettings& b : s.band)
            any_solo = any_solo || b.solo;
        for(int b = 0; b < kBands; ++b)
        {
            for(CompVca& d : det_[b])
            {
                d.Set(s.band[b].comp);
                d.SetOffset(Clamp(s.drive_db, 0.0f, 24.0f));
            }
            makeup_t_[b] = Clamp(s.band[b].comp.makeup_db, -12.0f, 24.0f);
            weight_t_[b] = (s.band[b].mute || (any_solo && !s.band[b].solo)) ? 0.0f : 1.0f;
        }
        ms_t_          = s.stereo == StereoMode::kMidSide ? 1.0f : 0.0f;
        sc_oct_.target = std::log2(s.sc_hpf_hz > 0.0f ? Clamp(s.sc_hpf_hz, 20.0f, 200.0f) : kScOffHz);
    }

    // Jump to the targets (preset load while muted, tests).
    void Snap()
    {
        xo_.Snap();
        for(int b = 0; b < kBands; ++b)
        {
            for(CompVca& d : det_[b])
                d.SnapParams();
            makeup_[b].Snap(makeup_t_[b]);
            weight_[b].Snap(weight_t_[b]);
        }
        ms_ = ms_t_;
        sc_oct_.Snap();
        sc_ = DesignSc();
    }

    void ResetState()
    {
        xo_.ResetState();
        for(auto& band : det_)
            for(CompVca& d : band)
                d.Reset();
        for(Svf2State& s : sc_state_)
            s.Reset();
        for(float& g : gr_peak_)
            g = 0.0f;
    }

    // In place on a stereo pair.
    void Process(float* l, float* r, int n)
    {
        for(int b = 0; b < kBands; ++b)
            gr_peak_[b] = 0.0f;
        while(n > 0)
        {
            const int m = n < kMaxBlock ? n : kMaxBlock;
            ProcessChunk(l, r, m);
            l += m;
            r += m;
            n -= m;
        }
    }

    // Largest gain reduction applied in each band during the last Process call, dB.
    float GainReductionDb(int band) const { return gr_peak_[band]; }
    const Crossover& Xover() const { return xo_; }

  private:
    static constexpr float kScOffHz = 5.0f;
    enum
    {
        kLinkDet,
        kMidDet,
        kSideDet
    };

    Svf2Coefs DesignSc() const
    {
        return ToSvf2(rbj::Highpass(HzToW(std::exp2(sc_oct_.value), sample_rate_), 0.70710678118654752));
    }

    void ProcessChunk(float* l, float* r, int n)
    {
        // Split.
        const float* in[2]  = {l, r};
        float*       low[2] = {band_[0][0], band_[0][1]};
        float*       mid[2] = {band_[1][0], band_[1][1]};
        float*       hi[2]  = {band_[2][0], band_[2][1]};
        xo_.Process(in, low, mid, hi, 2, n);

        // Stereo mode crossfade (0 = LINK, 1 = M/S), and which detectors run this chunk.
        const float ms_start = ms_;
        float       fade     = ms_;
        for(int i = 0; i < n; ++i)
            ms_buf_[i] = fade += (ms_t_ - fade) * k20_;
        const float ms_end = Settle(fade, ms_t_, 1e-4f);
        const bool run_link = ms_start < 1.0f || ms_end < 1.0f;
        const bool run_ms   = ms_start > 0.0f || ms_end > 0.0f;
        for(int b = 0; b < kBands; ++b)
        {
            if(run_link && !link_running_)
                det_[b][kLinkDet].Reset(std::fmax(det_[b][kMidDet].State(), det_[b][kSideDet].State()));
            if(run_ms && !ms_running_)
            {
                det_[b][kMidDet].Reset(det_[b][kLinkDet].State());
                det_[b][kSideDet].Reset(det_[b][kLinkDet].State());
            }
        }
        link_running_ = run_link;
        ms_running_   = run_ms;

        // SC HPF corner, smoothed per chunk and ramped.
        const bool      sc_moved = sc_oct_.Step(BlockSmoothingCoef(15.0f, sample_rate_, n), 1e-4f);
        const Svf2Coefs sc_next  = sc_moved ? DesignSc() : sc_;

        for(int i = 0; i < n; ++i)
            l[i] = r[i] = 0.0f;

        for(int b = 0; b < kBands; ++b)
        {
            float* a = band_[b][0];
            float* c = band_[b][1];
            // Detector inputs: the band itself, or its SC-filtered copy (low band).
            const float* da = a;
            const float* dc = c;
            if(b == 0)
            {
                for(int i = 0; i < n; ++i)
                {
                    sc_buf_[0][i] = a[i];
                    sc_buf_[1][i] = c[i];
                }
                for(int ch = 0; ch < 2; ++ch)
                {
                    if(sc_moved)
                        ProcessRamp(sc_, sc_next, sc_state_[ch], sc_buf_[ch], n);
                    else
                        ProcessBlock(sc_, sc_state_[ch], sc_buf_[ch], n);
                }
                da = sc_buf_[0];
                dc = sc_buf_[1];
            }

            if(run_link)
            {
                for(int i = 0; i < n; ++i)
                    level_[i] = FastLinToDb(std::fmax(std::fabs(da[i]), std::fabs(dc[i])));
                det_[b][kLinkDet].Process(level_, gr_[0], n);
            }
            if(run_ms)
            {
                for(int i = 0; i < n; ++i)
                    level_[i] = FastLinToDb(std::fabs(0.5f * (da[i] + dc[i])));
                det_[b][kMidDet].Process(level_, gr_[1], n);
                for(int i = 0; i < n; ++i)
                    level_[i] = FastLinToDb(std::fabs(0.5f * (da[i] - dc[i])));
                det_[b][kSideDet].Process(level_, gr_[2], n);
            }

            float peak = 0.0f;
            for(int i = 0; i < n; ++i)
            {
                const float ms = ms_buf_[i];
                const float makeup = makeup_[b].Next(makeup_t_[b], k5_);
                const float weight = weight_[b].Next(weight_t_[b], k5_);
                const float gl = run_link ? gr_[0][i] : 0.0f;
                const float gm = run_ms ? gr_[1][i] : 0.0f;
                const float gs = run_ms ? gr_[2][i] : 0.0f;
                // Gain reduction per path, crossfaded between modes in dB.
                const float grm = gl + (gm - gl) * ms;
                const float grs = gl + (gs - gl) * ms;
                const float g_m = weight * FastDbToLin(makeup - grm);
                const float g_s = grm == grs ? g_m : weight * FastDbToLin(makeup - grs);
                const float m   = 0.5f * (a[i] + c[i]);
                const float s   = 0.5f * (a[i] - c[i]);
                l[i] += g_m * m + g_s * s;
                r[i] += g_m * m - g_s * s;
                peak = std::fmax(peak, std::fmax(grm, grs));
            }
            makeup_[b].Settle(makeup_t_[b], 1e-5f);
            weight_[b].Settle(weight_t_[b], 1e-5f);
            gr_peak_[b] = std::fmax(gr_peak_[b], peak);
        }
        ms_ = ms_end;
        sc_ = sc_next;
    }

    static float Settle(float v, float target, float eps) { return std::fabs(v - target) < eps ? target : v; }

    float     sample_rate_ = kSampleRate;
    Crossover xo_;
    CompVca   det_[kBands][3]; // link, mid, side
    Smooth2   makeup_[kBands], weight_[kBands];
    float     makeup_t_[kBands] = {}, weight_t_[kBands] = {};
    float     ms_ = 0.0f, ms_t_ = 0.0f;
    float     k5_ = 0.0f, k20_ = 0.0f;
    bool      link_running_ = true, ms_running_ = false;
    BlockSmoother sc_oct_;
    Svf2Coefs     sc_;
    Svf2State     sc_state_[2];
    float         gr_peak_[kBands] = {};

    float band_[kBands][2][kMaxBlock];
    float sc_buf_[2][kMaxBlock];
    float level_[kMaxBlock];
    float gr_[3][kMaxBlock];
    float ms_buf_[kMaxBlock];
};

} // namespace pollen::dsp
