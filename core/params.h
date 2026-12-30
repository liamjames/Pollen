// Pollen core: the parameter table and the parameter store. Platform-free.
//
// One table describes every parameter (ARCHITECTURE.md, Parameters): name, range,
// default, how its raw integer steps map to physical units, which page lists it, and
// how it is stored. The UI, presets, storage and the engine mapping all read it.
//
//   - ParamId values are the storage key: stable, never reused, never renumbered.
//     New parameters are appended. The table is indexed by ParamId (checked at
//     compile time), and `order` gives the place on its page.
//   - Values are raw int32 steps, so storage and presets are exact. ToPhysical()
//     maps steps to Hz, dB, ms...; ToRaw() is its nearest inverse.
//   - Curves: kLinear  value = raw * a
//             kLog     value = a * 10^(raw / b)   (b steps a decade; decades land exactly)
//             kEnum    value = raw, names[raw]
//     kOffAtMin: raw == min means OFF (value 0); the curve starts at min + 1.
//   - Per-band compressor parameters are three consecutive ids per setting, one per band
//     (BandId()); their names are <= 7 characters so the UI can prefix the band
//     (`ALL RELEASE`).
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>

namespace pollen::core
{
enum class Curve : uint8_t
{
    kLinear,
    kLog,
    kEnum,
};
enum class Unit : uint8_t
{
    kNone,
    kDb,
    kHz,
    kMs,
    kPct,
    kRatio,
    kMin,
    kSec,
    kDbOct, // dB per octave
    kDbSec, // dB per second
    kBpm,
    kBeat, // whole beats, signed (DOWNBEAT)
    kVolt, // volts, signed, 0.1 V (the CV outs' OFFSET)
};
enum class Page : uint8_t
{
    kNone, // not on a page (UI state)
    kHome,
    kScope,
    kGlitch,
    kClock,
    kEq,
    kComp,
    kSat,
    kLimit,
    kCv,
    kKnobs,
    kPresets,
    kSystem,
    kDebug, // ARCHITECTURE.md, Diagnostics: in the ring only with SYSTEM -> DEBUG PAGE ON
    kMidi,  // appended: the page you were on is saved by its number (ui::kRing has the order)
};
constexpr int kNumPages = 15;

namespace flag
{
    constexpr uint16_t kKnob     = 1 << 0; // a knob adds to it (the stored value is the BASE)
    constexpr uint16_t kCv       = 1 << 1; // the knob's CV adds too
    constexpr uint16_t kSaved    = 1 << 2; // in the current-settings record
    constexpr uint16_t kPreset   = 1 << 3; // in a preset (the sound)
    constexpr uint16_t kSmooth   = 1 << 4; // glides when it changes
    constexpr uint16_t kXfade    = 1 << 5; // a switch: crossfaded
    constexpr uint16_t kBand     = 1 << 6; // one of three per-band ids
    constexpr uint16_t kOffAtMin = 1 << 7; // raw == min reads OFF
    constexpr uint16_t kAutoAtMin = 1 << 8; // raw == min reads AUTO (the firmware works the value out)
    constexpr uint16_t kDetail    = 1 << 9; // on its page only with SYSTEM -> DETAIL ON (TARGETS.md, P3)
    constexpr uint16_t kOut       = 1 << 10; // one of six per-CV-out ids (OutId); the CV page's OUT picks which
} // namespace flag

// Append only. The comments give the page order.
enum class ParamId : uint16_t
{
    // SYSTEM
    kBypass,
    kInTrim,
    kBrightness,
    kSaver,
    kBoot,
    kKnobPop,
    // UI state, restored at power-up
    kUiPage,
    kUiHomeView,
    kUiPreset, // 0 none, 1-8 factory F1-F8, 9-24 user U1-U16
    kUiEdited, // the loaded preset has been changed since it was loaded or saved
    // EQ
    kEqOn,
    kHpf,
    kHpfSlope,
    kLowGain,
    kLowFreq,
    kBellGain,
    kBellFreq,
    kBellQ,
    kHighGain,
    kHighFreq,
    kTilt,
    // COMP
    kCompOn,
    kCompChar,                         // 3 bands each from here
    kCompThresh = kCompChar + 3,
    kCompRatio  = kCompThresh + 3,
    kCompKnee   = kCompRatio + 3,
    kCompAttack = kCompKnee + 3,
    kCompRelease = kCompAttack + 3,
    kCompMakeup = kCompRelease + 3,
    kCompSolo   = kCompMakeup + 3,
    kCompMute   = kCompSolo + 3,
    kXoverLo    = kCompMute + 3,
    kXoverHi,
    kStereo,
    kScHpf,
    kCompDrive,
    // SAT
    kSatOn,
    kSatType,
    kSatDrive,
    kSatMix,
    kSatOutput,
    // LIMIT
    kLimOn,
    kCeiling,
    kLimDrive,
    kLookahead,
    kLimRelease,
    kLimRelMode,
    kTruePeak,
    kOutput, // M3: the mini R OUTPUT level (appended: ids are storage keys)
    // SCOPE (M4)
    kScopeView,
    kScopeSlot,
    kScopeSource,
    kScopeAvg,
    kScopeTilt,
    kScopeRange,
    kScopeChannel,
    kScopeNorm,
    kScopeFall,
    kGate, // F3: the input gate (SYSTEM, after IN TRIM; appended: ids are storage keys)
    kDebugPage, // M3: SYSTEM -> DEBUG PAGE adds the DEBUG page to the ring
    kScopeFrom, // M4: what CAPTURE puts in the slot (the average or a preset curve, or CLEAR)
    // CLOCK (M5)
    kClockPpqn,
    kBarLen,
    kClockOut,
    kClockDelay,
    kIntBpm,
    kClockDownbeat, // M5 follow-up C4: moves beat 1 by whole beats; not saved, 0 at each new lock
    // GLITCH (M6)
    kGlitchOn,
    kGlitchType,
    kGlitchGrid,
    kGlitchLength,
    kGlitchTrigger,
    kGlitchQuantise,
    kGlitchMix,
    kGlitchSmooth,
    kGlitchDecay,
    kGlitchFilter,
    kGlitchFiltAmt,
    kGlitchCrush,
    kGlitchRandom,
    kGlitchChance,
    kGlitchVariation,
    // M7 part 1 (docs/plans/TARGETS.md)
    kWidth,       // K8: the side's gain
    kCompBalance, // SHIFT + K6: COMP's drive tilted between the low and high bands
    kGlitchTone,  // SHIFT + K8: the GLITCH FILTER, -100 (LP) .. 0 (off) .. +100 (HP)
    kDetail,      // SYSTEM: DETAIL, every setting on the pages (off: the creative ones)
    kUiTarget,    // whose target is in use: 0 none, 1-24 a preset's (kUiPreset's numbers), 25/26 a take (retired), 32+ a built-in reference
    // M7 part 2: the CV outs (docs/plans/M7.md, U1-U3). Six ids each, one per out (OutId())
    kCvSource,
    kCvPolarity   = kCvSource + 6,
    kCvOffset     = kCvPolarity + 6,
    kClockRSource = kCvOffset + 6, // CLOCK R's gate: OFF, GLITCH, BEAT, BAR, CLOCK
    // MIDI (docs/plans/M7.md, U5-U10)
    kMidiChannel, // 1-16, OMNI
    kMidiProgram, // PROG CHANGE: program changes load presets
    kClockSource, // CLOCK -> SOURCE: AUTO, SYNC, MIDI (U7)

    kCount
};
constexpr int kNumParams = static_cast<int>(ParamId::kCount);
constexpr int kNumBands  = 3;

constexpr int     Index(ParamId id) { return static_cast<int>(id); }
constexpr ParamId BandId(ParamId first, int band) { return static_cast<ParamId>(Index(first) + band); }
constexpr int     kNumCvOuts = 6;
constexpr ParamId OutId(ParamId first, int out) { return static_cast<ParamId>(Index(first) + out); }

struct ParamDef
{
    ParamId            id;
    const char*        name; // <= 10 characters (<= 7 with kBand)
    int32_t            min, max, def;
    Curve              curve;
    Unit               unit;
    float              a, b;  // see the curves above
    const char* const* names; // kEnum: max - min + 1 names, each <= 7 characters
    Page               page;
    uint8_t            order;      // place on the page
    uint16_t           flags;
    int32_t            knob_range; // kKnob: raw steps across the knob's travel
};

// kUiTarget's values past the presets' 1-24: 25/26 a take of IN / OUT (MATCH -> CAPTURE,
// retired 2026-12-13: a state saved with one still loads it); from kTargetRef0, built-in
// reference target k (core/ref_targets.h; room for 64).
constexpr int32_t kTargetTakeIn = 25, kTargetTakeOut = 26, kTargetRef0 = 32, kTargetRefMax = kTargetRef0 + 63;

namespace names
{
    inline constexpr const char* kOffOn[]     = {"OFF", "ON"};
    inline constexpr const char* kBoot[]      = {"LAST", "INIT", "F1", "F2", "F3", "F4", "F5", "F6", "F7",
                                                 "F8", "U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8",
                                                 "U9", "U10", "U11", "U12", "U13", "U14", "U15", "U16"};
    inline constexpr const char* kPresetSlot[] = {"-", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8",
                                                  "U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8", "U9",
                                                  "U10", "U11", "U12", "U13", "U14", "U15", "U16"};
    inline constexpr const char* kKnobPop[]   = {"TOUCH", "PAGE", "OFF"};
    inline constexpr const char* kPages[]     = {"-",    "HOME", "MATCH", "GLITCH", "CLOCK",   "TONE",  "COMP",
                                                 "SAT",  "LIMIT", "CV",   "KNOBS",  "PRESETS", "SYSTEM", "DEBUG", "MIDI"};
    inline constexpr const char* kHomeView[]  = {"METERS", "BIG", "MATCH"};
    inline constexpr const char* kSlope[]     = {"12DB", "24DB"};
    inline constexpr const char* kChar[]      = {"VCA", "FET", "OPTO"};
    inline constexpr const char* kStereo[]    = {"LINK", "M/S"};
    inline constexpr const char* kSatType[]   = {"TAPE", "XFORMER", "TUBE"};
    inline constexpr const char* kRelMode[]   = {"FIXED", "AUTO"};
    inline constexpr const char* kTruePeak[]  = {"OFF", "2X", "4X"};
    inline constexpr const char* kScopeView[] = {"OVERLAY", "DIFF", "AVG"};
    inline constexpr const char* kScopeSlot[] = {"R1", "R2", "R3", "R4"};
    inline constexpr const char* kScopeSrc[]  = {"OUT", "IN"};
    inline constexpr const char* kScopeFrom[] = {"AVG", "FLAT", "WARM", "BRIGHT", "CLEAR"};
    inline constexpr const char* kScopeChan[] = {"MONO", "L", "R", "SIDE"};
    // CV out sources (docs/plans/M7.md, U2): core::CvSource's order
    inline constexpr const char* kCvSrc[] = {"OFF",    "GR LO",  "GR MD", "GR HI",  "GR LIM", "DIFF L", "DIFF M",
                                             "DIFF H", "ENV",    "RANDOM", "IN LVL", "OUT LVL", "BEAT",  "BAR"};
    inline constexpr const char* kCvPol[] = {"0-5V", "+-5V", "0--5V", "INV"};
    inline constexpr const char* kClockR[] = {"OFF", "GLITCH", "BEAT", "BAR", "CLOCK"};
    inline constexpr const char* kMidiChan[] = {"1", "2",  "3",  "4",  "5",  "6",  "7",  "8", "9",
                                                "10", "11", "12", "13", "14", "15", "16", "OMNI"};
    inline constexpr const char* kClockSrc[] = {"AUTO", "SYNC", "MIDI"}; // core::ClockSource
    inline constexpr const char* kPpqn[]      = {"1", "2", "4", "8", "24"}; // core::kPpqnValues
    inline constexpr const char* kClockOut[]  = {"OFF", "BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "PULSE"};
    // GLITCH (M6): dsp::kTypeNames' order; note values in whole notes (1/4 is a beat), BAR
    // is BAR LEN's beats (core::GridBeats, LengthBeats)
    // the ten types, then RANDOM (a type drawn at each press: TARGETS.md, The glitch, held)
    inline constexpr const char* kGlitchType[] = {"REPEAT", "ROLL", "REVERSE", "STOP", "START", "PITCH",
                                                  "SKIP",   "GRAIN", "CHOP",   "CRUSH", "RANDOM"};
    inline constexpr const char* kGrid[]       = {"1/64", "1/32T", "1/64D", "1/32", "1/16T", "1/32D",
                                                  "1/16", "1/8T",  "1/16D", "1/8",  "1/4T",  "1/8D",
                                                  "1/4",  "1/2T",  "1/4D",  "1/2",  "1/2D",  "1 BAR"};
    inline constexpr const char* kLength[]     = {"1/16", "1/8", "1 BEAT", "2 BEAT", "1 BAR", "2 BAR", "4 BAR"};
    inline constexpr const char* kTrigger[]    = {"MOMENT", "1 SHOT"};
    inline constexpr const char* kQuantise[]   = {"OFF", "GRID", "BEAT", "BAR"};
    inline constexpr const char* kMixMode[]    = {"INSERT", "MIX", "GATE"};
    inline constexpr const char* kFilter[]     = {"OFF", "LP", "HP"};
} // namespace names

// Character raw values, in the UI's order.
enum class CharRaw : int32_t
{
    kVca,
    kFet,
    kOpto,
};

namespace detail
{
    using namespace flag;
    constexpr uint16_t kSound = kSaved | kPreset;

    constexpr ParamDef Lin(ParamId id, const char* n, int32_t lo, int32_t hi, int32_t def, float scale, Unit u, Page p,
                           uint8_t order, uint16_t f, int32_t knob = 0)
    {
        return {id, n, lo, hi, def, Curve::kLinear, u, scale, 0.0f, nullptr, p, order, f, knob};
    }
    constexpr ParamDef Log(ParamId id, const char* n, int32_t lo, int32_t hi, int32_t def, float a, float per_decade,
                           Unit u, Page p, uint8_t order, uint16_t f)
    {
        return {id, n, lo, hi, def, Curve::kLog, u, a, per_decade, nullptr, p, order, f, 0};
    }
    template <int N>
    constexpr ParamDef Enum(ParamId id, const char* n, const char* const (&nm)[N], int32_t def, Page p, uint8_t order,
                            uint16_t f)
    {
        return {id, n, 0, N - 1, def, Curve::kEnum, Unit::kNone, 0.0f, 0.0f, nm, p, order, f, 0};
    }
    constexpr ParamDef Knobbed(ParamDef d, int32_t range)
    {
        d.flags |= kKnob | kCv;
        d.knob_range = range;
        return d;
    }
    constexpr ParamDef Banded(ParamDef d, int band)
    {
        d.id = BandId(d.id, band);
        d.flags |= kBand;
        return d;
    }

    // Per-band settings: one definition, three ids. COMP page order: BAND (UI only) is 0,
    // then CHAR 1, THRESH 2 ... MUTE 9; then the globals.
    constexpr ParamDef kBandDefs[] = {
        Enum(ParamId::kCompChar, "CHAR", names::kChar, 0, Page::kComp, 1, kSound | kXfade),
        Lin(ParamId::kCompThresh, "THRESH", -480, 0, -120, 0.1f, Unit::kDb, Page::kComp, 2, kSound | kSmooth | kDetail),
        Lin(ParamId::kCompRatio, "RATIO", 10, 500, 40, 0.1f, Unit::kRatio, Page::kComp, 3, kSound | kSmooth),
        Lin(ParamId::kCompKnee, "KNEE", 0, 240, 60, 0.1f, Unit::kDb, Page::kComp, 4, kSound | kSmooth | kDetail),
        Log(ParamId::kCompAttack, "ATTACK", -40, 80, 40, 1.0f, 40.0f, Unit::kMs, Page::kComp, 5, kSound | kSmooth),
        Log(ParamId::kCompRelease, "RELEASE", 40, 139, 87, 1.0f, 40.0f, Unit::kMs, Page::kComp, 6, kSound | kSmooth),
        // MAKEUP: AUTO at the bottom (raw -121, the default; P6), then -12 .. +24 dB
        Lin(ParamId::kCompMakeup, "MAKEUP", -121, 240, -121, 0.1f, Unit::kDb, Page::kComp, 7,
            kSound | kSmooth | kAutoAtMin | kDetail),
        Enum(ParamId::kCompSolo, "SOLO", names::kOffOn, 0, Page::kComp, 8, kSound | kSmooth | kDetail),
        Enum(ParamId::kCompMute, "MUTE", names::kOffOn, 0, Page::kComp, 9, kSound | kSmooth | kDetail),
    };

    constexpr ParamDef kOne[] = {
        Enum(ParamId::kBypass, "BYPASS", names::kOffOn, 0, Page::kSystem, 0, kSaved | kXfade),
        Lin(ParamId::kInTrim, "IN TRIM", -240, 240, 0, 0.1f, Unit::kDb, Page::kSystem, 1, kSaved | kSmooth | kDetail),
        Lin(ParamId::kBrightness, "BRIGHTNESS", 1, 16, 8, 1.0f, Unit::kNone, Page::kSystem, 2, kSaved),
        Lin(ParamId::kSaver, "SAVER", 0, 60, 10, 1.0f, Unit::kMin, Page::kSystem, 3, kSaved | kOffAtMin),
        Enum(ParamId::kBoot, "BOOT", names::kBoot, 0, Page::kSystem, 4, kSaved),
        Enum(ParamId::kKnobPop, "KNOB POP", names::kKnobPop, 0, Page::kKnobs, 8, kSaved),
        Enum(ParamId::kUiPage, "PAGE", names::kPages, 1, Page::kNone, 0, kSaved),
        Enum(ParamId::kUiHomeView, "HOME VIEW", names::kHomeView, 0, Page::kNone, 0, kSaved),
        Enum(ParamId::kUiPreset, "PRESET", names::kPresetSlot, 0, Page::kNone, 0, kSaved),
        Enum(ParamId::kUiEdited, "EDITED", names::kOffOn, 0, Page::kNone, 0, kSaved),

        Enum(ParamId::kEqOn, "BLOCK", names::kOffOn, 1, Page::kEq, 0, kSound | kXfade),
        // 80 steps a decade (~1/24 octave) on every frequency: 100 Hz, 1 kHz, 10 kHz exact
        Log(ParamId::kHpf, "HPF", 23, 94, 23, 10.0f, 80.0f, Unit::kHz, Page::kEq, 1, kSound | kSmooth | kOffAtMin),
        Enum(ParamId::kHpfSlope, "HPF SLOPE", names::kSlope, 0, Page::kEq, 2, kSound | kXfade | kDetail),
        Lin(ParamId::kLowGain, "LOW GAIN", -120, 120, 0, 0.1f, Unit::kDb, Page::kEq, 3,
            kSound | kSmooth | kKnob | kCv | kDetail, 240),
        Log(ParamId::kLowFreq, "LOW FREQ", 38, 118, 80, 10.0f, 80.0f, Unit::kHz, Page::kEq, 4, kSound | kSmooth),
        // MID (K4): the bell, named for its knob since M7
        Lin(ParamId::kBellGain, "MID GAIN", -120, 120, 0, 0.1f, Unit::kDb, Page::kEq, 5,
            kSound | kSmooth | kKnob | kCv | kDetail, 240),
        Log(ParamId::kBellFreq, "MID FREQ", 80, 232, 160, 10.0f, 80.0f, Unit::kHz, Page::kEq, 6, kSound | kSmooth),
        Log(ParamId::kBellQ, "MID Q", -21, 24, -6, 1.0f, 40.0f, Unit::kNone, Page::kEq, 7, kSound | kSmooth),
        Lin(ParamId::kHighGain, "HIGH GAIN", -120, 120, 0, 0.1f, Unit::kDb, Page::kEq, 8,
            kSound | kSmooth | kKnob | kCv | kDetail, 240),
        Log(ParamId::kHighFreq, "HIGH FREQ", 184, 256, 232, 10.0f, 80.0f, Unit::kHz, Page::kEq, 9, kSound | kSmooth),
        Lin(ParamId::kTilt, "TILT", -120, 120, 0, 0.1f, Unit::kDb, Page::kEq, 10, kSound | kSmooth | kDetail),

        Enum(ParamId::kCompOn, "BLOCK", names::kOffOn, 1, Page::kComp, 0, kSound | kXfade),
        Log(ParamId::kXoverLo, "XOVER LO", 62, 136, 86, 10.0f, 80.0f, Unit::kHz, Page::kComp, 10, kSound | kSmooth | kDetail),
        Log(ParamId::kXoverHi, "XOVER HI", 160, 240, 192, 10.0f, 80.0f, Unit::kHz, Page::kComp, 11, kSound | kSmooth | kDetail),
        Enum(ParamId::kStereo, "STEREO", names::kStereo, 0, Page::kComp, 12, kSound | kXfade),
        Log(ParamId::kScHpf, "SC HPF", 23, 104, 23, 10.0f, 80.0f, Unit::kHz, Page::kComp, 13,
            kSound | kSmooth | kOffAtMin | kDetail),
        Lin(ParamId::kCompDrive, "COMP", 0, 360, 0, 0.1f, Unit::kDb, Page::kKnobs, 5, kSound | kSmooth | kKnob | kCv | kDetail, 360),

        Enum(ParamId::kSatOn, "BLOCK", names::kOffOn, 1, Page::kSat, 0, kSound | kXfade),
        Enum(ParamId::kSatType, "TYPE", names::kSatType, 0, Page::kSat, 1, kSound | kXfade),
        Lin(ParamId::kSatDrive, "DRIVE", 0, 480, 0, 0.1f, Unit::kDb, Page::kSat, 2, kSound | kSmooth | kKnob | kCv | kDetail, 480),
        Lin(ParamId::kSatMix, "MIX", 0, 100, 100, 0.01f, Unit::kPct, Page::kSat, 3, kSound | kSmooth),
        Lin(ParamId::kSatOutput, "OUTPUT", -120, 120, 0, 0.1f, Unit::kDb, Page::kSat, 4, kSound | kSmooth | kDetail),

        Enum(ParamId::kLimOn, "BLOCK", names::kOffOn, 1, Page::kLimit, 0, kSound | kXfade),
        Lin(ParamId::kCeiling, "CEILING", -120, 0, -3, 0.1f, Unit::kDb, Page::kLimit, 1, kSound | kSmooth | kDetail),
        Lin(ParamId::kLimDrive, "LIMIT", 0, 300, 0, 0.1f, Unit::kDb, Page::kLimit, 2, kSound | kSmooth | kKnob | kDetail, 300),
        Lin(ParamId::kLookahead, "LOOKAHEAD", 10, 50, 20, 0.1f, Unit::kMs, Page::kLimit, 3, kSound | kXfade),
        Log(ParamId::kLimRelease, "RELEASE", 40, 120, 76, 1.0f, 40.0f, Unit::kMs, Page::kLimit, 4, kSound | kSmooth),
        Enum(ParamId::kLimRelMode, "REL MODE", names::kRelMode, 1, Page::kLimit, 5, kSound | kXfade),
        Enum(ParamId::kTruePeak, "TRUE PEAK", names::kTruePeak, 2, Page::kLimit, 6, kSound | kXfade | kDetail),

        // The rig's output level, not the sound: saved, never in a preset. No knob since M7
        // (the ceiling lands on 0 dBFS, TARGETS.md): SYSTEM with DETAIL on; at -60 dB silent.
        Lin(ParamId::kOutput, "OUTPUT", -600, 0, 0, 0.1f, Unit::kDb, Page::kSystem, 1, kSaved | kSmooth | kDetail),

        // SCOPE (SCOPE.md, Spectrum scope): the rig's, saved, never in a preset. Order 2 is
        // CAPTURE (a UI action).
        Enum(ParamId::kScopeView, "VIEW", names::kScopeView, 0, Page::kNone, 0, kSaved), // retired with the plot (2026-12-13)
        Enum(ParamId::kScopeSlot, "SLOT", names::kScopeSlot, 0, Page::kNone, 1, kSaved),
        Enum(ParamId::kScopeSource, "SOURCE", names::kScopeSrc, 0, Page::kNone, 3, kSaved), // retired: the analyser hears OUT (2026-12-13)
        Lin(ParamId::kScopeAvg, "AVG TIME", 30, 100, 50, 0.1f, Unit::kSec, Page::kNone, 4, kSaved | kDetail),
        Lin(ParamId::kScopeTilt, "TILT", 0, 9, 9, 0.5f, Unit::kDbOct, Page::kScope, 5, kSaved | kDetail),
        Lin(ParamId::kScopeRange, "RANGE", 2, 4, 3, 12.0f, Unit::kDb, Page::kScope, 6, kSaved | kDetail),
        Enum(ParamId::kScopeChannel, "CHANNEL", names::kScopeChan, 0, Page::kNone, 7, kSaved), // retired: in mono (2026-12-13)
        Enum(ParamId::kScopeNorm, "NORMALISE", names::kOffOn, 1, Page::kNone, 8, kSaved | kDetail),
        Lin(ParamId::kScopeFall, "FALL", 5, 60, 20, 1.0f, Unit::kDbSec, Page::kScope, 9, kSaved | kDetail),

        // The input gate (fix list F3): the rig's, saved, never in a preset. Shares IN TRIM's
        // place, so it follows it on SYSTEM. dBFS at the input; OFF at the bottom.
        Lin(ParamId::kGate, "GATE", -900, -400, -700, 0.1f, Unit::kDb, Page::kSystem, 1, kSaved | kOffAtMin),
        // ARCHITECTURE.md, Diagnostics: off by default; ON adds the DEBUG page to the ring.
        Enum(ParamId::kDebugPage, "DEBUG PAGE", names::kOffOn, 0, Page::kSystem, 5, kSaved | kDetail),
        // SCOPE: FROM, then CAPTURE (a UI action, three turns) puts it in SLOT.
        Enum(ParamId::kScopeFrom, "FROM", names::kScopeFrom, 0, Page::kNone, 2, kSaved),

        // CLOCK (M5, UX.md): the rig's, saved, never in a preset. PPQN of the clock on SYNC;
        // BAR LEN in beats (the pips, ROLL's bar, CLK OUT BAR); what Clock L carries
        // (core::ClockDiv) and how late; the tempo with no clock (taps set it too).
        // SOURCE (U7): AUTO follows MIDI clock while it arrives, else SYNC (core/clock_source.h)
        Enum(ParamId::kClockSource, "SOURCE", names::kClockSrc, 0, Page::kClock, 0, kSaved | kDetail),
        Enum(ParamId::kClockPpqn, "PPQN", names::kPpqn, 2, Page::kClock, 1, kSaved | kDetail),
        Lin(ParamId::kBarLen, "BAR LEN", 1, 16, 4, 1.0f, Unit::kNone, Page::kClock, 2, kSaved | kDetail),
        Enum(ParamId::kClockOut, "CLK OUT", names::kClockOut, 3, Page::kClock, 3, kSaved),
        // OUT DELAY: AUTO (raw -1, the default; plan C5) follows the audio's latency
        Lin(ParamId::kClockDelay, "OUT DELAY", -1, 500, -1, 0.1f, Unit::kMs, Page::kClock, 4, kSaved | kAutoAtMin | kDetail),
        Lin(ParamId::kIntBpm, "INT BPM", 400, 3000, 1200, 0.1f, Unit::kBpm, Page::kClock, 5, kSaved),
        Lin(ParamId::kClockDownbeat, "DOWNBEAT", -15, 15, 0, 1.0f, Unit::kBeat, Page::kClock, 6, 0),

        // GLITCH (M6, docs/plans/M6.md; held since M7, TARGETS.md): the sound, so in presets.
        // No page of its own: K1 TYPE, K2 VARIATION, SHIFT + K1 GRID, SHIFT + K2 DECAY then
        // PITCH, SHIFT + K8 the GLITCH FILTER (core::ToGlitch). GRID and QUANTISE's BASEs are on
        // CLOCK, DECAY's on KNOBS. The rest went with the page (Page::kNone): their ids stay
        // as storage keys, and ToGlitch ignores them. Glitches take their settings at each
        // repeat, through the splice, so none of these needs smoothing.
        Enum(ParamId::kGlitchOn, "GLITCH", names::kOffOn, 1, Page::kNone, 0, kSound | kXfade),
        Knobbed(Enum(ParamId::kGlitchType, "TYPE", names::kGlitchType, 0, Page::kNone, 0, kSound), 10),
        Enum(ParamId::kGlitchGrid, "GRID", names::kGrid, 6, Page::kClock, 8, kSound | kDetail),
        Enum(ParamId::kGlitchLength, "LENGTH", names::kLength, 2, Page::kNone, 0, kSound),
        Enum(ParamId::kGlitchTrigger, "TRIGGER", names::kTrigger, 0, Page::kNone, 0, kSound),
        Enum(ParamId::kGlitchQuantise, "GLT QUANT", names::kQuantise, 1, Page::kClock, 7, kSound),
        Enum(ParamId::kGlitchMix, "MIX MODE", names::kMixMode, 0, Page::kNone, 0, kSound),
        Lin(ParamId::kGlitchSmooth, "SMOOTH", 5, 100, 20, 0.1f, Unit::kMs, Page::kNone, 0, kSound),
        // DECAY then PITCH (SHIFT + K2): 0-100% each repeat quieter, then on to 200% with
        // DECAY full and the repeats dropping to -12 st
        Lin(ParamId::kGlitchDecay, "DECAY", 0, 200, 0, 0.01f, Unit::kPct, Page::kKnobs, 11, kSound),
        Enum(ParamId::kGlitchFilter, "FILTER", names::kFilter, 0, Page::kNone, 0, kSound),
        Lin(ParamId::kGlitchFiltAmt, "FILTER AMT", 0, 100, 50, 0.01f, Unit::kPct, Page::kNone, 0, kSound),
        Lin(ParamId::kGlitchCrush, "CRUSH", 0, 100, 0, 0.01f, Unit::kPct, Page::kNone, 0, kSound),
        Lin(ParamId::kGlitchRandom, "RANDOM", 0, 100, 0, 0.01f, Unit::kPct, Page::kNone, 0, kSound),
        Lin(ParamId::kGlitchChance, "CHANCE", 0, 100, 0, 0.01f, Unit::kPct, Page::kNone, 0, kSound),
        Lin(ParamId::kGlitchVariation, "VARIATION", 0, 100, 0, 0.01f, Unit::kPct, Page::kNone, 0,
            kSound | kKnob | kCv, 100),

        // M7 part 1 (docs/plans/TARGETS.md). WIDTH on K8, centred on its BASE (+-100%);
        // BALANCE on SHIFT + K6: + drives the high band harder and the low band less.
        Lin(ParamId::kWidth, "WIDTH", 0, 200, 100, 0.01f, Unit::kPct, Page::kKnobs, 9, kSound | kSmooth | kKnob | kCv | kDetail, 200),
        Lin(ParamId::kCompBalance, "BALANCE", -120, 120, 0, 0.1f, Unit::kDb, Page::kComp, 14, kSound | kSmooth | kDetail),
        // The GLITCH FILTER (SHIFT + K8): one control for FILTER and FILTER AMT on the repeats
        Lin(ParamId::kGlitchTone, "GLT FILTER", -100, 100, 0, 0.01f, Unit::kPct, Page::kKnobs, 12, kSound),
        // DETAIL (TARGETS.md, P3): off, the pages show what you'd choose; on, everything
        Enum(ParamId::kDetail, "DETAIL", names::kOffOn, 0, Page::kSystem, 0, kSaved),
        Lin(ParamId::kUiTarget, "TARGET", 0, kTargetRefMax, 0, 1.0f, Unit::kNone, Page::kNone, 0, kSaved),
        Enum(ParamId::kClockRSource, "CLOCK R", names::kClockR, 1, Page::kCv, 4, kSaved),
        // MIDI: the rig's, saved, never in a preset. The page adds LEARN and CLEAR LEARN (UI
        // actions) between these two; the learnt CCs are core::MidiMap's.
        Enum(ParamId::kMidiChannel, "CHANNEL", names::kMidiChan, 0, Page::kMidi, 0, kSaved),
        Enum(ParamId::kMidiProgram, "PRG CHANGE", names::kOffOn, 1, Page::kMidi, 3, kSaved),
    };

    // The CV outs: one definition, six ids (Outed), each out's own default source (outs 1-4
    // gain reduction, 5 the glitch envelope, 6 random: the M6 wiring). CV page order: OUT (UI
    // only) 0, SOURCE 1, POLARITY 2, OFFSET 3, then CLOCK R. The rig's: saved, never in a preset.
    constexpr ParamDef Outed(ParamDef d, int out, int32_t def)
    {
        d.id  = OutId(d.id, out);
        d.def = def;
        d.flags |= kOut;
        return d;
    }
    constexpr int32_t kCvSourceDef[kNumCvOuts]   = {1, 2, 3, 4, 8, 9}; // GR LO, MD, HI, LIM, ENV, RANDOM
    constexpr int32_t kCvPolarityDef[kNumCvOuts] = {0, 0, 0, 0, 0, 1}; // 0-5V; RANDOM +-5V
    constexpr ParamDef kOutDefs[] = {
        Enum(ParamId::kCvSource, "SOURCE", names::kCvSrc, 0, Page::kCv, 1, kSaved),
        Enum(ParamId::kCvPolarity, "POLARITY", names::kCvPol, 0, Page::kCv, 2, kSaved),
        Lin(ParamId::kCvOffset, "OFFSET", -50, 50, 0, 0.1f, Unit::kVolt, Page::kCv, 3, kSaved),
    };

    struct Table
    {
        ParamDef def[kNumParams];
    };
    constexpr Table Build()
    {
        Table t{};
        for(const ParamDef& d : kOne)
            t.def[Index(d.id)] = d;
        for(const ParamDef& d : kBandDefs)
            for(int b = 0; b < kNumBands; ++b)
                t.def[Index(d.id) + b] = Banded(d, b);
        for(int o = 0; o < kNumCvOuts; ++o)
        {
            t.def[Index(ParamId::kCvSource) + o]   = Outed(kOutDefs[0], o, kCvSourceDef[o]);
            t.def[Index(ParamId::kCvPolarity) + o] = Outed(kOutDefs[1], o, kCvPolarityDef[o]);
            t.def[Index(ParamId::kCvOffset) + o]   = Outed(kOutDefs[2], o, 0);
        }
        return t;
    }
    inline constexpr Table kTable = Build();

    constexpr int Len(const char* s)
    {
        int n = 0;
        while(s[n])
            ++n;
        return n;
    }
    constexpr bool Valid()
    {
        for(int i = 0; i < kNumParams; ++i)
        {
            const ParamDef& d = kTable.def[i];
            if(d.name == nullptr || Index(d.id) != i || d.min > d.max || d.def < d.min || d.def > d.max)
                return false;
            if(Len(d.name) > ((d.flags & kBand) ? 7 : 10))
                return false;
            if(d.curve == Curve::kEnum)
                for(int k = 0; k <= d.max - d.min; ++k)
                    if(Len(d.names[k]) > 7)
                        return false;
            if(d.curve == Curve::kLog && d.b <= 0.0f)
                return false;
        }
        return true;
    }
    static_assert(Valid(), "every id defined once, at its index; ranges, defaults and name lengths valid");
} // namespace detail

constexpr const ParamDef& Def(ParamId id) { return detail::kTable.def[Index(id)]; }
constexpr const ParamDef& Def(int index) { return detail::kTable.def[index]; }

constexpr int32_t Clamp(ParamId id, int32_t raw)
{
    const ParamDef& d = Def(id);
    return raw < d.min ? d.min : raw > d.max ? d.max : raw;
}
constexpr bool IsOff(ParamId id, int32_t raw) { return (Def(id).flags & flag::kOffAtMin) && raw <= Def(id).min; }
constexpr bool IsAuto(ParamId id, int32_t raw) { return (Def(id).flags & flag::kAutoAtMin) && raw <= Def(id).min; }

// Raw steps -> physical value (dB, Hz, ms, ratio, 0..1 for %, the index for enums; 0 when OFF).
inline float ToPhysical(ParamId id, int32_t raw)
{
    const ParamDef& d = Def(id);
    raw               = Clamp(id, raw);
    if(IsOff(id, raw))
        return 0.0f;
    switch(d.curve)
    {
        case Curve::kLinear: return static_cast<float>(raw) * d.a;
        case Curve::kLog: return d.a * std::pow(10.0f, static_cast<float>(raw) / d.b);
        case Curve::kEnum: break;
    }
    return static_cast<float>(raw);
}

// The nearest raw step to a physical value (0 for an OFF-at-min parameter reads OFF).
inline int32_t ToRaw(ParamId id, float value)
{
    const ParamDef& d = Def(id);
    float           r = value;
    if((d.flags & flag::kOffAtMin) && value == 0.0f && (d.min > 0 || d.max < 0))
        return d.min; // OFF reads as 0, outside the range (GATE: -89.9..-40 dB)
    if(d.curve == Curve::kLinear)
        r = value / d.a;
    else if(d.curve == Curve::kLog)
    {
        if(value <= 0.0f)
            return d.min;
        r = d.b * std::log10(value / d.a);
    }
    int32_t raw = static_cast<int32_t>(std::lround(r));
    if((d.flags & flag::kOffAtMin) && value > 0.0f && raw <= d.min)
        raw = d.min + 1;
    return Clamp(id, raw);
}

// A plain set of raw values: a preset or record being built, decoded or applied.
struct ParamSet
{
    int32_t raw[kNumParams];

    void Defaults()
    {
        for(int i = 0; i < kNumParams; ++i)
            raw[i] = Def(i).def;
    }
    int32_t Get(ParamId id) const { return raw[Index(id)]; }
    void    Set(ParamId id, int32_t v) { raw[Index(id)] = Clamp(id, v); }
    float   Physical(ParamId id) const { return ToPhysical(id, Get(id)); }
    void    SetPhysical(ParamId id, float v) { Set(id, ToRaw(id, v)); }
};

// The live values, shared by the main loop (edits) and the audio callback (reads every
// block, applies commands). Each value is one 32-bit word: lock-free and never torn.
class ParamStore
{
  public:
    ParamStore() {}

    void Defaults()
    {
        for(int i = 0; i < kNumParams; ++i)
            raw_[i].store(Def(i).def, std::memory_order_relaxed);
        edits_.store(0, std::memory_order_relaxed);
    }

    int32_t Get(ParamId id) const { return raw_[Index(id)].load(std::memory_order_relaxed); }
    float   Physical(ParamId id) const { return ToPhysical(id, Get(id)); }

    // Clamps; true if the value changed.
    bool Set(ParamId id, int32_t v)
    {
        v = Clamp(id, v);
        return raw_[Index(id)].exchange(v, std::memory_order_relaxed) != v;
    }

    // A user edit (encoder, reset to default): marks the loaded preset as edited if the
    // parameter is part of a preset, and counts towards the autosave.
    bool Edit(ParamId id, int32_t v)
    {
        if(!Set(id, v))
            return false;
        if(Def(id).flags & flag::kPreset)
            Set(ParamId::kUiEdited, 1);
        edits_.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    // An encoder turn: numbers stop at their ends, enums wrap (UX.md, Controls).
    bool Step(ParamId id, int32_t steps)
    {
        const ParamDef& d = Def(id);
        int32_t         v = Get(id) + steps;
        if(d.curve == Curve::kEnum)
        {
            const int32_t n = d.max - d.min + 1;
            v               = d.min + ((v - d.min) % n + n) % n;
        }
        return Edit(id, v);
    }

    // Edits so far, for the autosave timer. Commands that change values count once.
    uint32_t Edits() const { return edits_.load(std::memory_order_relaxed); }
    void     Touch() { edits_.fetch_add(1, std::memory_order_relaxed); }

    void Snapshot(ParamSet& out) const
    {
        for(int i = 0; i < kNumParams; ++i)
            out.raw[i] = raw_[i].load(std::memory_order_relaxed);
    }
    // Writes the values whose flags include any of `mask` (all of them for mask 0).
    void Apply(const ParamSet& in, uint16_t mask = 0)
    {
        for(int i = 0; i < kNumParams; ++i)
            if(mask == 0 || (Def(i).flags & mask))
                raw_[i].store(Clamp(static_cast<ParamId>(i), in.raw[i]), std::memory_order_relaxed);
    }

  private:
    std::atomic<int32_t>  raw_[kNumParams];
    std::atomic<uint32_t> edits_{0};
};

} // namespace pollen::core
