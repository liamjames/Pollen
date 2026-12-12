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
// Characters: VCA (comp_vca.h), FET (comp_fet.h), OPTO (comp_opto.h). Each band holds
// all three for each detector path; only the selected one runs. A switch starts the
// new one from the old one's gain reduction and crossfades the two in dB over 10 ms,
// both running; a switch that arrives during a fade waits for it to end. FET also
// colours its band: the band's L and R, before the gain, get fet::FetColour with an
// amount that rises with the band's gain reduction (times the FET's crossfade weight),
// and the DC that the asymmetric curve adds is taken out (one-pole, 5 Hz). OPTO adds
// the soft second harmonic of the LA-2A's tube make-up stage (opto::TubeColour) at a
// fixed amount, with its DC taken out the same way.
#pragma once
#include "dsp/master/comp_fet.h"
#include "dsp/master/comp_opto.h"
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
    // MAKEUP AUTO (TARGETS.md, P6): the band's makeup follows its own average gain
    // reduction over about 3 s, so compressing harder keeps the band's level; comp.makeup_db
    // is ignored while it's on.
    bool makeup_auto = false;
};

struct MultibandSettings
{
    CompBandSettings band[3];
    float            xover_lo_hz = 120.0f;  // 60-500
    float            xover_hi_hz = 2500.0f; // 1000-10000
    StereoMode       stereo      = StereoMode::kLink;
    float            sc_hpf_hz   = 0.0f; // 0 = off, else 20-200
    float            drive_db    = 0.0f; // 0..36 (the COMP knob)
    float            balance_db  = 0.0f; // +-12 (SHIFT + COMP): + drives the high band harder, the low less
};

class Multiband
{
  public:
    static constexpr int kBands    = 3;
    static constexpr int kMaxBlock = 64; // longer calls are split

    // Not constexpr: static instances go to .bss, set up by Init().
    Multiband() {}

    void Init(float sample_rate = kSampleRate)
    {
        sample_rate_ = sample_rate;
        xo_.Init(sample_rate);
        for(int b = 0; b < kBands; ++b)
            for(int p = 0; p < 3; ++p)
            {
                vca_[b][p].Init(sample_rate);
                fet_[b][p].Init(sample_rate);
                opto_[b][p].Init(sample_rate);
            }
        k5_        = comp::TimeCoef(5.0f, sample_rate);
        k_auto_    = 1.0f / (kAutoMakeupS * sample_rate);
        k20_       = comp::TimeCoef(20.0f, sample_rate);
        k_dc_      = comp::TimeCoef(1000.0f / (2.0f * kPi * 5.0f), sample_rate);
        fade_step_ = 1.0f / (kCharFadeMs * 0.001f * sample_rate);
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
        const float drive = Clamp(s.drive_db, 0.0f, 36.0f), bal = 0.5f * Clamp(s.balance_db, -12.0f, 12.0f);
        for(int b = 0; b < kBands; ++b)
        {
            const float band_drive = b == 0 ? Clamp(drive - bal, 0.0f, 42.0f) : b == 2 ? Clamp(drive + bal, 0.0f, 42.0f) : drive;
            for(int p = 0; p < 3; ++p)
            {
                vca_[b][p].Set(s.band[b].comp);
                fet_[b][p].Set(s.band[b].comp);
                opto_[b][p].Set(s.band[b].comp);
                vca_[b][p].SetOffset(band_drive);
                fet_[b][p].SetOffset(band_drive);
                opto_[b][p].SetOffset(band_drive);
            }
            char_t_[b]   = s.band[b].character;
            auto_[b] = s.band[b].makeup_auto;
            if(!auto_[b])
                makeup_t_[b] = Clamp(s.band[b].comp.makeup_db, -12.0f, 24.0f);
            else
                makeup_t_[b] = Clamp(auto_gr_[b], 0.0f, 24.0f);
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
            for(int p = 0; p < 3; ++p)
            {
                vca_[b][p].SnapParams();
                fet_[b][p].SnapParams();
                opto_[b][p].SnapParams();
            }
            char_[b] = prev_char_[b] = char_t_[b];
            fade_[b] = 1.0f;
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
        for(int b = 0; b < kBands; ++b)
        {
            for(int p = 0; p < 3; ++p)
            {
                vca_[b][p].Reset();
                fet_[b][p].Reset();
                opto_[b][p].Reset();
            }
            dc_[b][0] = dc_[b][1] = 0.0f;
            auto_gr_[b] = 0.0f;
        }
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
    // MAKEUP AUTO's value for the band, dB (its 3 s average gain reduction).
    float AutoMakeupDb(int band) const { return auto_gr_[band]; }
    // The character a band is running (the incoming one during a crossfade).
    CompCharacter Character(int band) const { return char_[band]; }
    const Crossover& Xover() const { return xo_; }

  private:
    static constexpr float kScOffHz    = 5.0f;
    static constexpr float kCharFadeMs = 10.0f;
    enum
    {
        kLinkDet,
        kMidDet,
        kSideDet
    };

    // Dispatch to one band's detector of a character on a path.
    float DetState(int b, int p, CompCharacter c) const
    {
        return c == CompCharacter::kFet ? fet_[b][p].State()
               : c == CompCharacter::kOpto ? opto_[b][p].State()
                                           : vca_[b][p].State();
    }
    void DetReset(int b, int p, CompCharacter c, float gr)
    {
        if(c == CompCharacter::kFet)
        {
            fet_[b][p].SnapParams();
            fet_[b][p].Reset(gr);
        }
        else if(c == CompCharacter::kOpto)
        {
            opto_[b][p].SnapParams();
            opto_[b][p].Reset(gr);
        }
        else
        {
            vca_[b][p].SnapParams();
            vca_[b][p].Reset(gr);
        }
    }
    void DetProcess(int b, int p, CompCharacter c, float* gr, int n)
    {
        if(c == CompCharacter::kFet)
            fet_[b][p].Process(level_, gr, n);
        else if(c == CompCharacter::kOpto)
            opto_[b][p].Process(level_, gr, n);
        else
            vca_[b][p].Process(level_, gr, n);
    }
    // Runs a path's character, or both during a fade, into gr_[p]; prev_gr_ is scratch.
    void RunPath(int b, int p, int n)
    {
        DetProcess(b, p, char_[b], gr_[p], n);
        if(fading_)
        {
            DetProcess(b, p, prev_char_[b], prev_gr_, n);
            for(int i = 0; i < n; ++i)
                gr_[p][i] = prev_gr_[i] + (gr_[p][i] - prev_gr_[i]) * fade_buf_[i];
        }
    }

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
            // Character switch: hand each running path's state to the incoming character.
            if(fade_[b] >= 1.0f && char_t_[b] != char_[b])
            {
                prev_char_[b] = char_[b];
                char_[b]      = char_t_[b];
                fade_[b]      = 0.0f;
                for(int p = 0; p < 3; ++p)
                    DetReset(b, p, char_[b], DetState(b, p, prev_char_[b]));
            }
            // Path start-up: take the running paths' state, for each running character.
            for(int which = 0; which < 2; ++which)
            {
                const CompCharacter c = which == 0 ? char_[b] : prev_char_[b];
                if(which == 1 && fade_[b] >= 1.0f)
                    break;
                if(run_link && !link_running_)
                    DetReset(b, kLinkDet, c, std::fmax(DetState(b, kMidDet, c), DetState(b, kSideDet, c)));
                if(run_ms && !ms_running_)
                {
                    const float g = DetState(b, kLinkDet, c);
                    DetReset(b, kMidDet, c, g);
                    DetReset(b, kSideDet, c, g);
                }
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

            // Character crossfade weight (raised cosine): fade_buf_ is the incoming one's.
            fading_ = fade_[b] < 1.0f;
            if(fading_) // (unread otherwise)
            {
                float f = fade_[b];
                for(int i = 0; i < n; ++i)
                {
                    f            = f + fade_step_ < 1.0f ? f + fade_step_ : 1.0f;
                    fade_buf_[i] = 0.5f - 0.5f * std::cos(kPi * f);
                }
                fade_[b] = f;
            }
            // The FET's and the OPTO's shares of it: w = now + (was - now)(1 - fade).
            const float fet_now  = char_[b] == CompCharacter::kFet ? 1.0f : 0.0f;
            const float fet_was  = fading_ && prev_char_[b] == CompCharacter::kFet ? 1.0f : 0.0f;
            const float opto_now = char_[b] == CompCharacter::kOpto ? 1.0f : 0.0f;
            const float opto_was = fading_ && prev_char_[b] == CompCharacter::kOpto ? 1.0f : 0.0f;

            if(run_link)
            {
                for(int i = 0; i < n; ++i)
                    level_[i] = FastLinToDb(std::fmax(std::fabs(da[i]), std::fabs(dc[i])));
                RunPath(b, kLinkDet, n);
            }
            if(run_ms)
            {
                for(int i = 0; i < n; ++i)
                    level_[i] = FastLinToDb(std::fabs(0.5f * (da[i] + dc[i])));
                RunPath(b, kMidDet, n);
                for(int i = 0; i < n; ++i)
                    level_[i] = FastLinToDb(std::fabs(0.5f * (da[i] - dc[i])));
                RunPath(b, kSideDet, n);
            }

            // Colour on the band's L and R, before the gain: the FET's gain element, the
            // OPTO's tube stage. Either adds DC, which the trackers take out.
            const bool any_fet  = fet_now + fet_was > 0.0f;
            const bool any_opto = opto_now + opto_was > 0.0f;
            const bool colour   = any_fet || any_opto || dc_[b][0] != 0.0f || dc_[b][1] != 0.0f;
            if(colour)
            {
                float dl = dc_[b][0], dr = dc_[b][1];
                for(int i = 0; i < n; ++i)
                {
                    const float u  = fading_ ? 1.0f - fade_buf_[i] : 0.0f;
                    float       cl = 0.0f, cr = 0.0f;
                    if(any_fet)
                    {
                        const float gl  = run_link ? gr_[0][i] : 0.0f;
                        const float gm  = run_ms ? gr_[1][i] : 0.0f;
                        const float gs  = run_ms ? gr_[2][i] : 0.0f;
                        const float ms  = ms_buf_[i];
                        const float g   = std::fmax(gl + (gm - gl) * ms, gl + (gs - gl) * ms);
                        const float amt = (fet_now + (fet_was - fet_now) * u) * fet::ColourAmount(g);
                        cl += fet::FetColour(a[i], amt);
                        cr += fet::FetColour(c[i], amt);
                    }
                    if(any_opto)
                    {
                        const float amt = (opto_now + (opto_was - opto_now) * u) * opto::kTubeAmount;
                        cl += opto::TubeColour(a[i], amt);
                        cr += opto::TubeColour(c[i], amt);
                    }
                    dl += (cl - dl) * k_dc_;
                    dr += (cr - dr) * k_dc_;
                    a[i] += cl - dl;
                    c[i] += cr - dr;
                }
                // let the DC trackers rest at exactly zero once they are negligible
                dc_[b][0] = std::fabs(dl) < 1e-9f ? 0.0f : dl;
                dc_[b][1] = std::fabs(dr) < 1e-9f ? 0.0f : dr;
            }

            const bool still = makeup_[b].Settled(makeup_t_[b]) && weight_[b].Settled(weight_t_[b]);
            const int  mode  = !run_ms ? kGainLink : !run_link ? kGainMs : kGainBlend;
            float      peak;
            if(still)
                peak = mode == kGainLink ? Gain<kGainLink, true>(b, a, c, l, r, n)
                       : mode == kGainMs ? Gain<kGainMs, true>(b, a, c, l, r, n)
                                         : Gain<kGainBlend, true>(b, a, c, l, r, n);
            else
                peak = mode == kGainLink ? Gain<kGainLink, false>(b, a, c, l, r, n)
                       : mode == kGainMs ? Gain<kGainMs, false>(b, a, c, l, r, n)
                                         : Gain<kGainBlend, false>(b, a, c, l, r, n);
            makeup_[b].Settle(makeup_t_[b], 1e-5f);
            weight_[b].Settle(weight_t_[b], 1e-5f);
            gr_peak_[b] = std::fmax(gr_peak_[b], peak);
            if(auto_[b])
            {
                // MAKEUP AUTO: a one-pole over ~3 s of the chunk's mean reduction; the makeup
                // glides to it through its own smoother
                const float mean = gr_sum_ / static_cast<float>(n);
                auto_gr_[b] += (mean - auto_gr_[b]) * static_cast<float>(n) * k_auto_;
                makeup_t_[b] = Clamp(auto_gr_[b], 0.0f, 24.0f);
            }
        }
        ms_ = ms_end;
        sc_ = sc_next;
    }

    // A band's gain, added into l and r; returns the most gain reduction. Specialised on
    // the stereo mode (LINK, M/S, or between them) and on MAKEUP and the band's weight
    // being at rest; every case does the general arithmetic, so the result is the same.
    enum
    {
        kGainLink,
        kGainMs,
        kGainBlend
    };
    template <int kMode, bool kStill>
    float Gain(int b, const float* a, const float* c, float* l, float* r, int n)
    {
        float peak = 0.0f, sum = 0.0f;
        for(int i = 0; i < n; ++i)
        {
            const float makeup = kStill ? makeup_[b].value : makeup_[b].Next(makeup_t_[b], k5_);
            const float weight = kStill ? weight_[b].value : weight_[b].Next(weight_t_[b], k5_);
            float       grm, grs;
            if constexpr(kMode == kGainLink)
                grm = grs = gr_[0][i]; // = gl + (0 - gl) 0
            else if constexpr(kMode == kGainMs)
            {
                grm = gr_[1][i]; // = 0 + (gm - 0) 1
                grs = gr_[2][i];
            }
            else
            {
                // gain reduction per path, crossfaded between modes in dB
                const float ms = ms_buf_[i], gl = gr_[0][i], gm = gr_[1][i], gs = gr_[2][i];
                grm            = gl + (gm - gl) * ms;
                grs            = gl + (gs - gl) * ms;
            }
            const float g_m = weight * FastDbToLin(makeup - grm);
            const float g_s = grm == grs ? g_m : weight * FastDbToLin(makeup - grs);
            const float m   = 0.5f * (a[i] + c[i]);
            const float s   = 0.5f * (a[i] - c[i]);
            l[i] += g_m * m + g_s * s;
            r[i] += g_m * m - g_s * s;
            peak = std::fmax(peak, std::fmax(grm, grs));
            sum += grm;
        }
        gr_sum_ = sum;
        return peak;
    }

    static float Settle(float v, float target, float eps) { return std::fabs(v - target) < eps ? target : v; }

    float     sample_rate_ = kSampleRate;
    Crossover xo_;
    // Detectors per band and path (link, mid, side), one per character.
    CompVca       vca_[kBands][3];
    CompFet       fet_[kBands][3];
    CompOpto      opto_[kBands][3];
    CompCharacter char_[kBands] = {}, prev_char_[kBands] = {}, char_t_[kBands] = {};
    float         fade_[kBands] = {}, fade_step_ = 0.0f;
    bool          fading_ = false;
    float         dc_[kBands][2] = {}, k_dc_ = 0.0f;
    Smooth2   makeup_[kBands], weight_[kBands];
    float     makeup_t_[kBands] = {}, weight_t_[kBands] = {};
    float     ms_ = 0.0f, ms_t_ = 0.0f;
    float     k5_ = 0.0f, k20_ = 0.0f;
    bool      link_running_ = true, ms_running_ = false;
    BlockSmoother sc_oct_;
    Svf2Coefs     sc_;
    Svf2State     sc_state_[2];
    float         gr_peak_[kBands] = {};
    static constexpr float kAutoMakeupS = 3.0f;
    bool          auto_[kBands]    = {};
    float         auto_gr_[kBands] = {}, gr_sum_ = 0.0f, k_auto_ = 0.0f;

    float band_[kBands][2][kMaxBlock];
    float sc_buf_[2][kMaxBlock];
    float level_[kMaxBlock];
    float gr_[3][kMaxBlock];
    float prev_gr_[kMaxBlock];
    float fade_buf_[kMaxBlock];
    float ms_buf_[kMaxBlock];
};

} // namespace pollen::dsp
