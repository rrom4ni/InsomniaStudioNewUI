#pragma once
#include "FxSpec.h"
#include <string>
#include <utility>
#include <vector>

namespace ins
{
struct FxInit
{
    int type;
    bool on;
    std::vector<std::pair<int, float>> values;   // (param index, REAL value)
};

struct FactoryPreset
{
    std::string name;
    std::string bank;           // "Main Vocals" or "Adlibs"
    std::vector<FxInit> slots;  // slot 1..n, remaining slots are Empty
    float outGainDb = 0.f;
};

inline const std::vector<FactoryPreset>& getFactoryPresets()
{
    using namespace idx;
    static const std::vector<FactoryPreset> presets = []
    {
        std::vector<FactoryPreset> p;

        p.push_back ({ "Init Chain", "Main Vocals", {
            { kDynEQ, true, {} },
            { kCompressor, true, { { Comp::Thr, -16.f }, { Comp::Ratio, 2.5f }, { Comp::Makeup, 2.f } } },
            { kDeEsser, true, {} },
            { kReverb, true, { { Rev::Mix, 10.f } } } }, 0.f });

        p.push_back ({ "Midnight Main", "Main Vocals", {
            { kDynEQ, true, { { EQ::B1F, 90.f }, { EQ::B1G, -4.f }, { EQ::B3F, 320.f }, { EQ::B3G, -3.f }, { EQ::B3D, 40.f },
                              { EQ::B5F, 3200.f }, { EQ::B5G, 2.5f }, { EQ::B5Q, 0.9f }, { EQ::B7F, 11000.f }, { EQ::B7G, 3.f } } },
            { kDeEsser, true, { { Ess::Freq, 7200.f }, { Ess::Thr, -30.f }, { Ess::Range, 9.f } } },
            { kCompressor, true, { { Comp::Thr, -20.f }, { Comp::Ratio, 3.5f }, { Comp::Atk, 12.f }, { Comp::Rel, 90.f }, { Comp::Makeup, 3.f } } },
            { kReverb, true, { { Rev::Size, 55.f }, { Rev::Decay, 1.9f }, { Rev::PreDelay, 28.f }, { Rev::Damp, 55.f }, { Rev::Mix, 14.f } } },
            { kDelay, true, { { Dly::TimeL, 280.f }, { Dly::TimeR, 420.f }, { Dly::Fb, 22.f }, { Dly::HighCut, 5000.f }, { Dly::Mix, 10.f } } } }, 0.f });

        p.push_back ({ "Velvet Booth", "Main Vocals", {
            { kDynEQ, true, { { EQ::B1F, 100.f }, { EQ::B1G, -2.f }, { EQ::B3F, 250.f }, { EQ::B3G, 1.5f }, { EQ::B5F, 4500.f }, { EQ::B5G, 1.5f },
                              { EQ::B7F, 9000.f }, { EQ::B7G, 2.f } } },
            { kCompressor, true, { { Comp::Thr, -22.f }, { Comp::Ratio, 4.f }, { Comp::Atk, 6.f }, { Comp::Rel, 140.f }, { Comp::Detect, 1.f }, { Comp::Makeup, 4.f } } },
            { kDeEsser, true, { { Ess::Thr, -32.f }, { Ess::Range, 7.f } } },
            { kReverb, true, { { Rev::Size, 25.f }, { Rev::Decay, 0.7f }, { Rev::PreDelay, 8.f }, { Rev::Mix, 9.f } } } }, 0.f });

        p.push_back ({ "Neon Lead", "Main Vocals", {
            { kDynEQ, true, { { EQ::B1F, 110.f }, { EQ::B1G, -5.f }, { EQ::B3F, 500.f }, { EQ::B3G, -2.f }, { EQ::B5F, 2800.f }, { EQ::B5G, 4.f },
                              { EQ::B7F, 12000.f }, { EQ::B7G, 4.5f } } },
            { kCompressor, true, { { Comp::Thr, -24.f }, { Comp::Ratio, 5.f }, { Comp::Atk, 3.f }, { Comp::Rel, 70.f }, { Comp::Makeup, 5.f } } },
            { kDeEsser, true, { { Ess::Freq, 7800.f }, { Ess::Thr, -34.f }, { Ess::Range, 12.f } } },
            { kFlanger, true, { { Fla::Rate, 0.18f }, { Fla::Depth, 35.f }, { Fla::Fb, 20.f }, { Fla::Mix, 12.f } } },
            { kReverb, true, { { Rev::Size, 65.f }, { Rev::Decay, 2.6f }, { Rev::PreDelay, 35.f }, { Rev::Mix, 18.f } } } }, -1.f });

        p.push_back ({ "Glass Vocal", "Main Vocals", {
            { kDynEQ, true, { { EQ::B1F, 140.f }, { EQ::B1G, -6.f }, { EQ::B3F, 700.f }, { EQ::B3G, -2.5f }, { EQ::B5F, 5000.f }, { EQ::B5G, 3.f },
                              { EQ::B7F, 14000.f }, { EQ::B7G, 5.f } } },
            { kCompressor, true, { { Comp::Thr, -18.f }, { Comp::Ratio, 3.f }, { Comp::Makeup, 2.f } } },
            { kDeEsser, true, { { Ess::Freq, 8500.f }, { Ess::Thr, -30.f }, { Ess::Range, 10.f } } },
            { kDelay, true, { { Dly::Sync, 4.f }, { Dly::Fb, 28.f }, { Dly::PingPong, 1.f }, { Dly::HighCut, 7000.f }, { Dly::Mix, 14.f } } },
            { kReverb, true, { { Rev::Size, 80.f }, { Rev::Decay, 3.4f }, { Rev::PreDelay, 45.f }, { Rev::Damp, 35.f }, { Rev::Mix, 20.f } } } }, -1.f });

        p.push_back ({ "Smoky Room", "Main Vocals", {
            { kDynEQ, true, { { EQ::B1F, 80.f }, { EQ::B1G, -3.f }, { EQ::B3F, 260.f }, { EQ::B3G, 2.f }, { EQ::B5F, 3500.f }, { EQ::B5G, -1.5f },
                              { EQ::B7F, 7500.f }, { EQ::B7G, -3.f } } },
            { kCompressor, true, { { Comp::Thr, -20.f }, { Comp::Ratio, 3.f }, { Comp::Atk, 15.f }, { Comp::Makeup, 3.f } } },
            { kConvolver, true, { { Conv::Mix, 22.f }, { Conv::PreDelay, 12.f }, { Conv::HighCut, 8000.f } } } }, 0.f });

        p.push_back ({ "Moonlit Adlibs", "Adlibs", {
            { kDynEQ, true, { { EQ::B1F, 200.f }, { EQ::B1G, -9.f }, { EQ::B5F, 3000.f }, { EQ::B5G, 3.f }, { EQ::B7F, 10000.f }, { EQ::B7G, 3.f } } },
            { kCompressor, true, { { Comp::Thr, -22.f }, { Comp::Ratio, 4.f }, { Comp::Makeup, 4.f } } },
            { kDeEsser, true, { { Ess::Thr, -30.f }, { Ess::Range, 10.f } } },
            { kDelay, true, { { Dly::TimeL, 330.f }, { Dly::TimeR, 495.f }, { Dly::Fb, 45.f }, { Dly::PingPong, 1.f }, { Dly::HighCut, 5500.f }, { Dly::Mix, 35.f } } },
            { kReverb, true, { { Rev::Size, 70.f }, { Rev::Decay, 3.2f }, { Rev::PreDelay, 40.f }, { Rev::Mix, 28.f } } } }, -1.f });

        p.push_back ({ "Echo Chamber Adlibs", "Adlibs", {
            { kDynEQ, true, { { EQ::B1F, 250.f }, { EQ::B1G, -12.f }, { EQ::B3F, 1000.f }, { EQ::B3G, 2.f }, { EQ::B7F, 8000.f }, { EQ::B7G, -2.f } } },
            { kCompressor, true, { { Comp::Thr, -26.f }, { Comp::Ratio, 6.f }, { Comp::Atk, 4.f }, { Comp::Makeup, 6.f } } },
            { kDelay, true, { { Dly::Sync, 4.f }, { Dly::Fb, 55.f }, { Dly::PingPong, 1.f }, { Dly::LowCut, 300.f }, { Dly::HighCut, 4500.f }, { Dly::Mix, 45.f } } },
            { kReverb, true, { { Rev::Size, 90.f }, { Rev::Decay, 4.5f }, { Rev::PreDelay, 60.f }, { Rev::Damp, 70.f }, { Rev::Mix, 35.f } } } }, -2.f });

        p.push_back ({ "Flange Fever Adlibs", "Adlibs", {
            { kDynEQ, true, { { EQ::B1F, 180.f }, { EQ::B1G, -8.f }, { EQ::B5F, 4000.f }, { EQ::B5G, 3.5f } } },
            { kCompressor, true, { { Comp::Thr, -24.f }, { Comp::Ratio, 5.f }, { Comp::Makeup, 5.f } } },
            { kFlanger, true, { { Fla::Rate, 0.45f }, { Fla::Depth, 75.f }, { Fla::Delay, 2.2f }, { Fla::Fb, 62.f }, { Fla::Mix, 45.f } } },
            { kDelay, true, { { Dly::Sync, 5.f }, { Dly::Fb, 35.f }, { Dly::Mix, 22.f } } },
            { kReverb, true, { { Rev::Decay, 2.2f }, { Rev::Mix, 20.f } } } }, -1.f });

        p.push_back ({ "Cathedral Adlibs", "Adlibs", {
            { kDynEQ, true, { { EQ::B1F, 220.f }, { EQ::B1G, -10.f }, { EQ::B7F, 9000.f }, { EQ::B7G, 2.f } } },
            { kCompressor, true, { { Comp::Thr, -22.f }, { Comp::Ratio, 4.f }, { Comp::Makeup, 4.f } } },
            { kConvolver, true, { { Conv::Mix, 45.f }, { Conv::PreDelay, 30.f }, { Conv::LowCut, 200.f }, { Conv::HighCut, 9000.f } } },
            { kDelay, true, { { Dly::Sync, 2.f }, { Dly::Fb, 30.f }, { Dly::HighCut, 5000.f }, { Dly::Mix, 18.f } } } }, -2.f });

        // ---- presets that use the new modules ------------------------------------------------------
        p.push_back ({ "Clean Take (Gate)", "Main Vocals", {
            { kNoiseGate, true, { { Gate::Thr, -46.f }, { Gate::Range, 35.f }, { Gate::Atk, 0.6f }, { Gate::Hold, 80.f }, { Gate::Rel, 160.f }, { Gate::Hyst, 5.f } } },
            { kDynEQ, true, { { EQ::B1F, 90.f }, { EQ::B1G, -6.f }, { EQ::B2F, 200.f }, { EQ::B2G, -2.f }, { EQ::B3F, 450.f }, { EQ::B3G, -2.5f }, { EQ::B3D, 30.f },
                              { EQ::B5F, 3200.f }, { EQ::B5G, 2.f }, { EQ::B6F, 6500.f }, { EQ::B6G, -1.5f }, { EQ::B6D, 60.f }, { EQ::B7F, 11000.f }, { EQ::B7G, 2.5f } } },
            { kCompressor, true, { { Comp::Thr, -20.f }, { Comp::Ratio, 3.5f }, { Comp::Atk, 10.f }, { Comp::Rel, 100.f }, { Comp::Makeup, 3.f } } },
            { kDeEsser, true, { { Ess::Thr, -32.f }, { Ess::Range, 8.f } } },
            { kLimiter, true, { { Lim::Ceiling, -1.f }, { Lim::Gain, 1.f }, { Lim::Rel, 120.f } } } }, 0.f });

        p.push_back ({ "Wide Chorus Lead", "Main Vocals", {
            { kDynEQ, true, { { EQ::B1F, 100.f }, { EQ::B1G, -4.f }, { EQ::B4F, 1200.f }, { EQ::B4G, -1.5f }, { EQ::B5F, 3000.f }, { EQ::B5G, 3.f }, { EQ::B7F, 12000.f }, { EQ::B7G, 3.5f } } },
            { kCompressor, true, { { Comp::Thr, -21.f }, { Comp::Ratio, 4.f }, { Comp::Atk, 8.f }, { Comp::Makeup, 4.f } } },
            { kDeEsser, true, { { Ess::Thr, -32.f }, { Ess::Range, 9.f } } },
            { kChorus, true, { { Cho::Rate, 0.7f }, { Cho::Depth, 55.f }, { Cho::Delay, 14.f }, { Cho::Voices, 3.f }, { Cho::Spread, 90.f }, { Cho::LowCut, 200.f }, { Cho::Mix, 38.f } } },
            { kReverb, true, { { Rev::Size, 60.f }, { Rev::Decay, 2.2f }, { Rev::PreDelay, 30.f }, { Rev::Mix, 15.f } } },
            { kLimiter, true, { { Lim::Ceiling, -1.f } } } }, -1.f });

        p.push_back ({ "Ghost Vocal", "Adlibs", {
            { kNoiseGate, true, { { Gate::Thr, -48.f }, { Gate::Range, 40.f }, { Gate::Hold, 60.f } } },
            { kDynEQ, true, { { EQ::B1F, 220.f }, { EQ::B1G, -10.f }, { EQ::B5F, 3500.f }, { EQ::B5G, 2.f }, { EQ::B7F, 9000.f }, { EQ::B7G, -2.f } } },
            { kCompressor, true, { { Comp::Thr, -22.f }, { Comp::Ratio, 4.f }, { Comp::Makeup, 4.f } } },
            { kConvolver, true, { { Conv::Mix, 65.f }, { Conv::PreDelay, 0.f }, { Conv::LowCut, 250.f }, { Conv::HighCut, 9000.f }, { Conv::Reverse, 1.f } } },
            { kDelay, true, { { Dly::Sync, 4.f }, { Dly::Fb, 35.f }, { Dly::PingPong, 1.f }, { Dly::HighCut, 5000.f }, { Dly::Mix, 20.f } } },
            { kLimiter, true, { { Lim::Ceiling, -1.5f } } } }, -2.f });

        p.push_back ({ "Reverse Swell Adlibs", "Adlibs", {
            { kDynEQ, true, { { EQ::B1F, 250.f }, { EQ::B1G, -12.f }, { EQ::B4F, 1000.f }, { EQ::B4G, 2.f }, { EQ::B7F, 8000.f }, { EQ::B7G, -2.f } } },
            { kCompressor, true, { { Comp::Thr, -25.f }, { Comp::Ratio, 5.f }, { Comp::Makeup, 5.f } } },
            { kChorus, true, { { Cho::Rate, 0.4f }, { Cho::Depth, 40.f }, { Cho::Voices, 1.f }, { Cho::Mix, 25.f } } },
            { kConvolver, true, { { Conv::Mix, 50.f }, { Conv::PreDelay, 10.f }, { Conv::HighCut, 8000.f }, { Conv::Reverse, 1.f } } },
            { kReverb, true, { { Rev::Size, 85.f }, { Rev::Decay, 3.8f }, { Rev::PreDelay, 50.f }, { Rev::Mix, 22.f } } },
            { kLimiter, true, { { Lim::Ceiling, -1.f } } } }, -2.f });

        return p;
    }();
    return presets;
}

} // namespace ins
