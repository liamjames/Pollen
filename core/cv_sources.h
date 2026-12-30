// Pollen core: what the CV outs send (docs/plans/M7.md, CV outs, U2-U3). Platform-free.
//
// Each of the six outs has a SOURCE, a POLARITY and an OFFSET (core/params.h, OutId). A
// source is a value in 0..1 (unipolar: gain reduction, envelope, levels, ramps) or -1..1
// (bipolar: the band differences, random); POLARITY maps it to volts:
//
//   0-5V    unipolar 0..5 V (a bipolar source is moved up: -1..1 -> 0..5 V)
//   +-5V    bipolar -5..5 V (a unipolar source is spread: 0..1 -> -5..5 V)
//   0--5V   0..-5 V
//   INV     5..0 V
//
// then OFFSET adds, and the result is clamped to the jack's -5..5 V. OFF sends OFFSET alone
// (a fixed voltage, 0 V by default). The audio callback
// works the volts out once a block (1 kHz) from CvInputs; the level followers run there.
#pragma once
#include <cmath>
#include <cstdint>

namespace pollen::core
{
// SOURCE's values, in names::kCvSrc's order.
enum class CvSource : uint8_t
{
    kOff,
    kGrLo,
    kGrMid,
    kGrHi,
    kGrLim,
    kDiffL,
    kDiffM,
    kDiffH,
    kEnv,
    kRandom,
    kInLevel,
    kOutLevel,
    kBeat,
    kBar,
    kCount
};

enum class CvPolarity : uint8_t
{
    kUni,    // 0-5V
    kBi,     // +-5V
    kNeg,    // 0--5V
    kInvert, // INV, 5-0 V
};

// Everything a source can read, as the callback has it each block.
struct CvInputs
{
    float gr_db[3]    = {};   // each compressor band's gain reduction, dB (positive)
    float lim_gr_db   = 0.0f; // the limiter's
    float diff_db[3]  = {};   // target minus live in each band, dB (0 with no target)
    float env         = 0.0f; // the glitch's repeat envelope, 0..1
    float random      = 0.0f; // the glitch's random value, -1..1
    float in_db       = -120.0f, out_db = -120.0f; // the level followers, dBFS
    float beat_phase  = 0.0f, bar_phase = 0.0f;    // 0..1, from the clock grid
};

constexpr float kCvGrFullDb   = 12.0f; // 0-12 dB of gain reduction -> the full unipolar range
constexpr float kCvDiffFullDb = 10.0f; // +-10 dB of difference -> the full bipolar range
constexpr float kCvLevelFloor = -60.0f; // -60..0 dBFS -> 0..1

inline bool CvBipolar(CvSource s) { return s == CvSource::kDiffL || s == CvSource::kDiffM || s == CvSource::kDiffH || s == CvSource::kRandom; }

inline float CvClamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// The source's value: 0..1, or -1..1 for a bipolar one.
inline float CvValue(CvSource s, const CvInputs& in)
{
    switch(s)
    {
        case CvSource::kOff: return 0.0f;
        case CvSource::kGrLo: return CvClamp(in.gr_db[0] / kCvGrFullDb, 0.0f, 1.0f);
        case CvSource::kGrMid: return CvClamp(in.gr_db[1] / kCvGrFullDb, 0.0f, 1.0f);
        case CvSource::kGrHi: return CvClamp(in.gr_db[2] / kCvGrFullDb, 0.0f, 1.0f);
        case CvSource::kGrLim: return CvClamp(in.lim_gr_db / kCvGrFullDb, 0.0f, 1.0f);
        case CvSource::kDiffL: return CvClamp(in.diff_db[0] / kCvDiffFullDb, -1.0f, 1.0f);
        case CvSource::kDiffM: return CvClamp(in.diff_db[1] / kCvDiffFullDb, -1.0f, 1.0f);
        case CvSource::kDiffH: return CvClamp(in.diff_db[2] / kCvDiffFullDb, -1.0f, 1.0f);
        case CvSource::kEnv: return CvClamp(in.env, 0.0f, 1.0f);
        case CvSource::kRandom: return CvClamp(in.random, -1.0f, 1.0f);
        case CvSource::kInLevel: return CvClamp(1.0f - in.in_db / kCvLevelFloor, 0.0f, 1.0f);
        case CvSource::kOutLevel: return CvClamp(1.0f - in.out_db / kCvLevelFloor, 0.0f, 1.0f);
        case CvSource::kBeat: return CvClamp(in.beat_phase, 0.0f, 1.0f);
        case CvSource::kBar: return CvClamp(in.bar_phase, 0.0f, 1.0f);
        case CvSource::kCount: break;
    }
    return 0.0f;
}

// Volts at the jack for a source through POLARITY and OFFSET (offset in volts).
inline float CvVolts(CvSource s, CvPolarity p, float offset_v, const CvInputs& in)
{
    const float x   = CvValue(s, in);
    const float uni = CvBipolar(s) ? 0.5f * (x + 1.0f) : x;  // 0..1
    const float bi  = CvBipolar(s) ? x : 2.0f * x - 1.0f;    // -1..1
    float       v   = 0.0f;
    if(s != CvSource::kOff)
        switch(p)
        {
            case CvPolarity::kUni: v = 5.0f * uni; break;
            case CvPolarity::kBi: v = 5.0f * bi; break;
            case CvPolarity::kNeg: v = -5.0f * uni; break;
            case CvPolarity::kInvert: v = 5.0f - 5.0f * uni; break;
        }
    return CvClamp(v + offset_v, -5.0f, 5.0f);
}

// IN LVL / OUT LVL: a peak follower in dB, 10 ms up and 300 ms down (one-pole on the dB
// value, run once a block on the block's peak).
class LevelFollower
{
  public:
    LevelFollower() {}
    void Init(float block_rate_hz)
    {
        up_   = 1.0f - std::exp(-1.0f / (0.010f * block_rate_hz));
        down_ = 1.0f - std::exp(-1.0f / (0.300f * block_rate_hz));
        db_   = -120.0f;
    }
    float Process(float peak)
    {
        const float x = peak > 1e-6f ? 20.0f * std::log10(peak) : -120.0f;
        db_ += (x - db_) * (x > db_ ? up_ : down_);
        return db_;
    }
    float Db() const { return db_; }

  private:
    float up_ = 1.0f, down_ = 1.0f, db_ = -120.0f;
};

} // namespace pollen::core
