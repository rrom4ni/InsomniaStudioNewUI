#pragma once
#include "FxSpec.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <algorithm>
#include <memory>
#include <vector>

// =============================================================================
//  Insomnia Studio - DSP.  Header only, no GUI dependencies.
// =============================================================================
namespace ins
{
inline float dbToGain (float db) noexcept { return std::exp (db * 0.115129255f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-6f)); }

struct FxContext
{
    double sampleRate = 44100.0;
    double bpm        = 120.0;
};

// -----------------------------------------------------------------------------
//  Biquad (RBJ cookbook, double precision, transposed direct form II)
// -----------------------------------------------------------------------------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() noexcept { z1 = z2 = 0; }

    inline float process (float x) noexcept
    {
        const double xd = x;
        const double y = b0 * xd + z1;
        z1 = b1 * xd - a1 * y + z2;
        z2 = b2 * xd - a2 * y;
        return (float) y;
    }

    void copyCoeffsTo (Biquad& o) const noexcept { o.b0 = b0; o.b1 = b1; o.b2 = b2; o.a1 = a1; o.a2 = a2; }

    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2) noexcept
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }

    static double clampF (double f, double sr) noexcept { return juce::jlimit (10.0, sr * 0.49, f); }

    void makePeak (double sr, double f, double gainDb, double q) noexcept
    {
        f = clampF (f, sr); q = std::max (q, 0.05);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (1.0 + al * A, -2.0 * cs, 1.0 - al * A, 1.0 + al / A, -2.0 * cs, 1.0 - al / A);
    }

    void makeLowShelf (double sr, double f, double gainDb, double q) noexcept
    {
        f = clampF (f, sr); q = std::max (q, 0.05);
        const double A = std::pow (10.0, gainDb / 40.0), sqA = std::sqrt (A);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (A * ((A + 1) - (A - 1) * cs + 2 * sqA * al),
             2 * A * ((A - 1) - (A + 1) * cs),
             A * ((A + 1) - (A - 1) * cs - 2 * sqA * al),
             (A + 1) + (A - 1) * cs + 2 * sqA * al,
             -2 * ((A - 1) + (A + 1) * cs),
             (A + 1) + (A - 1) * cs - 2 * sqA * al);
    }

    void makeHighShelf (double sr, double f, double gainDb, double q) noexcept
    {
        f = clampF (f, sr); q = std::max (q, 0.05);
        const double A = std::pow (10.0, gainDb / 40.0), sqA = std::sqrt (A);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (A * ((A + 1) + (A - 1) * cs + 2 * sqA * al),
             -2 * A * ((A - 1) + (A + 1) * cs),
             A * ((A + 1) + (A - 1) * cs - 2 * sqA * al),
             (A + 1) - (A - 1) * cs + 2 * sqA * al,
             2 * ((A - 1) - (A + 1) * cs),
             (A + 1) - (A - 1) * cs - 2 * sqA * al);
    }

    void makeLowpass (double sr, double f, double q = 0.7071) noexcept
    {
        f = clampF (f, sr);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + al, -2 * cs, 1 - al);
    }

    void makeHighpass (double sr, double f, double q = 0.7071) noexcept
    {
        f = clampF (f, sr);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + al, -2 * cs, 1 - al);
    }

    void makeBandpass (double sr, double f, double q) noexcept   // constant 0 dB peak
    {
        f = clampF (f, sr); q = std::max (q, 0.05);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cs = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (al, 0.0, -al, 1 + al, -2 * cs, 1 - al);
    }

    double magnitudeDb (double f, double sr) const noexcept
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cw = std::cos (w), sw = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b0 + b1 * cw + b2 * c2, ni = -(b1 * sw + b2 * s2);
        const double dr = 1.0 + a1 * cw + a2 * c2, di = -(a1 * sw + a2 * s2);
        return 10.0 * std::log10 (std::max ((nr * nr + ni * ni) / (dr * dr + di * di), 1.0e-20));
    }
};

// -----------------------------------------------------------------------------
struct EnvFollower
{
    float env = 0.f, aA = 0.f, aR = 0.f;

    void setTimes (double sr, float atkMs, float relMs) noexcept
    {
        aA = (float) std::exp (-1.0 / (sr * std::max (0.01f, atkMs) * 0.001));
        aR = (float) std::exp (-1.0 / (sr * std::max (0.01f, relMs) * 0.001));
    }

    inline float process (float x) noexcept
    {
        const float c = x > env ? aA : aR;
        env = c * env + (1.f - c) * x;
        return env;
    }
};

// Circular delay line with linear interpolation. read (0) = most recent pushed sample.
struct DelayBuf
{
    std::vector<float> buf;
    int size = 0, pos = 0;

    void init (int n) { size = std::max (n, 4); buf.assign ((size_t) size, 0.f); pos = 0; }
    void clear()      { std::fill (buf.begin(), buf.end(), 0.f); pos = 0; }

    inline void push (float x) noexcept { buf[(size_t) pos] = x; if (++pos >= size) pos = 0; }

    // Integer index maths only: a float read position loses precision on long
    // buffers and can round up to exactly `size`, which is one past the end.
    inline float read (float d) const noexcept
    {
        d = juce::jlimit (0.f, (float) (size - 3), d);
        const int di = (int) d;
        const float fr = d - (float) di;
        int i0 = pos - 1 - di;  if (i0 < 0) i0 += size;      // sample `di` steps back
        int i1 = i0 - 1;        if (i1 < 0) i1 += size;      // one sample older
        return buf[(size_t) i0] * (1.f - fr) + buf[(size_t) i1] * fr;
    }
};

// Parameter smoother that jumps straight to the first value it is given after a
// reset (so a freshly activated slot never ramps in from a stale setting).
struct Smoothed
{
    juce::SmoothedValue<float> v;
    bool snap = true;

    void prepare (double sr, double seconds) { v.reset (sr, seconds); snap = true; }
    void jump() noexcept { snap = true; }
    void set (float target) noexcept
    {
        if (snap) { v.setCurrentAndTargetValue (target); snap = false; }
        else      { v.setTargetValue (target); }
    }
    float next() noexcept { return v.getNextValue(); }
};

// -----------------------------------------------------------------------------
class Effect
{
public:
    virtual ~Effect() = default;
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void reset() = 0;
    // p = parameters in REAL units (see FxSpec.h tables)
    virtual void process (float* l, float* r, int n, const float* p, const FxContext& ctx) = 0;
    // Called instead of process() while the slot is switched off. Only effects that add latency
    // (the limiter) override it, so that switching them off does not shift the audio in time.
    virtual void processBypassed (float*, float*, int) {}

    std::atomic<float> meter { 0.0f };   // gain reduction in dB (<= 0), read by the UI
};

// =============================================================================
//  Dynamic EQ : 4 bands. Each band has a static gain and a "Dyn" amount.
//  With Dyn > 0 the band's gain is only applied when the signal in that band
//  rises above the threshold (de-essing / de-harshing / dynamic boosts).
// =============================================================================
//  Dynamic EQ : 7 bands (low shelf, 5 bells, high shelf). Each band has a static gain and
//  a "Dyn" amount. With Dyn > 0 the band's gain is only applied when the signal in that
//  band rises above the threshold (de-essing / de-harshing / dynamic boosts).
//
//  Solo: monitoring aid, never saved. Mode 1 plays only the frequency region of one band,
//  mode 2 plays an arbitrary band-pass ("audition"). Both listen to the INPUT of the EQ.
// =============================================================================
class DynEQFx : public Effect
{
public:
    static constexpr int kBands = kEqBands;

    std::atomic<int>   soloMode { 0 };      // 0 = off, 1 = selected band, 2 = free audition
    std::atomic<int>   soloBand { 0 };
    std::atomic<float> soloFreq { 1000.f };
    std::atomic<float> soloQ    { 2.f };

    void prepare (double sr, int) override { sampleRate = sr; reset(); }

    void reset() override
    {
        for (int b = 0; b < kBands; ++b)
        {
            fl[b].reset(); fr[b].reset(); det[b].reset();
            env[b].env = 0.f; curGain[b] = 0.f;
            appliedGain[b] = 1.0e9f; appliedF[b] = -1.f; appliedQ[b] = -1.f; detF[b] = -1.f; detQ[b] = -1.f;
        }
        resetSolo();
        soloMix = 0.f;
    }

    static void makeBand (Biquad& bq, int b, double sr, double f, double g, double q)
    {
        if (b == 0)               bq.makeLowShelf (sr, f, g, q);
        else if (b == kBands - 1) bq.makeHighShelf (sr, f, g, q);
        else                      bq.makePeak (sr, f, g, q);
    }

    static double bandMagnitudeDb (int b, double sr, double f, double g, double q, double atFreq)
    {
        Biquad bq; makeBand (bq, b, sr, f, g, q);
        return bq.magnitudeDb (atFreq, sr);
    }

    // response of the solo filter (for drawing)
    static double soloMagnitudeDb (int kind, double sr, double f, double q, double atFreq)
    {
        Biquad bq;
        if (kind == 0)      bq.makeLowpass (sr, f);
        else if (kind == 1) bq.makeHighpass (sr, f);
        else                bq.makeBandpass (sr, f, std::max (q, 0.5));
        return 2.0 * bq.magnitudeDb (atFreq, sr);       // two stages
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        const double sr = sampleRate;
        const float thr = p[idx::EQ::Thr];
        const float outGain = dbToGain (p[idx::EQ::Out]);
        for (int b = 0; b < kBands; ++b)
            env[b].setTimes (sr, p[idx::EQ::Atk], p[idx::EQ::Rel]);

        const int mode = soloMode.load();
        const float soloTarget = mode != 0 ? 1.f : 0.f;
        const bool soloActive = soloTarget > 0.f || soloMix > 0.0005f;
        if (soloActive)  updateSoloFilters (mode, soloBand.load(), p);
        else if (soloWasActive) resetSolo();
        soloWasActive = soloActive;
        const float soloCoef = 1.f - std::exp (-1.f / (0.008f * (float) sr));

        int pos = 0;
        while (pos < n)
        {
            const int len = std::min (32, n - pos);

            for (int b = 0; b < kBands; ++b)
            {
                const float f = p[b * 4], g = p[b * 4 + 1], q = p[b * 4 + 2], dyn = p[b * 4 + 3] * 0.01f;
                const float envDb = gainToDb (env[b].env);
                const float amount = juce::jlimit (0.f, 1.f, (envDb - thr) / 12.f);
                const float target = g * (1.f - dyn) + g * dyn * amount;
                curGain[b] += (target - curGain[b]) * 0.4f;

                if (std::abs (curGain[b] - appliedGain[b]) > 0.004f || f != appliedF[b] || q != appliedQ[b])
                {
                    makeBand (fl[b], b, sr, f, curGain[b], q);
                    fl[b].copyCoeffsTo (fr[b]);
                    appliedGain[b] = curGain[b]; appliedF[b] = f; appliedQ[b] = q;
                }
                if (f != detF[b] || q != detQ[b])
                {
                    det[b].makeBandpass (sr, f, std::max ((double) q, 1.0));
                    detF[b] = f; detQ[b] = q;
                }
            }

            for (int i = 0; i < len; ++i)
            {
                const float inL = l[pos + i], inR = r[pos + i];
                float sl = inL, sR = inR;
                const float sc = 0.5f * (sl + sR);
                for (int b = 0; b < kBands; ++b)
                    env[b].process (std::abs (det[b].process (sc)));
                for (int b = 0; b < kBands; ++b)
                {
                    sl = fl[b].process (sl);
                    sR = fr[b].process (sR);
                }
                sl *= outGain; sR *= outGain;

                if (soloActive)
                {
                    soloMix += (soloTarget - soloMix) * soloCoef;
                    const float xl = soloL[1].process (soloL[0].process (inL));
                    const float xr = soloR[1].process (soloR[0].process (inR));
                    sl += (xl - sl) * soloMix;
                    sR += (xr - sR) * soloMix;
                }
                l[pos + i] = sl;
                r[pos + i] = sR;
            }
            pos += len;
        }
    }

private:
    void resetSolo()
    {
        for (int s = 0; s < 2; ++s) { soloL[s].reset(); soloR[s].reset(); }
        lastKind = -1; lastF = lastQ = -1.f;
    }

    void updateSoloFilters (int mode, int band, const float* p)
    {
        int kind;
        float f, q;
        if (mode == 2)
        {
            kind = 2; f = soloFreq.load(); q = soloQ.load();
        }
        else
        {
            band = juce::jlimit (0, kBands - 1, band);
            f = p[band * 4]; q = p[band * 4 + 2];
            kind = band == 0 ? 0 : (band == kBands - 1 ? 1 : 2);     // low-pass / high-pass / band-pass
        }
        if (kind == lastKind && f == lastF && q == lastQ) return;
        for (int s = 0; s < 2; ++s)
        {
            if (kind == 0)      soloL[s].makeLowpass (sampleRate, f);
            else if (kind == 1) soloL[s].makeHighpass (sampleRate, f);
            else                soloL[s].makeBandpass (sampleRate, f, std::max (q, 0.5f));
            soloL[s].copyCoeffsTo (soloR[s]);
        }
        lastKind = kind; lastF = f; lastQ = q;
    }

    double sampleRate = 44100.0;
    Biquad fl[kBands], fr[kBands], det[kBands];
    EnvFollower env[kBands];
    float curGain[kBands] {}, appliedGain[kBands] {}, appliedF[kBands] {}, appliedQ[kBands] {}, detF[kBands] {}, detQ[kBands] {};

    Biquad soloL[2], soloR[2];
    float soloMix = 0.f, lastF = -1.f, lastQ = -1.f;
    int lastKind = -1;
    bool soloWasActive = false;
};

// =============================================================================
class CompressorFx : public Effect
{
public:
    void prepare (double sr, int) override { sampleRate = sr; mixSm.prepare (sr, 0.02); reset(); }

    void reset() override
    {
        hpL.reset(); hpR.reset(); msq = 0.f; gr = 0.f; lastHp = -1.f; meter = 0.f;
        mixSm.jump();
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Comp;
        const double sr = sampleRate;
        const float thr = p[Thr], ratio = std::max (1.f, p[Ratio]), knee = p[Knee], makeup = p[Makeup];
        const float atkC = (float) std::exp (-1.0 / (sr * std::max (0.05f, p[Atk]) * 0.001));
        const float relC = (float) std::exp (-1.0 / (sr * std::max (1.0f, p[Rel]) * 0.001));
        const bool rms = p[Detect] >= 0.5f;
        const float rmsC = (float) std::exp (-1.0 / (sr * 0.010));
        mixSm.set (p[Mix] * 0.01f);

        if (p[ScHpf] != lastHp)
        {
            hpL.makeHighpass (sr, p[ScHpf]);
            hpL.copyCoeffsTo (hpR);
            lastHp = p[ScHpf];
        }

        const float slope = 1.f / ratio - 1.f;
        for (int i = 0; i < n; ++i)
        {
            const float dl = l[i], dr = r[i];
            const float hl = hpL.process (dl), hr = hpR.process (dr);

            float v;
            if (rms)
            {
                msq = rmsC * msq + (1.f - rmsC) * 0.5f * (hl * hl + hr * hr);
                v = std::sqrt (msq);
            }
            else
                v = std::max (std::abs (hl), std::abs (hr));

            const float x = gainToDb (v);
            const float over = x - thr;
            float target = 0.f;                    // gain change in dB (<= 0)
            if (knee > 0.01f && 2.f * over > -knee && 2.f * over < knee)
            {
                const float t = over + knee * 0.5f;
                target = slope * t * t / (2.f * knee);
            }
            else if (2.f * over >= knee || (knee <= 0.01f && over > 0.f))
                target = slope * over;

            const float c = target < gr ? atkC : relC;
            gr = c * gr + (1.f - c) * target;

            const float g = dbToGain (gr + makeup);
            const float m = mixSm.next();
            l[i] = dl * (1.f - m) + dl * g * m;
            r[i] = dr * (1.f - m) + dr * g * m;
        }
        meter.store (gr);
    }

private:
    double sampleRate = 44100.0;
    Biquad hpL, hpR;
    float msq = 0.f, gr = 0.f, lastHp = -1.f;
    Smoothed mixSm;
};

// =============================================================================
//  De-esser : band-pass sidechain, split-band or wide reduction, listen mode
// =============================================================================
class DeEsserFx : public Effect
{
public:
    void prepare (double sr, int) override { sampleRate = sr; reset(); }

    void reset() override
    {
        bpL.reset(); bpR.reset(); env.env = 0.f; gr = 0.f; lastF = lastQ = -1.f; meter = 0.f;
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Ess;
        const double sr = sampleRate;
        const float thr = p[Thr], range = p[Range];
        const bool split = p[Mode] < 0.5f, listen = p[Listen] >= 0.5f;

        if (p[Freq] != lastF || p[Width] != lastQ)
        {
            bpL.makeBandpass (sr, p[Freq], p[Width]);
            bpL.copyCoeffsTo (bpR);
            lastF = p[Freq]; lastQ = p[Width];
        }
        env.setTimes (sr, p[Atk], p[Rel]);
        const float smoothC = (float) std::exp (-1.0 / (sr * 0.0005));   // 0.5 ms smoothing on the gain

        for (int i = 0; i < n; ++i)
        {
            const float bl = bpL.process (l[i]), br = bpR.process (r[i]);
            const float e = env.process (std::max (std::abs (bl), std::abs (br)));
            const float over = gainToDb (e) - thr;
            const float target = over > 0.f ? -std::min (range, over * 0.8333f) : 0.f;   // ~6:1 above threshold
            gr = smoothC * gr + (1.f - smoothC) * target;
            const float g = dbToGain (gr);

            if (listen)
            {
                l[i] = bl; r[i] = br;
            }
            else if (split)
            {
                l[i] -= (1.f - g) * bl;
                r[i] -= (1.f - g) * br;
            }
            else
            {
                l[i] *= g; r[i] *= g;
            }
        }
        meter.store (gr);
    }

private:
    double sampleRate = 44100.0;
    Biquad bpL, bpR;
    EnvFollower env;
    float gr = 0.f, lastF = -1.f, lastQ = -1.f;
};

// =============================================================================
//  Reverb : 8-line feedback delay network, Householder mixing, modulated lines
// =============================================================================
class ReverbFx : public Effect
{
public:
    static constexpr int N = 8;

    void prepare (double sr, int) override
    {
        sampleRate = sr;
        const double k = sr / 48000.0;
        const int maxLen = (int) std::ceil (kBase[N - 1] * 1.6 * k) + 64;
        for (int i = 0; i < N; ++i) lines[i].init (maxLen);
        pre.init ((int) (0.21 * sr) + 8);
        const int apLen[2] = { (int) (142 * k) + 1, (int) (107 * k) + 1 };
        for (int i = 0; i < 2; ++i) { apBuf[i].assign ((size_t) apLen[i], 0.f); apPos[i] = 0; }
        mixSm.prepare (sr, 0.02);
        reset();
    }

    void reset() override
    {
        for (auto& ln : lines) ln.clear();
        pre.clear();
        for (int i = 0; i < 2; ++i) { std::fill (apBuf[i].begin(), apBuf[i].end(), 0.f); apPos[i] = 0; }
        for (int i = 0; i < N; ++i) { lp[i] = 0.f; lenSm[i] = -1.f; phase[i] = (float) i / (float) N; }
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lpf[c].reset(); }
        lastLow = lastHigh = -1.f;
        mixSm.jump();
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Rev;
        const double sr = sampleRate;
        const double k = sr / 48000.0;
        const float scale = 0.4f + 0.012f * p[Size];                 // 0.4 .. 1.6
        const float rt60 = std::max (0.1f, p[Decay]);
        const float damp = p[Damp] * 0.01f;
        const float kLp = 1.f - 0.88f * damp;                         // 1 = bright, 0.12 = dark
        const float preSamples = p[PreDelay] * 0.001f * (float) sr;
        const float width = p[WidthP] * 0.01f;
        const float modAmt = p[Mod] * 0.01f * 8.f * (float) k;
        mixSm.set (p[Mix] * 0.01f);

        if (p[LowCut] != lastLow)   { hp[0].makeHighpass (sr, p[LowCut]);  hp[0].copyCoeffsTo (hp[1]);   lastLow = p[LowCut]; }
        if (p[HighCut] != lastHigh) { lpf[0].makeLowpass (sr, p[HighCut]); lpf[0].copyCoeffsTo (lpf[1]); lastHigh = p[HighCut]; }

        float target[N], g[N];
        for (int i = 0; i < N; ++i)
        {
            target[i] = (float) (kBase[i] * k) * scale;
            if (lenSm[i] < 0.f) lenSm[i] = target[i];
            g[i] = std::pow (10.f, -3.f * (target[i] / (float) sr) / rt60);
        }
        const float phaseInc[N] = { 0.11f, 0.13f, 0.17f, 0.19f, 0.23f, 0.29f, 0.31f, 0.37f };

        for (int s = 0; s < n; ++s)
        {
            const float dryL = l[s], dryR = r[s];
            pre.push (0.5f * (dryL + dryR));
            float x = pre.read (preSamples);
            for (int a = 0; a < 2; ++a)                                // input diffusion
            {
                const float d = apBuf[a][(size_t) apPos[a]];
                const float w = x + 0.6f * d;
                x = d - 0.6f * w;
                apBuf[a][(size_t) apPos[a]] = w;
                if (++apPos[a] >= (int) apBuf[a].size()) apPos[a] = 0;
            }

            float d[N], f[N], sum = 0.f;
            for (int i = 0; i < N; ++i)
            {
                lenSm[i] += (target[i] - lenSm[i]) * 0.001f;
                phase[i] += phaseInc[i] / (float) sr;
                if (phase[i] >= 1.f) phase[i] -= 1.f;
                const float m = std::sin (juce::MathConstants<float>::twoPi * phase[i]) * modAmt;
                d[i] = lines[i].read (lenSm[i] + m);
                lp[i] += kLp * (d[i] - lp[i]);
                f[i] = lp[i] * g[i];
                sum += f[i];
            }
            for (int i = 0; i < N; ++i)
                lines[i].push (f[i] - 0.25f * sum + x * 0.35f);

            float wl = 0.5f * (d[0] - d[2] + d[4] - d[6]);
            float wr = 0.5f * (d[1] - d[3] + d[5] - d[7]);
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width;
            wl = mid + side; wr = mid - side;
            wl = lpf[0].process (hp[0].process (wl));
            wr = lpf[1].process (hp[1].process (wr));

            const float m = mixSm.next();
            l[s] = dryL * (1.f - m) + wl * m;
            r[s] = dryR * (1.f - m) + wr * m;
        }
    }

private:
    static constexpr double kBase[N] = { 1087, 1283, 1487, 1693, 1907, 2111, 2333, 2539 };
    double sampleRate = 44100.0;
    DelayBuf lines[N], pre;
    std::vector<float> apBuf[2];
    int apPos[2] { 0, 0 };
    float lp[N] {}, lenSm[N] {}, phase[N] {};
    Biquad hp[2], lpf[2];
    float lastLow = -1.f, lastHigh = -1.f;
    Smoothed mixSm;
};

// =============================================================================
//  Flanger : short modulated delay with signed feedback and stereo phase offset
// =============================================================================
class FlangerFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sampleRate = sr;
        dl[0].init ((int) (0.03 * sr) + 8);
        dl[1].init ((int) (0.03 * sr) + 8);
        mixSm.prepare (sr, 0.02);
        reset();
    }

    void reset() override { dl[0].clear(); dl[1].clear(); phase = 0.f; mixSm.jump(); }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Fla;
        const double sr = sampleRate;
        const float inc = p[Rate] / (float) sr;
        const float depth = p[Depth] * 0.01f;
        const float base = p[Delay] * 0.001f * (float) sr;
        const float fb = juce::jlimit (-0.95f, 0.95f, p[Fb] * 0.01f);
        const float off = p[Stereo] / 360.f;
        const bool tri = p[Shape] >= 0.5f;
        mixSm.set (p[Mix] * 0.01f);

        auto lfo = [tri] (float ph)
        {
            ph -= std::floor (ph);
            return tri ? 2.f * std::abs (2.f * ph - 1.f) - 1.f
                       : std::sin (juce::MathConstants<float>::twoPi * ph);
        };

        for (int i = 0; i < n; ++i)
        {
            const float dryL = l[i], dryR = r[i];
            const float dL = std::max (1.f, base * (1.f + depth * lfo (phase)));
            const float dR = std::max (1.f, base * (1.f + depth * lfo (phase + off)));
            const float yL = dl[0].read (dL), yR = dl[1].read (dR);
            dl[0].push (dryL + fb * yL);
            dl[1].push (dryR + fb * yR);
            phase += inc; if (phase >= 1.f) phase -= 1.f;

            const float m = mixSm.next();
            l[i] = dryL * (1.f - m) + yL * m;
            r[i] = dryR * (1.f - m) + yR * m;
        }
    }

private:
    double sampleRate = 44100.0;
    DelayBuf dl[2];
    float phase = 0.f;
    Smoothed mixSm;
};

// =============================================================================
//  Delay : stereo, tempo sync, ping-pong, filtered + saturated feedback
// =============================================================================
class DelayFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sampleRate = sr;
        dl[0].init ((int) (3.3 * sr) + 8);
        dl[1].init ((int) (3.3 * sr) + 8);
        mixSm.prepare (sr, 0.02);
        reset();
    }

    void reset() override
    {
        dl[0].clear(); dl[1].clear();
        tSm[0] = tSm[1] = -1.f;
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); }
        lastLow = lastHigh = -1.f;
        mixSm.jump();
    }

    static double beatsFor (int sync)
    {
        static const double beats[] = { 0.0, 2.0, 1.0, 0.75, 0.5, 1.0 / 3.0, 0.375, 0.25, 1.0 / 6.0 };
        return beats[juce::jlimit (0, 8, sync)];
    }

    void process (float* l, float* r, int n, const float* p, const FxContext& ctx) override
    {
        using namespace idx::Dly;
        const double sr = sampleRate;
        const int sync = (int) std::lround (p[Sync]);
        double msL = p[TimeL], msR = p[TimeR];
        if (sync > 0)
        {
            const double ms = 60000.0 / std::max (20.0, ctx.bpm) * beatsFor (sync);
            msL = msR = ms;
        }
        const float tgt[2] = { (float) juce::jlimit (1.0, 3000.0, msL) * 0.001f * (float) sr,
                               (float) juce::jlimit (1.0, 3000.0, msR) * 0.001f * (float) sr };
        if (tSm[0] < 0.f) { tSm[0] = tgt[0]; tSm[1] = tgt[1]; }

        const float fb = p[Fb] * 0.01f;
        const bool pp = p[PingPong] >= 0.5f;
        mixSm.set (p[Mix] * 0.01f);
        if (p[LowCut] != lastLow)   { hp[0].makeHighpass (sr, p[LowCut]);  hp[0].copyCoeffsTo (hp[1]); lastLow = p[LowCut]; }
        if (p[HighCut] != lastHigh) { lp[0].makeLowpass (sr, p[HighCut]);  lp[0].copyCoeffsTo (lp[1]); lastHigh = p[HighCut]; }

        for (int i = 0; i < n; ++i)
        {
            const float dryL = l[i], dryR = r[i];
            tSm[0] += (tgt[0] - tSm[0]) * 0.0006f;
            tSm[1] += (tgt[1] - tSm[1]) * 0.0006f;
            const float yL = dl[0].read (std::max (0.f, tSm[0] - 1.f));
            const float yR = dl[1].read (std::max (0.f, tSm[1] - 1.f));

            const float fL = std::tanh (lp[0].process (hp[0].process (yL)));
            const float fR = std::tanh (lp[1].process (hp[1].process (yR)));

            if (pp)
            {
                dl[0].push (0.5f * (dryL + dryR) + fR * fb);
                dl[1].push (fL * fb);
            }
            else
            {
                dl[0].push (dryL + fL * fb);
                dl[1].push (dryR + fR * fb);
            }

            const float m = mixSm.next();
            l[i] = dryL * (1.f - m) + yL * m;
            r[i] = dryR * (1.f - m) + yR * m;
        }
    }

private:
    double sampleRate = 44100.0;
    DelayBuf dl[2];
    float tSm[2] { -1.f, -1.f };
    Biquad hp[2], lp[2];
    float lastLow = -1.f, lastHigh = -1.f;
    Smoothed mixSm;
};

// =============================================================================
//  Convolver : partitioned convolution (juce::dsp::Convolution) with user IRs
// =============================================================================
//  Noise gate : sidechain-filtered detector, hysteresis, hold, attack/release, range.
//  No lookahead (zero latency), so use a short attack and a sensible hold on vocals.
// =============================================================================
class NoiseGateFx : public Effect
{
public:
    void prepare (double sr, int) override { sampleRate = sr; reset(); }

    void reset() override
    {
        hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset();
        env = 0.f; gain = 1.f; open = true; hold = 0; lastHp = lastLp = -1.f; meter = 0.f;
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Gate;
        const double sr = sampleRate;
        const float thrOpen = p[Thr], thrClose = p[Thr] - p[Hyst];
        const float floorG = dbToGain (-p[Range]);
        const float atkC = (float) std::exp (-1.0 / (sr * std::max (0.02f, p[Atk]) * 0.001));
        const float relC = (float) std::exp (-1.0 / (sr * std::max (1.0f, p[Rel]) * 0.001));
        const float dAtk = (float) std::exp (-1.0 / (sr * 0.0003)), dRel = (float) std::exp (-1.0 / (sr * 0.012));
        const int holdSamples = (int) (p[Hold] * 0.001 * sr);

        if (p[ScHpf] != lastHp) { hpL.makeHighpass (sr, p[ScHpf]); hpL.copyCoeffsTo (hpR); lastHp = p[ScHpf]; }
        if (p[ScLpf] != lastLp) { lpL.makeLowpass (sr, p[ScLpf]);  lpL.copyCoeffsTo (lpR); lastLp = p[ScLpf]; }

        for (int i = 0; i < n; ++i)
        {
            const float sl = lpL.process (hpL.process (l[i]));
            const float sr_ = lpR.process (hpR.process (r[i]));
            const float level = std::max (std::abs (sl), std::abs (sr_));
            env = (level > env ? dAtk : dRel) * env + (level > env ? 1.f - dAtk : 1.f - dRel) * level;
            const float envDb = gainToDb (env);

            if (envDb >= thrOpen)               { open = true; hold = holdSamples; }
            else if (open && envDb < thrClose)  { if (hold > 0) --hold; else open = false; }
            else if (open)                      { hold = holdSamples; }          // inside the hysteresis band

            const float target = open ? 1.f : floorG;
            const float c = target > gain ? atkC : relC;
            gain = c * gain + (1.f - c) * target;
            l[i] *= gain;
            r[i] *= gain;
        }
        meter.store (gainToDb (gain));
    }

private:
    double sampleRate = 44100.0;
    Biquad hpL, hpR, lpL, lpR;
    float env = 0.f, gain = 1.f, lastHp = -1.f, lastLp = -1.f;
    bool open = true;
    int hold = 0;
};

// =============================================================================
//  Chorus : 1-6 modulated delay voices with detuned LFOs, stereo spread, feedback,
//  filtered wet signal.
// =============================================================================
class ChorusFx : public Effect
{
public:
    static constexpr int kMaxVoices = 6;

    void prepare (double sr, int) override
    {
        sampleRate = sr;
        dl[0].init ((int) (0.07 * sr) + 8);
        dl[1].init ((int) (0.07 * sr) + 8);
        mixSm.prepare (sr, 0.02);
        reset();
    }

    void reset() override
    {
        dl[0].clear(); dl[1].clear();
        static const float start[kMaxVoices] = { 0.f, 0.5f, 0.25f, 0.75f, 0.125f, 0.625f };
        for (int v = 0; v < kMaxVoices; ++v) phase[v] = start[v];
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); }
        lastLow = lastHigh = -1.f; fbL = fbR = 0.f;
        mixSm.jump();
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Cho;
        const double sr = sampleRate;
        const int voices = juce::jlimit (1, kMaxVoices, (int) std::lround (p[Voices]) + 1);
        const float depth = p[Depth] * 0.01f;
        const float base = p[Delay] * 0.001f * (float) sr;
        const float mod = std::min (base - 2.f, base * 0.75f) * depth;
        const float stereoOff = p[Spread] * 0.01f * 0.5f;                   // up to half a cycle between L and R
        const float fb = juce::jlimit (-0.9f, 0.9f, p[Fb] * 0.01f);
        mixSm.set (p[Mix] * 0.01f);
        if (p[LowCut] != lastLow)   { hp[0].makeHighpass (sr, p[LowCut]);  hp[0].copyCoeffsTo (hp[1]); lastLow = p[LowCut]; }
        if (p[HighCut] != lastHigh) { lp[0].makeLowpass (sr, p[HighCut]);  lp[0].copyCoeffsTo (lp[1]); lastHigh = p[HighCut]; }

        static const float detune[kMaxVoices] = { 1.0f, 0.93f, 1.07f, 0.86f, 1.13f, 0.8f };
        const float inc = p[Rate] / (float) sr;
        const float norm = 1.f / std::sqrt ((float) voices);

        for (int i = 0; i < n; ++i)
        {
            const float dryL = l[i], dryR = r[i];
            float wl = 0.f, wr = 0.f;
            for (int v = 0; v < voices; ++v)
            {
                const float lfoL = std::sin (juce::MathConstants<float>::twoPi * phase[v]);
                const float lfoR = std::sin (juce::MathConstants<float>::twoPi * (phase[v] + stereoOff));
                wl += dl[0].read (std::max (1.f, base + mod * lfoL));
                wr += dl[1].read (std::max (1.f, base + mod * lfoR));
                phase[v] += inc * detune[v];
                if (phase[v] >= 1.f) phase[v] -= 1.f;
            }
            dl[0].push (dryL + fb * fbL);
            dl[1].push (dryR + fb * fbR);
            fbL = wl / (float) voices;                  // feedback uses the AVERAGE of the voices: the loop gain never exceeds |fb|
            fbR = wr / (float) voices;
            wl *= norm; wr *= norm;

            wl = lp[0].process (hp[0].process (wl));
            wr = lp[1].process (hp[1].process (wr));
            const float m = mixSm.next();
            l[i] = dryL * (1.f - 0.5f * m) + wl * m;
            r[i] = dryR * (1.f - 0.5f * m) + wr * m;
        }
    }

private:
    double sampleRate = 44100.0;
    DelayBuf dl[2];
    float phase[kMaxVoices] {};
    Biquad hp[2], lp[2];
    float lastLow = -1.f, lastHigh = -1.f, fbL = 0.f, fbR = 0.f;
    Smoothed mixSm;
};

// =============================================================================
//  Limiter : look-ahead brick-wall limiter (stereo linked).
//
//  The audio is delayed by D = L-1 samples (L ~ 2 ms). The gain needed for each incoming
//  sample is run through a sliding minimum over L samples followed by an L-sample moving
//  average. That makes the gain fall smoothly BEFORE a peak reaches the output and
//  guarantees that no output sample exceeds the ceiling. The release is a one-pole
//  recovery. The plugin reports D samples of latency while a limiter is in the chain.
// =============================================================================
inline int limiterLookahead (double sr) noexcept    { return std::max (8, (int) std::lround (0.002 * sr)); }
inline int limiterDelaySamples (double sr) noexcept { return limiterLookahead (sr) - 1; }

class LimiterFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sampleRate = sr;
        L = limiterLookahead (sr);
        D = L - 1;
        cap = L + 2;
        rawL.assign ((size_t) D, 0.f); rawR.assign ((size_t) D, 0.f);
        avg.assign ((size_t) L, 1.f);
        qVal.assign ((size_t) cap, 1.f);
        qIdx.assign ((size_t) cap, 0);
        pos = 0;
        reset();
    }

    // Clears the gain state only. The delay ring is kept so that switching the limiter on or off
    // never drops or repeats audio (the ring is fed in both modes).
    void reset() override
    {
        std::fill (avg.begin(), avg.end(), 1.f);
        avgSum = (double) L; avgPos = 0;
        qHead = 0; qCount = 0; counter = 0;
        gain = 1.f; meter = 0.f;
    }

    void clearDelay()
    {
        std::fill (rawL.begin(), rawL.end(), 0.f);
        std::fill (rawR.begin(), rawR.end(), 0.f);
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Lim;
        const float ceilLin = dbToGain (p[Ceiling]), inG = dbToGain (p[Gain]);
        const float relC = (float) std::exp (-1.0 / (sampleRate * std::max (1.0f, p[Rel]) * 0.001));
        float minGain = 1.f;

        for (int i = 0; i < n; ++i)
        {
            const float rawInL = l[i], rawInR = r[i];
            const float peak = std::max (std::abs (rawInL), std::abs (rawInR)) * inG;
            const float req = peak > ceilLin ? ceilLin / peak : 1.f;

            const float gmin = pushMin (req);

            avgSum += (double) gmin - (double) avg[(size_t) avgPos];
            avg[(size_t) avgPos] = gmin;
            if (++avgPos >= L)
            {
                avgPos = 0;
                double s = 0.0; for (float v : avg) s += v;       // re-sum once per window: no drift
                avgSum = s;
            }
            const float mean = (float) (avgSum / (double) L);

            if (mean < gain) gain = mean;
            else             gain = relC * gain + (1.f - relC) * mean;

            const float dl = rawL[(size_t) pos], dr = rawR[(size_t) pos];
            rawL[(size_t) pos] = rawInL; rawR[(size_t) pos] = rawInR;
            if (++pos >= D) pos = 0;

            l[i] = juce::jlimit (-ceilLin, ceilLin, dl * inG * gain);
            r[i] = juce::jlimit (-ceilLin, ceilLin, dr * inG * gain);
            minGain = std::min (minGain, gain);
        }
        meter.store (gainToDb (minGain));
    }

    // Pure delay by the same number of samples, used while the slot (or the whole plugin) is off,
    // so the plugin's reported latency never changes when something is switched.
    void processBypassed (float* l, float* r, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float ol = rawL[(size_t) pos], orr = rawR[(size_t) pos];
            rawL[(size_t) pos] = l[i]; rawR[(size_t) pos] = r[i];
            if (++pos >= D) pos = 0;
            l[i] = ol; r[i] = orr;
        }
        meter.store (0.f);
    }

private:
    // sliding minimum over the last L values (monotone queue, O(1) per sample)
    float pushMin (float v) noexcept
    {
        while (qCount > 0 && qVal[(size_t) ((qHead + qCount - 1) % cap)] >= v) --qCount;
        const int back = (qHead + qCount) % cap;
        qVal[(size_t) back] = v; qIdx[(size_t) back] = counter; ++qCount;
        while (qIdx[(size_t) qHead] <= counter - L) { qHead = (qHead + 1) % cap; --qCount; }
        ++counter;
        return qVal[(size_t) qHead];
    }

    double sampleRate = 44100.0;
    int L = 96, D = 95, cap = 98, pos = 0, avgPos = 0, qHead = 0, qCount = 0;
    juce::int64 counter = 0;
    double avgSum = 0.0;
    float gain = 1.f;
    std::vector<float> rawL, rawR, avg, qVal;
    std::vector<juce::int64> qIdx;
};

// =============================================================================
class ConvolverFx : public Effect
{
public:
    explicit ConvolverFx (juce::dsp::ConvolutionMessageQueue& queue)
        : conv (juce::dsp::Convolution::Latency { 0 }, queue) {}

    void prepare (double sr, int maxBlock) override
    {
        sampleRate = sr;
        blockSize = std::max (64, maxBlock);
        conv.prepare ({ sr, (juce::uint32) blockSize, 2 });
        work.setSize (2, blockSize);
        preL.init ((int) (0.26 * sr) + 8);
        preR.init ((int) (0.26 * sr) + 8);
        mixSm.prepare (sr, 0.02);
        gainSm.prepare (sr, 0.02);
        reset();
    }

    void reset() override
    {
        conv.reset(); preL.clear(); preR.clear();
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); }
        lastLow = lastHigh = -1.f;
        mixSm.jump();
        gainSm.jump();
    }

    // Message thread only.  buffer: 1 or 2 channels.
    void loadIR (juce::AudioBuffer<float>&& buffer, double irSampleRate)
    {
        conv.loadImpulseResponse (std::move (buffer), irSampleRate,
                                  juce::dsp::Convolution::Stereo::yes,
                                  juce::dsp::Convolution::Trim::yes,
                                  juce::dsp::Convolution::Normalise::yes);
    }

    void process (float* l, float* r, int n, const float* p, const FxContext&) override
    {
        using namespace idx::Conv;
        const double sr = sampleRate;
        mixSm.set (p[Mix] * 0.01f);
        gainSm.set (dbToGain (p[Gain]));
        const float preSamples = p[PreDelay] * 0.001f * (float) sr;
        if (p[LowCut] != lastLow)   { hp[0].makeHighpass (sr, p[LowCut]);  hp[0].copyCoeffsTo (hp[1]); lastLow = p[LowCut]; }
        if (p[HighCut] != lastHigh) { lp[0].makeLowpass (sr, p[HighCut]);  lp[0].copyCoeffsTo (lp[1]); lastHigh = p[HighCut]; }

        int pos = 0;
        while (pos < n)
        {
            const int len = std::min (blockSize, n - pos);
            float* wl = work.getWritePointer (0);
            float* wr = work.getWritePointer (1);
            for (int i = 0; i < len; ++i)
            {
                preL.push (l[pos + i]); preR.push (r[pos + i]);
                wl[i] = preL.read (preSamples);
                wr[i] = preR.read (preSamples);
            }

            juce::dsp::AudioBlock<float> block (work);
            auto sub = block.getSubBlock (0, (size_t) len);
            conv.process (juce::dsp::ProcessContextReplacing<float> (sub));

            for (int i = 0; i < len; ++i)
            {
                const float g = gainSm.next();
                const float m = mixSm.next();
                const float yl = lp[0].process (hp[0].process (wl[i])) * g;
                const float yr = lp[1].process (hp[1].process (wr[i])) * g;
                l[pos + i] = l[pos + i] * (1.f - m) + yl * m;
                r[pos + i] = r[pos + i] * (1.f - m) + yr * m;
            }
            pos += len;
        }
    }

private:
    juce::dsp::Convolution conv;
    juce::AudioBuffer<float> work;
    DelayBuf preL, preR;
    Biquad hp[2], lp[2];
    float lastLow = -1.f, lastHigh = -1.f;
    double sampleRate = 44100.0;
    int blockSize = 512;
    Smoothed mixSm, gainSm;
};

// Built-in impulse response (used until the user loads their own): a smooth
// stereo room/hall tail made from decaying, progressively darker noise.
inline juce::AudioBuffer<float> makeDefaultIR (double sr = 44100.0, float seconds = 2.2f, float rt60 = 1.7f)
{
    const int len = (int) (seconds * sr);
    juce::AudioBuffer<float> ir (2, len);
    juce::Random rng (0x1A50);
    for (int c = 0; c < 2; ++c)
    {
        auto* d = ir.getWritePointer (c);
        float lpState = 0.f;
        for (int i = 0; i < len; ++i)
        {
            const float t = (float) i / (float) sr;
            const float env = std::exp (-6.9078f * t / rt60);
            const float k = juce::jmap (std::min (1.f, t / 1.5f), 0.9f, 0.08f);      // gets darker over time
            lpState += k * ((rng.nextFloat() * 2.f - 1.f) - lpState);
            const float fadeIn = std::min (1.f, t / 0.004f);
            d[i] = lpState * env * fadeIn;
        }
        for (int e = 0; e < 7; ++e)                                                    // early reflections
        {
            const int at = (int) ((0.008f + rng.nextFloat() * 0.06f) * (float) sr);
            if (at < len) d[at] += (rng.nextFloat() * 0.8f + 0.2f) * (rng.nextBool() ? 1.f : -1.f);
        }
    }
    return ir;
}

} // namespace ins
