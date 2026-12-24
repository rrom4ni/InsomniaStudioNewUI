#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <vector>

// =============================================================================
//  Insomnia Studio - effect types and parameter tables.
//
//  Every slot in the chain has one "type" and kMaxParams generic parameters that
//  are stored normalised (0..1) in the host.  Each effect type describes how
//  those normalised values map to real units (Hz, dB, ms ...) in the tables
//  below, so one set of host parameters can drive any effect.
// =============================================================================
namespace ins
{
constexpr int kNumSlots  = 10;
constexpr int kMaxParams = 32;
constexpr int kEqBands   = 7;

enum FxType
{
    kEmpty = 0,
    kDynEQ,
    kCompressor,
    kDeEsser,
    kReverb,
    kFlanger,
    kConvolver,
    kDelay,
    kNoiseGate,      // new types are always appended: saved presets store the type as a number
    kChorus,
    kLimiter,
    kNumTypes
};

// Order in which effects are offered in menus and pickers.
inline const std::array<int, kNumTypes - 1>& displayOrder()
{
    static const std::array<int, kNumTypes - 1> order = { kNoiseGate, kDynEQ, kCompressor, kDeEsser, kChorus,
                                                         kFlanger, kDelay, kReverb, kConvolver, kLimiter };
    return order;
}

inline const char* fxName (int t)
{
    static const char* names[] = { "Empty", "Dynamic EQ", "Compressor", "De-esser",
                                   "Reverb", "Flanger", "Convolver", "Delay", "Noise Gate", "Chorus", "Limiter" };
    return names[juce::jlimit (0, kNumTypes - 1, t)];
}

inline const char* fxShortName (int t)
{
    static const char* names[] = { "Empty", "EQ", "Compressor", "De-esser",
                                   "Reverb", "Flanger", "Convolver", "Delay", "Gate", "Chorus", "Limiter" };
    return names[juce::jlimit (0, kNumTypes - 1, t)];
}

enum class Kind { Continuous, Toggle, Choice };

struct ParamSpec
{
    const char* name;
    float minV, maxV, defV;
    float centre;          // > 0 : value that sits in the middle of the slider (skew)
    const char* unit;      // e.g. " dB"
    int decimals;
    Kind kind;
    const char* choices;   // "A|B|C" for Kind::Choice
};

// --- indices of each effect's parameters (must match the tables below) -------
namespace idx
{
    // 7 bands x (Freq, Gain, Q, Dyn), then the shared detector / output controls
    namespace EQ   { enum { B1F = 0, B1G, B1Q, B1D, B2F, B2G, B2Q, B2D, B3F, B3G, B3Q, B3D, B4F, B4G, B4Q, B4D,
                            B5F, B5G, B5Q, B5D, B6F, B6G, B6Q, B6D, B7F, B7G, B7Q, B7D,
                            Thr, Atk, Rel, Out, Count }; }
    namespace Comp { enum { Thr = 0, Ratio, Atk, Rel, Knee, Makeup, Mix, ScHpf, Detect, Count }; }
    namespace Ess  { enum { Freq = 0, Width, Thr, Range, Atk, Rel, Mode, Listen, Count }; }
    namespace Rev  { enum { Size = 0, Decay, PreDelay, Damp, LowCut, HighCut, WidthP, Mod, Mix, Count }; }
    namespace Fla  { enum { Rate = 0, Depth, Delay, Fb, Stereo, Shape, Mix, Count }; }
    namespace Conv { enum { Mix = 0, PreDelay, Gain, LowCut, HighCut, Reverse, Count }; }
    namespace Dly  { enum { TimeL = 0, TimeR, Sync, Fb, PingPong, LowCut, HighCut, Mix, Count }; }
    namespace Gate { enum { Thr = 0, Range, Atk, Hold, Rel, Hyst, ScHpf, ScLpf, Count }; }
    namespace Cho  { enum { Rate = 0, Depth, Delay, Voices, Spread, Fb, LowCut, HighCut, Mix, Count }; }
    namespace Lim  { enum { Ceiling = 0, Gain, Rel, Count }; }
}

// --- little helpers to keep the tables readable -------------------------------
inline ParamSpec C (const char* n, float mn, float mx, float df, float centre = 0.f,
                    const char* unit = "", int dec = 1)
{
    return { n, mn, mx, df, centre, unit, dec, Kind::Continuous, "" };
}

inline ParamSpec T (const char* n, bool df = false)
{
    return { n, 0.f, 1.f, df ? 1.f : 0.f, 0.f, "", 0, Kind::Toggle, "" };
}

inline ParamSpec Ch (const char* n, const char* choices, int df = 0)
{
    const int num = juce::StringArray::fromTokens (choices, "|", "").size();
    return { n, 0.f, (float) (num - 1), (float) df, 0.f, "", 0, Kind::Choice, choices };
}

inline const std::vector<ParamSpec>& specsFor (int type)
{
    static const std::array<std::vector<ParamSpec>, kNumTypes> table = []
    {
        std::array<std::vector<ParamSpec>, kNumTypes> t;

        // ---- Dynamic EQ : 7 bands (low shelf, 5 bells, high shelf) -------------------
        {
            auto& v = t[kDynEQ];
            static const char* names[7][4] = {
                { "B1 Freq", "B1 Gain", "B1 Q", "B1 Dyn" }, { "B2 Freq", "B2 Gain", "B2 Q", "B2 Dyn" },
                { "B3 Freq", "B3 Gain", "B3 Q", "B3 Dyn" }, { "B4 Freq", "B4 Gain", "B4 Q", "B4 Dyn" },
                { "B5 Freq", "B5 Gain", "B5 Q", "B5 Dyn" }, { "B6 Freq", "B6 Gain", "B6 Q", "B6 Dyn" },
                { "B7 Freq", "B7 Gain", "B7 Q", "B7 Dyn" } };
            const float f[7] = { 80.f, 200.f, 500.f, 1200.f, 3000.f, 6500.f, 11000.f };
            const float q[7] = { 0.7f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.7f };
            for (int b = 0; b < 7; ++b)
            {
                v.push_back (C (names[b][0], 20.f, 20000.f, f[b], 1000.f, " Hz", 0));
                v.push_back (C (names[b][1], -18.f, 18.f, 0.f, 0.f, " dB", 1));
                v.push_back (C (names[b][2], 0.2f, 10.f, q[b], 1.2f, "", 2));
                v.push_back (C (names[b][3], 0.f, 100.f, 0.f, 0.f, "%", 0));
            }
            v.push_back (C ("Threshold", -60.f, 0.f, -24.f, 0.f, " dB", 1));
            v.push_back (C ("Attack", 0.5f, 100.f, 8.f, 10.f, " ms", 1));
            v.push_back (C ("Release", 10.f, 1000.f, 120.f, 120.f, " ms", 0));
            v.push_back (C ("Output", -12.f, 12.f, 0.f, 0.f, " dB", 1));
        }

        // ---- Compressor -------------------------------------------------------
        t[kCompressor] = {
            C ("Threshold", -60.f, 0.f, -18.f, 0.f, " dB", 1),
            C ("Ratio", 1.f, 20.f, 3.f, 4.f, ":1", 1),
            C ("Attack", 0.1f, 200.f, 10.f, 12.f, " ms", 1),
            C ("Release", 5.f, 1500.f, 120.f, 150.f, " ms", 0),
            C ("Knee", 0.f, 24.f, 6.f, 0.f, " dB", 1),
            C ("Makeup", -12.f, 24.f, 0.f, 0.f, " dB", 1),
            C ("Mix", 0.f, 100.f, 100.f, 0.f, "%", 0),
            C ("SC HPF", 20.f, 500.f, 20.f, 100.f, " Hz", 0),
            Ch ("Detect", "Peak|RMS", 0)
        };

        // ---- De-esser ---------------------------------------------------------
        t[kDeEsser] = {
            C ("Frequency", 2000.f, 12000.f, 6500.f, 6000.f, " Hz", 0),
            C ("Width", 0.5f, 4.f, 1.5f, 1.5f, " Q", 2),
            C ("Threshold", -60.f, 0.f, -28.f, 0.f, " dB", 1),
            C ("Range", 0.f, 24.f, 10.f, 0.f, " dB", 1),
            C ("Attack", 0.05f, 20.f, 1.f, 2.f, " ms", 2),
            C ("Release", 5.f, 200.f, 40.f, 40.f, " ms", 0),
            Ch ("Mode", "Split|Wide", 0),
            T ("Listen", false)
        };

        // ---- Reverb (feedback delay network) ----------------------------------
        t[kReverb] = {
            C ("Size", 0.f, 100.f, 50.f, 0.f, "%", 0),
            C ("Decay", 0.2f, 10.f, 2.0f, 2.0f, " s", 2),
            C ("Pre-Delay", 0.f, 200.f, 20.f, 40.f, " ms", 0),
            C ("Damping", 0.f, 100.f, 50.f, 0.f, "%", 0),
            C ("Low Cut", 20.f, 1000.f, 100.f, 150.f, " Hz", 0),
            C ("High Cut", 1000.f, 20000.f, 12000.f, 7000.f, " Hz", 0),
            C ("Width", 0.f, 100.f, 100.f, 0.f, "%", 0),
            C ("Modulation", 0.f, 100.f, 30.f, 0.f, "%", 0),
            C ("Mix", 0.f, 100.f, 25.f, 0.f, "%", 0)
        };

        // ---- Flanger ----------------------------------------------------------
        t[kFlanger] = {
            C ("Rate", 0.05f, 10.f, 0.3f, 0.8f, " Hz", 2),
            C ("Depth", 0.f, 100.f, 60.f, 0.f, "%", 0),
            C ("Delay", 0.1f, 10.f, 1.5f, 2.f, " ms", 2),
            C ("Feedback", -95.f, 95.f, 40.f, 0.f, "%", 0),
            C ("Stereo", 0.f, 180.f, 90.f, 0.f, " deg", 0),
            Ch ("Shape", "Sine|Triangle", 0),
            C ("Mix", 0.f, 100.f, 50.f, 0.f, "%", 0)
        };

        // ---- Convolver --------------------------------------------------------
        t[kConvolver] = {
            C ("Mix", 0.f, 100.f, 30.f, 0.f, "%", 0),
            C ("Pre-Delay", 0.f, 250.f, 0.f, 40.f, " ms", 0),
            C ("Gain", -24.f, 12.f, 0.f, 0.f, " dB", 1),
            C ("Low Cut", 20.f, 1000.f, 20.f, 150.f, " Hz", 0),
            C ("High Cut", 1000.f, 20000.f, 20000.f, 7000.f, " Hz", 0),
            T ("Reverse", false)
        };

        // ---- Delay ------------------------------------------------------------
        t[kDelay] = {
            C ("Time L", 1.f, 2000.f, 375.f, 400.f, " ms", 0),
            C ("Time R", 1.f, 2000.f, 500.f, 400.f, " ms", 0),
            Ch ("Sync", "Off|1/2|1/4|1/8 D|1/8|1/8 T|1/16 D|1/16|1/16 T", 0),
            C ("Feedback", 0.f, 95.f, 40.f, 0.f, "%", 0),
            T ("Ping-Pong", false),
            C ("Low Cut", 20.f, 2000.f, 100.f, 250.f, " Hz", 0),
            C ("High Cut", 1000.f, 20000.f, 8000.f, 6000.f, " Hz", 0),
            C ("Mix", 0.f, 100.f, 30.f, 0.f, "%", 0)
        };

        // ---- Noise gate ---------------------------------------------------------------
        t[kNoiseGate] = {
            C ("Threshold", -80.f, 0.f, -45.f, 0.f, " dB", 1),
            C ("Range", 0.f, 80.f, 40.f, 0.f, " dB", 1),
            C ("Attack", 0.05f, 50.f, 1.0f, 5.f, " ms", 2),
            C ("Hold", 0.f, 500.f, 50.f, 80.f, " ms", 0),
            C ("Release", 5.f, 2000.f, 150.f, 200.f, " ms", 0),
            C ("Hysteresis", 0.f, 12.f, 4.f, 0.f, " dB", 1),
            C ("SC HPF", 20.f, 2000.f, 80.f, 300.f, " Hz", 0),
            C ("SC LPF", 500.f, 20000.f, 12000.f, 5000.f, " Hz", 0)
        };

        // ---- Chorus -------------------------------------------------------------------
        t[kChorus] = {
            C ("Rate", 0.05f, 8.f, 0.8f, 1.0f, " Hz", 2),
            C ("Depth", 0.f, 100.f, 50.f, 0.f, "%", 0),
            C ("Delay", 5.f, 30.f, 12.f, 0.f, " ms", 1),
            Ch ("Voices", "1|2|3|4|5|6", 2),
            C ("Spread", 0.f, 100.f, 80.f, 0.f, "%", 0),
            C ("Feedback", -50.f, 50.f, 0.f, 0.f, "%", 0),
            C ("Low Cut", 20.f, 1000.f, 100.f, 150.f, " Hz", 0),
            C ("High Cut", 1000.f, 20000.f, 12000.f, 7000.f, " Hz", 0),
            C ("Mix", 0.f, 100.f, 40.f, 0.f, "%", 0)
        };

        // ---- Limiter ------------------------------------------------------------------
        t[kLimiter] = {
            C ("Ceiling", -12.f, 0.f, -1.0f, 0.f, " dB", 1),
            C ("Gain", 0.f, 18.f, 0.f, 0.f, " dB", 1),
            C ("Release", 10.f, 1000.f, 120.f, 150.f, " ms", 0)
        };

        return t;
    }();

    return table[(size_t) juce::jlimit (0, kNumTypes - 1, type)];
}

// The parameter shown on the "Simple" tab for each effect type.
inline int mainParamFor (int type)
{
    switch (type)
    {
        case kDynEQ:      return idx::EQ::B4G;
        case kCompressor: return idx::Comp::Thr;
        case kDeEsser:    return idx::Ess::Thr;
        case kReverb:     return idx::Rev::Mix;
        case kFlanger:    return idx::Fla::Mix;
        case kConvolver:  return idx::Conv::Mix;
        case kDelay:      return idx::Dly::Mix;
        case kNoiseGate:  return idx::Gate::Thr;
        case kChorus:     return idx::Cho::Mix;
        case kLimiter:    return idx::Lim::Ceiling;
        default:          return 0;
    }
}

// --- value conversion ---------------------------------------------------------
inline juce::NormalisableRange<float> rangeFor (const ParamSpec& s)
{
    juce::NormalisableRange<float> r (s.minV, s.maxV);
    if (s.centre > s.minV && s.centre < s.maxV)
        r.setSkewForCentre (s.centre);
    return r;
}

inline float toReal (const ParamSpec& s, float norm)
{
    norm = juce::jlimit (0.f, 1.f, norm);
    if (s.kind == Kind::Toggle) return norm >= 0.5f ? 1.f : 0.f;
    if (s.kind == Kind::Choice) return std::round (norm * s.maxV);
    return rangeFor (s).convertFrom0to1 (norm);
}

inline float toNorm (const ParamSpec& s, float real)
{
    if (s.kind == Kind::Toggle) return real >= 0.5f ? 1.f : 0.f;
    if (s.kind == Kind::Choice) return s.maxV > 0.f ? juce::jlimit (0.f, 1.f, real / s.maxV) : 0.f;
    return rangeFor (s).convertTo0to1 (juce::jlimit (s.minV, s.maxV, real));
}

inline float defaultNorm (int type, int k)
{
    const auto& v = specsFor (type);
    return k < (int) v.size() ? toNorm (v[(size_t) k], v[(size_t) k].defV) : 0.f;
}

inline juce::String formatValue (const ParamSpec& s, float real)
{
    if (s.kind == Kind::Toggle) return real >= 0.5f ? "On" : "Off";
    if (s.kind == Kind::Choice)
    {
        auto items = juce::StringArray::fromTokens (s.choices, "|", "");
        return items[juce::jlimit (0, items.size() - 1, (int) std::lround (real))];
    }
    return juce::String (real, s.decimals) + s.unit;
}

inline float parseValue (const ParamSpec& s, const juce::String& text, float fallback)
{
    if (s.kind == Kind::Toggle)
        return (text.containsIgnoreCase ("on") || text.trim() == "1") ? 1.f : 0.f;

    if (s.kind == Kind::Choice)
    {
        auto items = juce::StringArray::fromTokens (s.choices, "|", "");
        for (int i = 0; i < items.size(); ++i)
            if (items[i].equalsIgnoreCase (text.trim()))
                return (float) i;
        return fallback;
    }

    auto digits = text.retainCharacters ("-0123456789.");
    if (digits.isEmpty()) return fallback;
    float v = digits.getFloatValue();
    if (text.containsIgnoreCase ("k") && juce::String (s.unit).contains ("Hz")) v *= 1000.f;
    return juce::jlimit (s.minV, s.maxV, v);
}

} // namespace ins
