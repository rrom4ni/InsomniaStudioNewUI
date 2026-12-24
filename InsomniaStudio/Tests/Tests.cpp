// Insomnia Studio - engine tests.  Build with -DINSOMNIA_BUILD_TESTS=ON and run InsomniaTests.
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Effects.h"
#include "Converter.h"
#include <cstdio>

using namespace ins;

static int failures = 0, checks = 0;

#define CHECK(cond, msg)                                                         \
    do {                                                                         \
        ++checks;                                                                \
        if (! (cond)) { ++failures; std::printf ("  FAIL: %s  [%s:%d]\n", msg, __FILE__, __LINE__); } \
        else          { std::printf ("  ok:   %s\n", msg); }                      \
    } while (0)

static constexpr double kSr = 48000.0;

struct Params
{
    float v[kMaxParams] {};
    explicit Params (int type)
    {
        const auto& s = specsFor (type);
        for (size_t k = 0; k < s.size(); ++k) v[k] = s[k].defV;
    }
};

static std::vector<float> sine (double freq, float amp, int n)
{
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / kSr);
    return x;
}

static double rmsDb (const std::vector<float>& x, size_t from)
{
    double s = 0; size_t c = 0;
    for (size_t i = from; i < x.size(); ++i) { s += (double) x[i] * x[i]; ++c; }
    return 10.0 * std::log10 (std::max (s / (double) c, 1e-20));
}

static bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v) || std::abs (v) > 100.f) return false;
    return true;
}

// run an effect over L (R = copy) in 256-sample blocks
static std::vector<float> run (Effect& fx, const std::vector<float>& in, const Params& p, double bpm = 120.0)
{
    FxContext ctx; ctx.sampleRate = kSr; ctx.bpm = bpm;
    auto l = in, r = in;
    for (size_t pos = 0; pos < l.size(); pos += 256)
    {
        const int n = (int) std::min<size_t> (256, l.size() - pos);
        fx.process (l.data() + pos, r.data() + pos, n, p.v, ctx);
    }
    return l;
}

static std::vector<float> noise (int n, float amp, int seed = 1)
{
    juce::Random rng (seed);
    std::vector<float> x ((size_t) n);
    for (auto& v : x) v = (rng.nextFloat() * 2.f - 1.f) * amp;
    return x;
}

// -----------------------------------------------------------------------------
static void testSpecs()
{
    std::printf ("[specs]\n");
    CHECK ((int) specsFor (kDynEQ).size() == idx::EQ::Count,      "DynEQ spec count matches index enum");
    CHECK ((int) specsFor (kCompressor).size() == idx::Comp::Count, "Compressor spec count matches index enum");
    CHECK ((int) specsFor (kDeEsser).size() == idx::Ess::Count,   "De-esser spec count matches index enum");
    CHECK ((int) specsFor (kReverb).size() == idx::Rev::Count,    "Reverb spec count matches index enum");
    CHECK ((int) specsFor (kFlanger).size() == idx::Fla::Count,   "Flanger spec count matches index enum");
    CHECK ((int) specsFor (kConvolver).size() == idx::Conv::Count, "Convolver spec count matches index enum");
    CHECK ((int) specsFor (kDelay).size() == idx::Dly::Count,     "Delay spec count matches index enum");
    CHECK ((int) specsFor (kNoiseGate).size() == idx::Gate::Count, "Noise gate spec count matches index enum");
    CHECK ((int) specsFor (kChorus).size() == idx::Cho::Count,    "Chorus spec count matches index enum");
    CHECK ((int) specsFor (kLimiter).size() == idx::Lim::Count,   "Limiter spec count matches index enum");
    CHECK (kEqBands == 7 && idx::EQ::Count == 7 * 4 + 4,          "the dynamic EQ has 7 bands");

    bool roundTrip = true, fits = true;
    for (int t = 1; t < kNumTypes; ++t)
    {
        fits = fits && (int) specsFor (t).size() <= kMaxParams;
        for (auto& s : specsFor (t))
        {
            const float d = toReal (s, toNorm (s, s.defV));
            if (std::abs (d - s.defV) > 0.01f * std::max (1.f, std::abs (s.defV))) roundTrip = false;
        }
    }
    CHECK (fits, "every effect fits in kMaxParams");
    CHECK (roundTrip, "default values survive real->normalised->real");
}

static void testDynEQ()
{
    std::printf ("[dynamic eq]\n");
    const int n = (int) kSr;
    DynEQFx eq; eq.prepare (kSr, 512);

    Params flat (kDynEQ);
    auto in = sine (1000.0, 0.25f, n);
    auto out = run (eq, in, flat);
    CHECK (std::abs (rmsDb (out, 24000) - rmsDb (in, 24000)) < 0.1, "flat EQ is transparent");

    eq.reset();
    Params boost (kDynEQ);
    boost.v[idx::EQ::B3F] = 2500.f; boost.v[idx::EQ::B3G] = 6.f; boost.v[idx::EQ::B3Q] = 1.f;
    auto in2 = sine (2500.0, 0.1f, n);
    auto out2 = run (eq, in2, boost);
    const double g = rmsDb (out2, 24000) - rmsDb (in2, 24000);
    CHECK (std::abs (g - 6.0) < 0.5, "bell +6 dB at 2.5 kHz gives about +6 dB");

    // dynamic band: cut -12 dB, only when loud
    Params dyn (kDynEQ);
    dyn.v[idx::EQ::B2F] = 1000.f; dyn.v[idx::EQ::B2G] = -12.f; dyn.v[idx::EQ::B2D] = 100.f;
    dyn.v[idx::EQ::Thr] = -30.f; dyn.v[idx::EQ::Atk] = 2.f; dyn.v[idx::EQ::Rel] = 50.f;
    eq.reset();
    auto quiet = sine (1000.0, 0.005f, n);                  // about -46 dBFS, below threshold
    const double gq = rmsDb (run (eq, quiet, dyn), 24000) - rmsDb (quiet, 24000);
    eq.reset();
    auto loud = sine (1000.0, 0.5f, n);                     // about -6 dBFS, well above threshold
    const double gl = rmsDb (run (eq, loud, dyn), 24000) - rmsDb (loud, 24000);
    std::printf ("        quiet %.2f dB, loud %.2f dB\n", gq, gl);
    CHECK (gq > -2.0, "dynamic band leaves quiet signal almost untouched");
    CHECK (gl < -8.0, "dynamic band cuts loud signal");
}

static void testCompressor()
{
    std::printf ("[compressor]\n");
    CompressorFx comp; comp.prepare (kSr, 512);
    Params p (kCompressor);
    p.v[idx::Comp::Thr] = -30.f; p.v[idx::Comp::Ratio] = 4.f; p.v[idx::Comp::Knee] = 0.f;
    p.v[idx::Comp::Atk] = 1.f; p.v[idx::Comp::Rel] = 50.f; p.v[idx::Comp::Makeup] = 0.f; p.v[idx::Comp::ScHpf] = 20.f;

    auto in = sine (1000.0, 0.5f, (int) kSr);               // peak -6 dBFS => 24 dB over, expect ~18 dB reduction
    auto out = run (comp, in, p);
    const double reduction = rmsDb (in, 24000) - rmsDb (out, 24000);
    std::printf ("        reduction %.2f dB (expected ~18)\n", reduction);
    CHECK (std::abs (reduction - 18.0) < 1.5, "4:1 above threshold gives ~18 dB reduction");
    CHECK (comp.meter.load() < -15.f, "gain-reduction meter reports reduction");

    comp.reset();
    p.v[idx::Comp::Mix] = 0.f;
    auto dry = run (comp, in, p);
    CHECK (std::abs (rmsDb (dry, 24000) - rmsDb (in, 24000)) < 0.1, "mix 0% passes the dry signal");
}

static void testDeEsser()
{
    std::printf ("[de-esser]\n");
    DeEsserFx ds; ds.prepare (kSr, 512);
    Params p (kDeEsser);
    p.v[idx::Ess::Freq] = 6500.f; p.v[idx::Ess::Thr] = -30.f; p.v[idx::Ess::Range] = 12.f;

    auto sibilant = sine (6500.0, 0.3f, (int) kSr);
    const double gs = rmsDb (run (ds, sibilant, p), 24000) - rmsDb (sibilant, 24000);
    ds.reset();
    auto body = sine (200.0, 0.3f, (int) kSr);
    const double gb = rmsDb (run (ds, body, p), 24000) - rmsDb (body, 24000);
    std::printf ("        6.5 kHz: %.2f dB   200 Hz: %.2f dB\n", gs, gb);
    CHECK (gs < -6.0, "sibilance at 6.5 kHz is reduced");
    CHECK (gb > -0.5, "low frequencies are left alone");

    ds.reset();
    p.v[idx::Ess::Listen] = 1.f;
    auto listen = run (ds, body, p);
    CHECK (rmsDb (listen, 24000) < rmsDb (body, 24000) - 20.0, "listen mode outputs only the sidechain band");
}

static void testReverb()
{
    std::printf ("[reverb]\n");
    ReverbFx rv; rv.prepare (kSr, 512);
    Params p (kReverb);
    p.v[idx::Rev::Mix] = 100.f; p.v[idx::Rev::Decay] = 2.0f; p.v[idx::Rev::Damp] = 0.f;
    p.v[idx::Rev::PreDelay] = 0.f; p.v[idx::Rev::LowCut] = 20.f; p.v[idx::Rev::HighCut] = 20000.f; p.v[idx::Rev::Mod] = 0.f;

    std::vector<float> in ((size_t) (kSr * 6), 0.f);
    in[0] = 1.f;
    auto out = run (rv, in, p);
    CHECK (allFinite (out), "reverb output is finite");

    // Schroeder backward integration -> decay time
    std::vector<double> edc (out.size());
    double acc = 0;
    for (size_t i = out.size(); i-- > 0;) { acc += (double) out[i] * out[i]; edc[i] = acc; }
    auto timeAt = [&] (double db) -> double
    {
        for (size_t i = 0; i < edc.size(); ++i)
            if (10.0 * std::log10 (edc[i] / edc[0]) < db) return (double) i / kSr;
        return 99.0;
    };
    const double t10 = timeAt (-10.0), t35 = timeAt (-35.0);
    const double rt60 = (t35 - t10) / 25.0 * 60.0;
    std::printf ("        measured RT60 ~ %.2f s (set 2.0 s)\n", rt60);
    CHECK (rt60 > 1.2 && rt60 < 3.2, "decay time is close to the Decay setting");

    rv.reset();
    p.v[idx::Rev::Mix] = 0.f;
    auto dry = run (rv, noise ((int) kSr, 0.3f), p);
    auto ref = noise ((int) kSr, 0.3f);
    double maxDiff = 0; for (size_t i = 0; i < dry.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (dry[i] - ref[i]));
    CHECK (maxDiff < 1e-4, "mix 0% is transparent");
}

static void testFlangerDelay()
{
    std::printf ("[flanger / delay]\n");
    FlangerFx fl; fl.prepare (kSr, 512);
    Params fp (kFlanger);
    auto out = run (fl, noise ((int) kSr, 0.3f), fp);
    CHECK (allFinite (out), "flanger output is finite");
    fp.v[idx::Fla::Fb] = 95.f; fp.v[idx::Fla::Rate] = 10.f;
    out = run (fl, noise ((int) kSr * 2, 0.3f), fp);
    CHECK (allFinite (out), "flanger stays stable at 95% feedback");

    DelayFx dl; dl.prepare (kSr, 512);
    Params dp (kDelay);
    dp.v[idx::Dly::TimeL] = 100.f; dp.v[idx::Dly::TimeR] = 100.f; dp.v[idx::Dly::Fb] = 0.f; dp.v[idx::Dly::Mix] = 100.f;
    dp.v[idx::Dly::LowCut] = 20.f; dp.v[idx::Dly::HighCut] = 20000.f;
    std::vector<float> imp ((size_t) kSr, 0.f); imp[0] = 1.f;
    auto d = run (dl, imp, dp);
    size_t peak = 0; for (size_t i = 0; i < d.size(); ++i) if (std::abs (d[i]) > std::abs (d[peak])) peak = i;
    std::printf ("        echo at sample %zu (expected 4800)\n", peak);
    CHECK (std::abs ((int) peak - 4800) <= 3, "echo arrives at the set delay time");

    dl.reset();
    dp.v[idx::Dly::Sync] = 4.f;     // 1/8 note at 120 bpm = 250 ms = 12000 samples
    d = run (dl, imp, dp, 120.0);
    peak = 0; for (size_t i = 0; i < d.size(); ++i) if (std::abs (d[i]) > std::abs (d[peak])) peak = i;
    std::printf ("        synced echo at sample %zu (expected 12000)\n", peak);
    CHECK (std::abs ((int) peak - 12000) <= 4, "tempo-synced delay follows the host BPM");

    dl.reset();
    dp.v[idx::Dly::Sync] = 0.f; dp.v[idx::Dly::Fb] = 90.f; dp.v[idx::Dly::TimeL] = 20.f; dp.v[idx::Dly::TimeR] = 20.f;
    d = run (dl, noise ((int) kSr * 3, 0.5f), dp);
    CHECK (allFinite (d), "delay stays stable at 90% feedback");
}

static void testConvolverDirect()
{
    std::printf ("[convolver direct]\n");
    juce::dsp::ConvolutionMessageQueue queue;
    ConvolverFx cv (queue);
    cv.prepare (kSr, 512);
    cv.loadIR (makeDefaultIR(), 44100.0);
    juce::Thread::sleep (400);

    auto peakFor = [&] (const char* label, Params p, bool waitForIR)
    {
        cv.reset();
        if (waitForIR) juce::Thread::sleep (100);
        auto out = run (cv, noise ((int) kSr * 2, 0.2f), p);
        float pk = 0; for (float v : out) pk = std::max (pk, std::abs (v));
        std::printf ("        %-34s peak %.4f\n", label, pk);
        return pk;
    };

    Params base (kConvolver);
    base.v[idx::Conv::Mix] = 100.f;
    const float a = peakFor ("defaults, mix 100", base, true);

    Params pd = base; pd.v[idx::Conv::PreDelay] = 12.f;
    const float b = peakFor ("pre-delay 12 ms", pd, true);

    Params hc = base; hc.v[idx::Conv::HighCut] = 8000.f;
    const float c = peakFor ("high cut 8 kHz", hc, true);

    Params lc = base; lc.v[idx::Conv::LowCut] = 200.f;
    const float d = peakFor ("low cut 200 Hz", lc, true);

    CHECK (a < 2.f && b < 2.f && c < 2.f && d < 2.f, "convolver output stays bounded for every setting");
}

static void processSeconds (InsomniaProcessor& proc, std::vector<float>& left, std::vector<float>& right);

static void debugConvolverInProcessor()
{
    std::printf ("[debug: convolver preset in processor]\n");

    const std::vector<std::vector<int>> histories = { { 4 }, { 3 }, { 0 }, { 1 }, { 2 }, { 0, 1, 2, 3, 4 } };
    for (auto& hist : histories)
    {
        InsomniaProcessor proc;
        proc.setPlayConfigDetails (2, 2, kSr, 256);
        proc.prepareToPlay (kSr, 256);
        for (int h : hist)
        {
            proc.applyFactoryPreset (h);
            proc.prepareToPlay (kSr, 256);
            auto a = noise ((int) kSr, 0.2f, 1), b = noise ((int) kSr, 0.2f, 2);
            processSeconds (proc, a, b);
        }
        proc.applyFactoryPreset (5);
        for (int s = 0; s < kNumSlots; ++s) proc.setSlotOn (s, s == 2);
        proc.prepareToPlay (kSr, 256);
        auto l = noise ((int) kSr * 2, 0.2f, 12), r = noise ((int) kSr * 2, 0.2f, 104);
        processSeconds (proc, l, r);
        float pk = 0; for (float v : l) pk = std::max (pk, std::abs (v));
        std::printf ("   after presets {");
        for (int h : hist) std::printf ("%d ", h);
        std::printf ("} -> Smoky Room convolver peak %.4g\n", pk);
    }

    for (int variant = 0; variant < 0; ++variant)
    {
        InsomniaProcessor proc;
        proc.setPlayConfigDetails (2, 2, kSr, 256);
        proc.prepareToPlay (kSr, 256);
        proc.applyFactoryPreset (5);                  // Smoky Room
        for (int s = 0; s < kNumSlots; ++s) proc.setSlotOn (s, s == 2);
        if (variant != 1) proc.prepareToPlay (kSr, 256);
        if (variant == 2) juce::Thread::sleep (600);
        auto l = noise ((int) kSr * 2, 0.2f, 12), r = noise ((int) kSr * 2, 0.2f, 104);
        processSeconds (proc, l, r);
        std::printf ("   variant %d (seeds 12/104):", variant);
        for (int w = 0; w < 8; ++w)
        {
            float pk = 0;
            for (size_t i = (size_t) w * 12000; i < (size_t) (w + 1) * 12000; ++i) pk = std::max (pk, std::abs (l[i]));
            std::printf (" %.3g", pk);
        }
        std::printf ("\n");
    }
}

// -----------------------------------------------------------------------------
static void processSeconds (InsomniaProcessor& proc, std::vector<float>& left, std::vector<float>& right)
{
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    for (size_t pos = 0; pos + 256 <= left.size(); pos += 256)
    {
        buf.copyFrom (0, 0, left.data() + pos, 256);
        buf.copyFrom (1, 0, right.data() + pos, 256);
        proc.processBlock (buf, midi);
        std::memcpy (left.data() + pos, buf.getReadPointer (0), 256 * sizeof (float));
        std::memcpy (right.data() + pos, buf.getReadPointer (1), 256 * sizeof (float));
    }
}

static void testProcessor()
{
    std::printf ("[processor]\n");
    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);

    // every factory preset: runs, stays finite, no huge peaks
    bool allOk = true;
    const int numFactory = (int) getFactoryPresets().size();
    for (int i = 0; i < numFactory; ++i)
    {
        proc.applyFactoryPreset (i);
        proc.prepareToPlay (kSr, 256);
        auto l = noise ((int) kSr * 2, 0.2f, 7 + i), r = noise ((int) kSr * 2, 0.2f, 99 + i);
        processSeconds (proc, l, r);
        if (! allFinite (l) || ! allFinite (r)) { allOk = false; std::printf ("        preset %d produced bad output\n", i); }
        float pk = 0; for (float v : l) pk = std::max (pk, std::abs (v));
        if (pk > 4.f)
        {
            allOk = false;
            std::printf ("        preset %d (%s) peak %.2f - isolating the slot:\n", i, getFactoryPresets()[(size_t) i].name.c_str(), pk);
            for (int only = 0; only < kNumSlots; ++only)
            {
                if (proc.getSlotType (only) == kEmpty) continue;
                for (int s = 0; s < kNumSlots; ++s) proc.setSlotOn (s, s == only);
                proc.prepareToPlay (kSr, 256);
                auto l2 = noise ((int) kSr * 2, 0.2f, 7 + i), r2 = noise ((int) kSr * 2, 0.2f, 99 + i);
                processSeconds (proc, l2, r2);
                float pk2 = 0; for (float v : l2) pk2 = std::max (pk2, std::abs (v));
                std::printf ("          slot %d (%s) alone: peak %.3f\n", only + 1, fxName (proc.getSlotType (only)), pk2);
            }
        }
    }
    CHECK (allOk, "all factory presets process cleanly");
    CHECK (numFactory >= 8, "there are factory presets to browse");

    // slot move
    proc.applyFactoryPreset (0);
    proc.setSlotType (6, kFlanger);
    proc.setRealParam (6, idx::Fla::Rate, 2.5f);
    proc.moveSlot (6, 1);
    CHECK (proc.getSlotType (1) == kFlanger, "moving a slot changes the chain order");
    CHECK (std::abs (proc.getRealParam (1, idx::Fla::Rate) - 2.5f) < 0.05f, "moved slot keeps its settings");

    // host-visible parameter text
    auto* prm = proc.apvts.getParameter (InsomniaProcessor::paramId (1, idx::Fla::Rate));
    const auto txt = prm->getCurrentValueAsText();
    std::printf ("        host shows: %s = %s\n", prm->getName (40).toRawUTF8(), txt.toRawUTF8());
    CHECK (txt.contains ("Hz"), "host parameter text uses real units");

    // convolver (loads its IR on a background thread: give it a few blocks)
    proc.setSlotType (3, kConvolver);
    proc.setRealParam (3, idx::Conv::Mix, 100.f);
    for (int s = 0; s < kNumSlots; ++s) if (s != 3) proc.setSlotOn (s, false);
    proc.prepareToPlay (kSr, 256);
    std::vector<float> l ((size_t) kSr, 0.f), r ((size_t) kSr, 0.f);
    juce::Thread::sleep (300);
    l[256] = 1.f; r[256] = 1.f;
    processSeconds (proc, l, r);
    double tail = 0; for (size_t i = 4000; i < l.size(); ++i) tail += (double) l[i] * l[i];
    std::printf ("        convolver tail energy %.4f\n", tail);
    CHECK (tail > 1e-6, "convolver produces a reverb tail from the built-in IR");

    // state round trip incl. embedded user IR
    auto irFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("insomnia_test_ir.wav");
    {
        irFile.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> fos (irFile.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (fos.get(), 44100.0, 2, 16, {}, 0));
        if (w != nullptr)
        {
            fos.release();
            auto ir = makeDefaultIR (44100.0, 0.5f, 0.3f);
            w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
        }
    }
    CHECK (proc.loadIRFromFile (3, irFile).isEmpty(), "user impulse response (wav) loads");
    CHECK (proc.getIRName (3) == "insomnia_test_ir.wav", "impulse response name is kept");
    proc.setRealParam (0, idx::EQ::B3G, 4.5f);

    juce::MemoryBlock state;
    proc.getStateInformation (state);
    InsomniaProcessor other;
    other.setPlayConfigDetails (2, 2, kSr, 256);
    other.prepareToPlay (kSr, 256);
    other.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (other.getSlotType (3) == kConvolver, "state restores slot types");
    CHECK (std::abs (other.getRealParam (0, idx::EQ::B3G) - 4.5f) < 0.05f, "state restores parameter values");
    CHECK (other.getIRName (3) == "insomnia_test_ir.wav", "state restores the embedded impulse response");
    irFile.deleteFile();
}

static void testFstImport()
{
    std::printf ("[fst import / presets]\n");
    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);

    proc.applyFactoryPreset (2);
    proc.setRealParam (1, idx::Comp::Ratio, 7.f);
    auto xml = proc.createStateXml();
    juce::MemoryBlock binary;
    juce::AudioProcessor::copyXmlToBinary (*xml, binary);

    // Fake .fst: unknown header bytes + our state blob + trailing bytes, like a host wrapper would write.
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("insomnia_fst_test");
    dir.deleteRecursively(); dir.createDirectory();
    auto good = dir.getChildFile ("My Vocal Chain.fst");
    {
        juce::MemoryBlock fst;
        const char header[] = "FLhd\x06\0\0\0\x20\x00\x01\x00 VST3 wrapper header ....";
        fst.append (header, sizeof (header));
        fst.append (binary.getData(), binary.getSize());
        fst.append ("\0\0\0\0trailer", 11);
        good.replaceWithData (fst.getData(), fst.getSize());
    }
    auto bad = dir.getChildFile ("Some Other Plugin.fst");
    { juce::MemoryBlock junk; junk.setSize (4000); juce::Random r (5); for (size_t i = 0; i < 4000; ++i) junk[i] = (char) r.nextInt (256); bad.replaceWithData (junk.getData(), junk.getSize()); }

    // Same state, but wrapped in base64 text the way some hosts store plugin chunks.
    auto wrapped = dir.getChildFile ("Base64 Wrapped.fst");
    {
        juce::MemoryBlock fst;
        const char header[] = "FLhd<chunk encoding=\"base64\">";
        fst.append (header, sizeof (header) - 1);
        const auto b64 = juce::Base64::toBase64 (binary.getData(), binary.getSize());
        fst.append (b64.toRawUTF8(), b64.getNumBytesAsUTF8());
        fst.append ("</chunk>", 8);
        wrapped.replaceWithData (fst.getData(), fst.getSize());
    }

    auto report = proc.presets.importFstFiles ({ good, bad, wrapped });
    for (auto& line : report.lines) std::printf ("        %s\n", line.toRawUTF8());
    CHECK (report.imported == 2, "readable .fst files are imported (raw and base64-wrapped)");
    CHECK (report.failed == 1, "unreadable .fst is rejected with a message");

    const Preset* imported = nullptr;
    for (auto& p : proc.presets.all()) if (p.fromFst && p.name == "My Vocal Chain") imported = &p;
    CHECK (imported != nullptr, "imported preset appears in the library (My presets)");

    if (imported != nullptr)
    {
        proc.applyFactoryPreset (0);
        CHECK (proc.presets.load (*imported), "imported preset loads");
        CHECK (std::abs (proc.getRealParam (1, idx::Comp::Ratio) - 7.f) < 0.1f, "imported preset restores the saved settings");
    }

    // save / load / delete a user preset
    proc.applyFactoryPreset (1);
    juce::String err;
    CHECK (proc.presets.saveCurrentAs ("Test Save 123", "Adlibs", err), "save preset as...");
    const Preset* saved = nullptr;
    for (auto& p : proc.presets.all()) if (! p.factory && p.name == "Test Save 123") saved = &p;
    CHECK (saved != nullptr && saved->bank == "Adlibs", "saved preset is listed in the chosen bank");
    if (saved != nullptr)
    {
        proc.applyFactoryPreset (0);
        CHECK (proc.presets.load (*saved) && proc.getPresetName() == "Test Save 123", "saved preset reloads");
        const Preset copy = *saved;
        proc.presets.toggleFavorite (copy.id);
        CHECK (proc.presets.isFavorite (copy.id), "favourite toggle works");
        CHECK (proc.presets.remove (copy), "user preset can be deleted");
    }

    for (const char* n : { "My Vocal Chain", "Base64 Wrapped" })
    {
        for (auto& p : proc.presets.all()) if (p.fromFst && p.name == n) { const Preset c = p; proc.presets.remove (c); break; }
        PresetManager::getFstDir().getChildFile (juce::String (n) + ".fst").deleteFile();
    }
    dir.deleteRecursively();
}


// =============================================================================
//  New in version 2
// =============================================================================
static double toneRmsDb (const std::vector<float>& x) { return rmsDb (x, x.size() / 2); }

static void testEqSevenBandsAndSolo()
{
    std::printf ("[7-band eq + solo]\n");
    const int n = (int) kSr;
    DynEQFx eq; eq.prepare (kSr, 512);

    auto gainAt = [&] (const Params& p, double f)
    {
        eq.reset();
        auto in = sine (f, 0.1f, n);
        return toneRmsDb (run (eq, in, p)) - toneRmsDb (in);
    };

    Params hs (kDynEQ);
    hs.v[idx::EQ::B7F] = 11000.f; hs.v[idx::EQ::B7G] = 6.f;
    const double g16k = gainAt (hs, 16000.0);
    std::printf ("        band 7 high shelf +6 dB: %.2f dB at 16 kHz\n", g16k);
    CHECK (std::abs (g16k - 6.0) < 1.0, "band 7 (high shelf) boosts the top end");

    Params ls (kDynEQ);
    ls.v[idx::EQ::B1F] = 80.f; ls.v[idx::EQ::B1G] = -9.f;
    CHECK (std::abs (gainAt (ls, 30.0) + 9.0) < 1.5, "band 1 (low shelf) cuts the bottom end");

    Params six (kDynEQ);
    for (int b = 0; b < 7; ++b) { six.v[b * 4 + 1] = 0.f; }
    six.v[idx::EQ::B6F] = 6500.f; six.v[idx::EQ::B6G] = 5.f; six.v[idx::EQ::B6Q] = 1.f;
    six.v[idx::EQ::B4F] = 1200.f; six.v[idx::EQ::B4G] = -5.f; six.v[idx::EQ::B4Q] = 1.f;
    CHECK (std::abs (gainAt (six, 6500.0) - 5.0) < 0.7 && std::abs (gainAt (six, 1200.0) + 5.0) < 0.7,
           "bands 4 and 6 act independently");

    // ---- solo of the selected band
    Params flat (kDynEQ);
    auto soloLevel = [&] (int mode, int band, double f, float freq = 1000.f, float q = 2.f)
    {
        eq.reset();
        eq.soloMode.store (mode); eq.soloBand.store (band); eq.soloFreq.store (freq); eq.soloQ.store (q);
        auto in = sine (f, 0.1f, n);
        const double d = toneRmsDb (run (eq, in, flat)) - toneRmsDb (in);
        eq.soloMode.store (0);
        return d;
    };
    const double in4 = soloLevel (1, 3, 1200.0), lo4 = soloLevel (1, 3, 200.0), hi4 = soloLevel (1, 3, 6000.0);
    std::printf ("        solo band 4 (1.2 kHz): 1.2k %.1f dB, 200 Hz %.1f dB, 6 kHz %.1f dB\n", in4, lo4, hi4);
    CHECK (std::abs (in4) < 1.5, "solo band 4 passes its own frequency");
    CHECK (lo4 < -20.0 && hi4 < -20.0, "solo band 4 silences what is far below and above it");

    const double lowPass = soloLevel (1, 0, 30.0), lowStop = soloLevel (1, 0, 2000.0);
    CHECK (std::abs (lowPass) < 1.5 && lowStop < -25.0, "solo of band 1 (low shelf) plays the low end only");
    const double highPass = soloLevel (1, 6, 15000.0), highStop = soloLevel (1, 6, 1000.0);
    CHECK (std::abs (highPass) < 1.5 && highStop < -25.0, "solo of band 7 (high shelf) plays the top end only");

    const double a3 = soloLevel (2, 0, 3000.0, 3000.f, 4.f), a300 = soloLevel (2, 0, 300.0, 3000.f, 4.f);
    CHECK (std::abs (a3) < 1.5 && a300 < -25.0, "audition plays a narrow slice around any chosen frequency");

    // solo is only monitoring: back to normal when it is switched off
    eq.reset();
    eq.soloMode.store (1); eq.soloBand.store (3);
    auto warm = sine (1000.0, 0.1f, n / 4);
    run (eq, warm, flat);
    eq.soloMode.store (0);
    auto in = sine (200.0, 0.1f, n);
    auto out = run (eq, in, flat);
    const std::vector<float> tail (out.begin() + n / 2, out.end());
    CHECK (allFinite (out) && std::abs (rmsDb (tail, 0) - rmsDb (std::vector<float> (in.begin() + n / 2, in.end()), 0)) < 0.2,
           "switching solo off restores the normal signal");
}

static void testNoiseGate()
{
    std::printf ("[noise gate]\n");
    NoiseGateFx gate; gate.prepare (kSr, 512);
    Params p (kNoiseGate);
    p.v[idx::Gate::Thr] = -45.f; p.v[idx::Gate::Range] = 40.f; p.v[idx::Gate::Atk] = 0.5f;
    p.v[idx::Gate::Hold] = 50.f; p.v[idx::Gate::Rel] = 100.f; p.v[idx::Gate::Hyst] = 6.f;
    p.v[idx::Gate::ScHpf] = 20.f; p.v[idx::Gate::ScLpf] = 20000.f;

    const int n = (int) kSr;
    auto loud = sine (440.0, 0.3f, n);                                   // about -13 dBFS
    auto lo = run (gate, loud, p);
    CHECK (std::abs (toneRmsDb (lo) - toneRmsDb (loud)) < 0.3, "an open gate passes the voice untouched");

    // background noise at -60 dBFS: well under the threshold
    gate.reset();
    auto hiss = noise (n * 2, 0.0017f, 4);
    auto closed = run (gate, hiss, p);
    const std::vector<float> a (closed.begin() + n, closed.end()), b (hiss.begin() + n, hiss.end());
    const double reduction = rmsDb (b, 0) - rmsDb (a, 0);
    std::printf ("        background noise reduced by %.1f dB (range 40)\n", reduction);
    CHECK (reduction > 33.0 && reduction < 46.0, "noise below the threshold is turned down by the Range");

    // speech then silence: the gate opens on the word and closes after hold + release
    gate.reset();
    std::vector<float> seq = sine (440.0, 0.3f, n / 2);
    auto tailNoise = noise (n, 0.0017f, 9);
    seq.insert (seq.end(), tailNoise.begin(), tailNoise.end());
    auto outSeq = run (gate, seq, p);
    const std::vector<float> wordPart (outSeq.begin() + 2000, outSeq.begin() + n / 2 - 100);
    const std::vector<float> wordIn (seq.begin() + 2000, seq.begin() + n / 2 - 100);
    const std::vector<float> endPart (outSeq.end() - 8000, outSeq.end());
    const std::vector<float> endIn (seq.end() - 8000, seq.end());
    CHECK (std::abs (rmsDb (wordPart, 0) - rmsDb (wordIn, 0)) < 0.3, "the gate opens for the word");
    CHECK (rmsDb (endIn, 0) - rmsDb (endPart, 0) > 30.0, "and closes again once the word is over");

    // hold: a 20 ms dropout inside a word must not chop it
    gate.reset();
    auto word = sine (440.0, 0.3f, n / 2);
    for (int i = 12000; i < 12000 + 960; ++i) word[(size_t) i] = 0.f;
    auto held = run (gate, word, p);
    float pkAfterGap = 0.f;
    for (int i = 12000 + 960; i < 12000 + 960 + 200; ++i) pkAfterGap = std::max (pkAfterGap, std::abs (held[(size_t) i]));
    CHECK (pkAfterGap > 0.25f, "hold keeps the gate open through short gaps");

    // hysteresis: a level between the two thresholds keeps an open gate open, but cannot open a closed one
    auto between = sine (440.0, 0.004f, n);                              // about -48 dBFS peak
    gate.reset();
    auto fromClosed = run (gate, between, p);
    gate.reset();
    std::vector<float> openFirst = sine (440.0, 0.3f, n / 4);
    openFirst.insert (openFirst.end(), between.begin(), between.end());
    auto fromOpen = run (gate, openFirst, p);
    const double dClosed = toneRmsDb (fromClosed) - toneRmsDb (between);
    const std::vector<float> fo (fromOpen.end() - n / 2, fromOpen.end());
    const double dOpen = rmsDb (fo, 0) - toneRmsDb (between);
    std::printf ("        between thresholds: from closed %.1f dB, from open %.1f dB\n", dClosed, dOpen);
    CHECK (dClosed < -30.0 && dOpen > -2.0, "hysteresis stops the gate from chattering");

    CHECK (allFinite (run (gate, noise (n, 0.5f, 3), p)), "gate output is finite");
}

static void testChorus()
{
    std::printf ("[chorus]\n");
    ChorusFx ch; ch.prepare (kSr, 512);
    Params p (kChorus);
    p.v[idx::Cho::Voices] = 0.f; p.v[idx::Cho::Fb] = 0.f; p.v[idx::Cho::LowCut] = 20.f; p.v[idx::Cho::HighCut] = 20000.f;
    p.v[idx::Cho::Mix] = 0.f;
    auto src = noise ((int) kSr, 0.3f, 6);
    auto dry = run (ch, src, p);
    double maxDiff = 0; for (size_t i = 0; i < dry.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (dry[i] - src[i]));
    CHECK (maxDiff < 1e-5, "chorus at mix 0% is transparent");

    // echo position: delay 12 ms = 576 samples, moved by the LFO (depth 100% = +-432 samples)
    ch.reset();
    p.v[idx::Cho::Mix] = 100.f; p.v[idx::Cho::Depth] = 100.f; p.v[idx::Cho::Rate] = 0.8f; p.v[idx::Cho::Delay] = 12.f;
    std::vector<float> imp ((size_t) kSr * 2, 0.f);
    imp[15000] = 1.f;                                                    // LFO at +1 (quarter cycle)
    imp[45000] = 1.f;                                                    // LFO at -1
    auto out = run (ch, imp, p);
    auto peakNear = [&] (int centre)
    {
        int best = centre - 60;
        for (int i = centre - 60; i < centre + 60; ++i) if (std::abs (out[(size_t) i]) > std::abs (out[(size_t) best])) best = i;
        return best;
    };
    const int e1 = peakNear (15000 + 576 + 432), e2 = peakNear (45000 + 576 - 432);
    std::printf ("        echoes at %d (expected ~%d) and %d (expected ~%d)\n", e1, 15000 + 576 + 432, e2, 45000 + 576 - 432);
    CHECK (std::abs (e1 - (15000 + 576 + 432)) < 40 && std::abs (e2 - (45000 + 576 - 432)) < 40, "the delay is modulated by the LFO");

    for (int v = 0; v < 6; ++v)
    {
        ch.reset();
        p.v[idx::Cho::Voices] = (float) v;
        p.v[idx::Cho::Fb] = 50.f;
        auto o = run (ch, noise ((int) kSr * 2, 0.4f, 11), p);
        if (! allFinite (o)) { CHECK (false, "chorus is finite for every voice count"); return; }
    }
    CHECK (true, "chorus is finite and stable for 1-6 voices at 50% feedback");
}

static void testLimiter()
{
    std::printf ("[limiter]\n");
    LimiterFx lim; lim.prepare (kSr, 512);
    const int D = limiterDelaySamples (kSr);
    Params p (kLimiter);
    p.v[idx::Lim::Ceiling] = -1.f; p.v[idx::Lim::Gain] = 0.f; p.v[idx::Lim::Rel] = 120.f;
    const float ceilLin = juce::Decibels::decibelsToGain (-1.f);

    // quiet material is only delayed
    std::vector<float> imp ((size_t) kSr, 0.f);
    imp[100] = 0.1f;
    auto d = run (lim, imp, p);
    size_t peak = 0; for (size_t i = 0; i < d.size(); ++i) if (std::abs (d[i]) > std::abs (d[peak])) peak = i;
    std::printf ("        look-ahead %d samples, impulse arrives at %zu (expected %d)\n", D, peak, 100 + D);
    CHECK ((int) peak == 100 + D && std::abs (d[peak] - 0.1f) < 1e-6f, "below the ceiling the signal is untouched and delayed by the look-ahead");

    lim.reset(); lim.clearDelay();
    auto quiet = sine (500.0, 0.3f, (int) kSr);
    auto qo = run (lim, quiet, p);
    const std::vector<float> qa (qo.begin() + 4800, qo.end()), qb (quiet.begin() + 4800 - D, quiet.end() - D);
    CHECK (std::abs (rmsDb (qa, 0) - rmsDb (qb, 0)) < 0.05, "no gain change below the ceiling");

    // the ceiling is a hard guarantee, even for a signal driven 18 dB into it
    p.v[idx::Lim::Gain] = 18.f;
    lim.reset(); lim.clearDelay();
    auto hot = noise ((int) kSr * 2, 1.0f, 21);
    for (int i = 20000; i < 20300; ++i) hot[(size_t) i] = (i & 1) ? 1.0f : -1.0f;          // worst case: full-scale square burst
    auto ho = run (lim, hot, p);
    float pk = 0; for (float v : ho) pk = std::max (pk, std::abs (v));
    std::printf ("        peak out %.5f (ceiling %.5f)\n", pk, ceilLin);
    CHECK (pk <= ceilLin + 1e-6f && allFinite (ho), "output never exceeds the ceiling");
    CHECK (pk > ceilLin * 0.9f, "and the limiter actually reaches it (no gross over-limiting)");

    // after a loud burst the gain recovers
    lim.reset(); lim.clearDelay();
    p.v[idx::Lim::Gain] = 0.f; p.v[idx::Lim::Rel] = 100.f;
    std::vector<float> burst = sine (200.0, 1.0f, 4800);
    auto after = sine (200.0, 0.25f, (int) kSr);
    burst.insert (burst.end(), after.begin(), after.end());
    auto bo = run (lim, burst, p);
    const std::vector<float> endOut (bo.end() - 9600, bo.end()), endIn (burst.end() - 9600 - D, burst.end() - D);
    CHECK (std::abs (rmsDb (endOut, 0) - rmsDb (endIn, 0)) < 0.2, "the gain recovers after the release time");

    // switched off: still exactly the same delay (constant latency)
    LimiterFx by; by.prepare (kSr, 512);
    std::vector<float> a (256, 0.f), b (256, 0.f); a[3] = 1.f; b[3] = 1.f;
    by.processBypassed (a.data(), b.data(), 256);
    CHECK (std::abs (a[3 + D] - 1.f) < 1e-9f && std::abs (b[3 + D] - 1.f) < 1e-9f, "a bypassed limiter delays by the same number of samples");
}

static void testLimiterInProcessor()
{
    std::printf ("[limiter latency in the plugin]\n");
    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);
    const int D = limiterDelaySamples (kSr);

    for (int s = 0; s < kNumSlots; ++s) proc.setSlotType (s, kEmpty);
    proc.setSlotType (0, kCompressor);
    CHECK (proc.getLatencySamples() == 0, "no latency without a limiter");
    proc.setSlotType (2, kLimiter);
    CHECK (proc.getLatencySamples() == D, "one limiter reports its look-ahead as latency");
    proc.setSlotOn (2, false);
    CHECK (proc.getLatencySamples() == D, "switching it off keeps the latency constant");
    proc.setSlotType (4, kLimiter);
    CHECK (proc.getLatencySamples() == 2 * D, "two limiters add up");
    proc.setSlotType (4, kEmpty);
    proc.setSlotType (2, kEmpty);
    CHECK (proc.getLatencySamples() == 0, "latency goes away with the limiter");

    // audio really is delayed by the reported amount, also when bypassed or the slot is off
    proc.setSlotType (0, kLimiter);
    auto run1 = [&] (bool bypass, bool slotOn)
    {
        proc.setSlotOn (0, slotOn);
        if (auto* bp = proc.apvts.getParameter ("bypass")) bp->setValueNotifyingHost (bypass ? 1.f : 0.f);
        proc.prepareToPlay (kSr, 256);
        std::vector<float> l (2048, 0.f), r (2048, 0.f);
        l[300] = 0.2f; r[300] = 0.2f;
        processSeconds (proc, l, r);
        size_t pk = 0; for (size_t i = 0; i < l.size(); ++i) if (std::abs (l[i]) > std::abs (l[pk])) pk = i;
        return (int) pk - 300;
    };
    CHECK (run1 (false, true) == D,  "active limiter delays the audio by the reported latency");
    CHECK (run1 (false, false) == D, "switched-off limiter slot: same delay");
    CHECK (run1 (true, true) == D,   "plug-in bypass: same delay");
    {
        proc.setSlotOn (0, true);
        proc.prepareToPlay (kSr, 256);
        juce::AudioBuffer<float> buf (2, 2048);
        buf.clear(); buf.setSample (0, 300, 0.2f); buf.setSample (1, 300, 0.2f);
        juce::MidiBuffer midi;
        proc.processBlockBypassed (buf, midi);
        int pk = 0; for (int i = 0; i < 2048; ++i) if (std::abs (buf.getSample (0, i)) > std::abs (buf.getSample (0, pk))) pk = i;
        CHECK (pk - 300 == D, "host bypass (processBlockBypassed): same delay");
    }
    if (auto* bp = proc.apvts.getParameter ("bypass")) bp->setValueNotifyingHost (0.f);
}

static void testSoloLifecycle()
{
    std::printf ("[solo lifecycle]\n");
    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);
    proc.applyFactoryPreset (0);
    proc.setEqSolo (0, 1, 3);
    CHECK (proc.getEqSoloMode (0) == 1 && proc.getEqSoloBand (0) == 3, "solo can be switched on from the interface");
    proc.setSlotType (5, kDelay);
    CHECK (proc.getEqSoloMode (0) == 0, "changing the chain clears the solo");
    proc.setEqSolo (0, 2, 0, 2000.f, 3.f);
    auto xml = proc.createStateXml();
    CHECK (proc.getEqSoloMode (0) == 2, "saving a state does not touch solo");
    bool leaked = false;
    for (auto* e : xml->getChildIterator()) if (e->getStringAttribute ("id").containsIgnoreCase ("solo")) leaked = true;
    CHECK (! leaked, "solo is never part of a saved state");
    proc.applyStateXml (*xml);
    CHECK (proc.getEqSoloMode (0) == 0, "loading a preset clears the solo");
    proc.clearAllSolos();
}

static double energyBetween (const std::vector<float>& x, size_t a, size_t b)
{
    double e = 0; for (size_t i = a; i < b && i < x.size(); ++i) e += (double) x[i] * x[i];
    return e;
}

static void testConvolverReverse()
{
    std::printf ("[convolver reverse]\n");
    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);
    for (int s = 0; s < kNumSlots; ++s) proc.setSlotType (s, kEmpty);
    proc.setSlotType (0, kConvolver);
    proc.setRealParam (0, idx::Conv::Mix, 100.f);
    proc.setRealParam (0, idx::Conv::HighCut, 20000.f);
    proc.setRealParam (0, idx::Conv::LowCut, 20.f);

    auto measure = [&]
    {
        juce::Thread::sleep (350);
        proc.prepareToPlay (kSr, 256);
        juce::Thread::sleep (350);
        std::vector<float> l ((size_t) kSr * 4, 0.f), r (l.size(), 0.f);
        l[256] = 1.f; r[256] = 1.f;
        processSeconds (proc, l, r);
        const double early = energyBetween (l, 256, 256 + 14400);                      // first 0.3 s of the response
        const double late  = energyBetween (l, 256 + 76800, 256 + 100800);              // 1.6 s .. 2.1 s
        std::printf ("        early %.4g   late %.4g\n", early, late);
        return std::make_pair (early, late);
    };

    const auto normal = measure();
    const auto preview1 = proc.getIRPreview (0, 100);
    CHECK (normal.first > normal.second * 8.0, "normal impulse response: energy is front-loaded");
    CHECK (preview1.front() > preview1.back(), "the displayed waveform starts loud and fades out");

    proc.setRealParam (0, idx::Conv::Reverse, 1.f);
    CHECK (proc.isReverseOn (0), "the Reverse switch is on");
    const auto preview2 = proc.getIRPreview (0, 100);
    CHECK (preview2.front() < preview2.back(), "the displayed waveform is mirrored");
    const auto rev = measure();
    CHECK (rev.second > rev.first * 8.0, "reversed impulse response swells up instead of dying away (ghost effect)");

    proc.setRealParam (0, idx::Conv::Reverse, 0.f);
    const auto back = measure();
    CHECK (back.first > back.second * 8.0, "switching Reverse off restores the normal response");

    // a user IR and the Reverse setting survive a save / load
    proc.setRealParam (0, idx::Conv::Reverse, 1.f);
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    InsomniaProcessor other;
    other.setPlayConfigDetails (2, 2, kSr, 256);
    other.prepareToPlay (kSr, 256);
    other.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (other.getRealParam (0, idx::Conv::Reverse) >= 0.5f && other.isReverseOn (0), "Reverse is stored in presets and sessions");
}

static void testStateMigration()
{
    std::printf ("[state migration v1 -> v2]\n");
    auto normOf = [] (int type, int k, float real) { return (double) toNorm (specsFor (type)[(size_t) k], real); };

    // a state written by the first version: 4-band EQ, 20 parameters per slot, no "ver"
    juce::XmlElement old ("INSOMNIA_STUDIO");
    auto add = [&] (const juce::String& id, double v)
    {
        auto* e = old.createNewChildElement ("PARAM");
        e->setAttribute ("id", id); e->setAttribute ("value", v);
    };
    add ("in_gain", 0.0); add ("out_gain", 0.0); add ("bypass", 0.0);
    add ("s1_type", 1.0); add ("s1_on", 1.0);
    const float oldF[4] = { 120.f, 400.f, 2500.f, 8000.f }, oldG[4] = { -3.f, 5.f, 1.5f, -4.f };
    for (int b = 0; b < 4; ++b)
    {
        add ("s1_p" + juce::String (b * 4 + 0), normOf (kDynEQ, 0, oldF[b]));
        add ("s1_p" + juce::String (b * 4 + 1), normOf (kDynEQ, 1, oldG[b]));
        add ("s1_p" + juce::String (b * 4 + 2), normOf (kDynEQ, 2, 1.f));
        add ("s1_p" + juce::String (b * 4 + 3), normOf (kDynEQ, 3, b == 1 ? 60.f : 0.f));
    }
    add ("s1_p16", normOf (kDynEQ, idx::EQ::Thr, -30.f)); add ("s1_p17", normOf (kDynEQ, idx::EQ::Atk, 5.f));
    add ("s1_p18", normOf (kDynEQ, idx::EQ::Rel, 200.f)); add ("s1_p19", normOf (kDynEQ, idx::EQ::Out, 2.f));
    add ("s2_type", 6.0); add ("s2_on", 1.0);                               // a convolver: the "Reverse" parameter did not exist yet
    for (int k = 0; k < 5; ++k) add ("s2_p" + juce::String (k), normOf (kConvolver, k, k == 0 ? 40.f : specsFor (kConvolver)[(size_t) k].defV));

    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);
    proc.applyFactoryPreset (3);                                            // something very different first
    CHECK (proc.applyStateXml (old), "a version-1 state still loads");

    auto close = [&] (int s, int k, float want, float tol) { return std::abs (proc.getRealParam (s, k) - want) < tol; };
    CHECK (proc.getSlotType (0) == kDynEQ && proc.getSlotType (1) == kConvolver && proc.getSlotType (2) == kEmpty,
           "slot types are kept, unused slots are empty");
    CHECK (close (0, idx::EQ::B1F, 120.f, 1.f) && close (0, idx::EQ::B1G, -3.f, 0.1f), "old band 1 -> new band 1");
    CHECK (close (0, idx::EQ::B3F, 400.f, 2.f) && close (0, idx::EQ::B3G, 5.f, 0.1f) && close (0, idx::EQ::B3D, 60.f, 0.6f), "old band 2 -> new band 3");
    CHECK (close (0, idx::EQ::B5F, 2500.f, 8.f) && close (0, idx::EQ::B5G, 1.5f, 0.1f), "old band 3 -> new band 5");
    CHECK (close (0, idx::EQ::B7F, 8000.f, 20.f) && close (0, idx::EQ::B7G, -4.f, 0.1f), "old band 4 -> new band 7");
    CHECK (close (0, idx::EQ::Thr, -30.f, 0.1f) && close (0, idx::EQ::Atk, 5.f, 0.1f) && close (0, idx::EQ::Rel, 200.f, 2.f)
           && close (0, idx::EQ::Out, 2.f, 0.1f), "threshold / attack / release / output are carried over");
    CHECK (close (0, idx::EQ::B2G, 0.f, 0.01f) && close (0, idx::EQ::B2F, 200.f, 1.f) && close (0, idx::EQ::B4F, 1200.f, 4.f)
           && close (0, idx::EQ::B6F, 6500.f, 15.f), "the three new bands start flat at their default frequencies");
    CHECK (close (1, idx::Conv::Mix, 40.f, 0.5f) && proc.getRealParam (1, idx::Conv::Reverse) < 0.5f, "new parameters get their defaults");

    auto saved = proc.createStateXml();
    CHECK (saved->getIntAttribute ("ver") == InsomniaProcessor::kStateVersion, "new states are marked with the version");
    int params = 0; for (auto* e : saved->getChildIterator()) if (e->hasTagName ("PARAM")) ++params;
    CHECK (params == 3 + kNumSlots * (2 + kMaxParams), "a saved state lists every parameter");
}

// ------------------------------------------------------------------ converter
static juce::String foreignXml()
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<PARAMS>"
           "<PARAM id=\"comp_threshold\" value=\"-22.5\"/><PARAM id=\"comp_ratio\" value=\"4\"/>"
           "<PARAM id=\"comp_attack\" value=\"12\"/><PARAM id=\"comp_release\" value=\"140\"/>"
           "<PARAM id=\"reverb_mix\" value=\"0.25\"/><PARAM id=\"reverb_decay\" value=\"2.4\"/><PARAM id=\"reverb_pre_delay\" value=\"30 ms\"/>"
           "<PARAM id=\"eq_band1_freq\" value=\"100\"/><PARAM id=\"eq_band1_gain\" value=\"-4\"/>"
           "<PARAM id=\"eq_band3_freq\" value=\"3000\"/><PARAM id=\"eq_band3_gain\" value=\"3.5\"/><PARAM id=\"eq_band3_q\" value=\"1.2\"/>"
           "<PARAM id=\"master_volume\" value=\"0.7\"/><PARAM id=\"comp_bypass\" value=\"0\"/>"
           "</PARAMS>";
}

static int slotOfType (InsomniaProcessor& p, int type)
{
    for (int s = 0; s < kNumSlots; ++s) if (p.getSlotType (s) == type) return s;
    return -1;
}

static void printReport (const ConvertResult& r)
{
    for (auto& l : r.report) std::printf ("        %s\n", l.toRawUTF8());
}

static void testConverter()
{
    std::printf ("[converter: presets of other plug-ins]\n");
    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 256);
    proc.prepareToPlay (kSr, 256);

    auto convertAndLoad = [&] (const juce::MemoryBlock& data, const char* name)
    {
        auto r = convertForeignPreset (data.getData(), data.getSize(), name);
        printReport (r);
        if (r.state != nullptr) proc.applyStateXml (*r.state);
        return r;
    };

    // ---- 1. plain XML (JUCE-style parameter list) inside a made-up .fst wrapper
    {
        juce::MemoryBlock fst;
        const char header[] = "FLhd\x06\0\0\0 some host wrapper bytes \xff\xfe";
        fst.append (header, sizeof (header));
        const auto x = foreignXml().toStdString();
        fst.append (x.data(), x.size());
        fst.append ("\0\0\0\0", 4);
        auto r = convertAndLoad (fst, "xml.fst");
        CHECK (r.state != nullptr && r.found >= 12, "XML parameters inside a binary wrapper are found");

        const int c = slotOfType (proc, kCompressor), rv = slotOfType (proc, kReverb), eq = slotOfType (proc, kDynEQ);
        CHECK (c >= 0 && rv >= 0 && eq >= 0, "compressor, reverb and EQ slots are created");
        CHECK (c >= 0 && std::abs (proc.getRealParam (c, idx::Comp::Thr) + 22.5f) < 0.1f && std::abs (proc.getRealParam (c, idx::Comp::Ratio) - 4.f) < 0.05f
               && std::abs (proc.getRealParam (c, idx::Comp::Atk) - 12.f) < 0.2f && std::abs (proc.getRealParam (c, idx::Comp::Rel) - 140.f) < 2.f,
               "compressor threshold / ratio / attack / release are mapped");
        CHECK (rv >= 0 && std::abs (proc.getRealParam (rv, idx::Rev::Mix) - 25.f) < 0.5f && std::abs (proc.getRealParam (rv, idx::Rev::Decay) - 2.4f) < 0.05f
               && std::abs (proc.getRealParam (rv, idx::Rev::PreDelay) - 30.f) < 0.6f,
               "reverb: a 0-1 mix becomes percent, decay and \"30 ms\" pre-delay are mapped");
        CHECK (eq >= 0 && std::abs (proc.getRealParam (eq, idx::EQ::B1F) - 100.f) < 1.f && std::abs (proc.getRealParam (eq, idx::EQ::B1G) + 4.f) < 0.1f
               && std::abs (proc.getRealParam (eq, idx::EQ::B5F) - 3000.f) < 8.f && std::abs (proc.getRealParam (eq, idx::EQ::B5G) - 3.5f) < 0.1f
               && std::abs (proc.getRealParam (eq, idx::EQ::B5Q) - 1.2f) < 0.05f,
               "EQ bands land on the matching Insomnia bands");
        CHECK (c >= 0 && proc.isSlotOn (c), "an effect whose bypass flag is 0 stays on");
        CHECK (c >= 0 && rv >= 0 && c < rv, "the chain keeps the order of the original file");
        CHECK (r.mapped >= 10 && r.mapped < r.found, "settings that mean nothing to Insomnia (master_volume) are reported as not converted");
    }

    // ---- 2. JSON with named modules
    {
        const juce::String json = "{ \"plugin\": \"Vocal Thing\", \"modules\": ["
                                  " { \"type\": \"Compressor\", \"threshold\": -18, \"ratio\": 3, \"attack\": 0.01, \"release\": 80 },"
                                  " { \"type\": \"Delay\", \"time\": 375, \"feedback\": 35, \"mix\": 22 },"
                                  " { \"type\": \"Chorus\", \"rate\": 0.9, \"depth\": 0.4, \"mix\": 0.3 } ] }";
        juce::MemoryBlock b (json.toRawUTF8(), json.getNumBytesAsUTF8());
        auto r = convertAndLoad (b, "json.fst");
        const int c = slotOfType (proc, kCompressor), d = slotOfType (proc, kDelay), ch = slotOfType (proc, kChorus);
        CHECK (r.state != nullptr && c >= 0 && d >= 0 && ch >= 0, "JSON modules become compressor, delay and chorus");
        CHECK (c >= 0 && std::abs (proc.getRealParam (c, idx::Comp::Thr) + 18.f) < 0.1f && std::abs (proc.getRealParam (c, idx::Comp::Ratio) - 3.f) < 0.05f,
               "JSON compressor values are mapped");
        CHECK (c >= 0 && std::abs (proc.getRealParam (c, idx::Comp::Atk) - specsFor (kCompressor)[idx::Comp::Atk].defV) < 0.05f,
               "a value that is out of range for its control (attack 0.01) is skipped, not guessed");
        CHECK (d >= 0 && std::abs (proc.getRealParam (d, idx::Dly::TimeL) - 375.f) < 3.f && std::abs (proc.getRealParam (d, idx::Dly::Fb) - 35.f) < 0.6f
               && std::abs (proc.getRealParam (d, idx::Dly::Mix) - 22.f) < 0.5f, "JSON delay time / feedback / mix are mapped");
        CHECK (ch >= 0 && std::abs (proc.getRealParam (ch, idx::Cho::Rate) - 0.9f) < 0.05f && std::abs (proc.getRealParam (ch, idx::Cho::Depth) - 40.f) < 0.6f,
               "JSON chorus rate and depth (0-1 fraction) are mapped");
    }

    // ---- 3. wrappers: zlib / gzip, base64, UTF-16, JUCE binary XML, FXP chunk, VST3 preset
    const auto xmlUtf8 = foreignXml().toStdString();
    auto converts = [&] (const juce::MemoryBlock& b, const char* label)
    {
        auto r = convertForeignPreset (b.getData(), b.getSize(), label);
        const bool ok = r.state != nullptr && r.mapped >= 10;
        if (! ok) printReport (r);
        return ok;
    };

    {
        juce::MemoryBlock packed;
        {
            juce::MemoryOutputStream mo (packed, false);
            juce::GZIPCompressorOutputStream gz (mo);
            gz.write (xmlUtf8.data(), xmlUtf8.size());
        }
        juce::MemoryBlock wrapped;
        wrapped.append ("HEADERHEADER", 12);
        wrapped.append (packed.getData(), packed.getSize());
        CHECK (converts (wrapped, "deflate"), "compressed (zlib / gzip) settings are unpacked");
    }
    {
        const auto b64 = juce::Base64::toBase64 (xmlUtf8.data(), xmlUtf8.size());
        const juce::String text = "{\"chunk\":\"" + b64 + "\"}";
        juce::MemoryBlock b (text.toRawUTF8(), text.getNumBytesAsUTF8());
        CHECK (converts (b, "base64"), "base64-wrapped settings are decoded");
    }
    {
        juce::MemoryBlock b;
        for (auto c : xmlUtf8) { b.append (&c, 1); b.append ("\0", 1); }
        CHECK (converts (b, "utf16"), "UTF-16 text is read");
    }
    {
        juce::MemoryBlock bin;
        auto xml = juce::XmlDocument::parse (foreignXml());
        juce::AudioProcessor::copyXmlToBinary (*xml, bin);
        CHECK (converts (bin, "vc2"), "JUCE binary XML is read");

        // VST2 chunk preset (FPCh) holding that data
        juce::MemoryBlock fxp;
        auto be = [&] (juce::uint32 v) { const char c[4] = { (char) (v >> 24), (char) (v >> 16), (char) (v >> 8), (char) v }; fxp.append (c, 4); };
        fxp.append ("CcnK", 4); be (0); fxp.append ("FPCh", 4); be (1); fxp.append ("AbCd", 4); be (1); be (0);
        char name[28] = {}; std::strcpy (name, "Imported"); fxp.append (name, 28);
        be ((juce::uint32) bin.getSize()); fxp.append (bin.getData(), bin.getSize());
        auto r = convertForeignPreset (fxp.getData(), fxp.getSize(), "chunk.fxp");
        CHECK (r.state != nullptr && r.mapped >= 10 && r.sourceHint.contains ("AbCd"), "VST2 chunk presets (.fxp) are opened and the plug-in id is reported");
    }
    {
        // VST3 .vstpreset: header, one chunk, chunk list
        juce::MemoryBlock vp;
        auto le32 = [&] (juce::uint32 v) { const char c[4] = { (char) v, (char) (v >> 8), (char) (v >> 16), (char) (v >> 24) }; vp.append (c, 4); };
        auto le64 = [&] (juce::uint64 v) { le32 ((juce::uint32) v); le32 ((juce::uint32) (v >> 32)); };
        vp.append ("VST3", 4); le32 (1); vp.append ("0123456789ABCDEF0123456789ABCDEF", 32);
        const size_t listOffsetPos = vp.getSize(); le64 (0);
        const size_t chunkOff = vp.getSize();
        vp.append (xmlUtf8.data(), xmlUtf8.size());
        const size_t listOff = vp.getSize();
        vp.append ("List", 4); le32 (1); vp.append ("Comp", 4); le64 (chunkOff); le64 (xmlUtf8.size());
        const juce::uint64 lo = listOff;
        for (int i = 0; i < 8; ++i) vp[listOffsetPos + (size_t) i] = (char) (lo >> (8 * i));
        CHECK (converts (vp, "vstpreset"), "VST3 .vstpreset files are opened");
    }

    // ---- 4. honest failures
    {
        juce::MemoryBlock junk; junk.setSize (6000); juce::Random rr (77); for (size_t i = 0; i < 6000; ++i) junk[i] = (char) rr.nextInt (256);
        auto r = convertForeignPreset (junk.getData(), junk.getSize(), "binary.fst");
        printReport (r);
        CHECK (r.state == nullptr && r.diagnostics.isNotEmpty() && r.report.size() > 0, "private binary data is reported, with a diagnostics text for the developer");
    }
    {
        juce::MemoryBlock fxp;
        auto be = [&] (juce::uint32 v) { const char c[4] = { (char) (v >> 24), (char) (v >> 16), (char) (v >> 8), (char) v }; fxp.append (c, 4); };
        fxp.append ("CcnK", 4); be (0); fxp.append ("FxCk", 4); be (1); fxp.append ("AbCd", 4); be (1); be (3);
        char name[28] = {}; fxp.append (name, 28);
        for (int i = 0; i < 3; ++i) be (0x3f000000);
        auto r = convertForeignPreset (fxp.getData(), fxp.getSize(), "plain.fxp");
        printReport (r);
        CHECK (r.state == nullptr && r.report.joinIntoString (" ").contains ("unnamed"), "lists of unnamed numbers are not guessed at");
    }
    {
        const juce::String x = "<P><PARAM id=\"comp_threshold\" value=\"0.5\"/><PARAM id=\"comp_ratio\" value=\"40\"/></P>";
        juce::MemoryBlock b (x.toRawUTF8(), x.getNumBytesAsUTF8());
        auto r = convertForeignPreset (b.getData(), b.getSize(), "odd.fst");
        printReport (r);
        CHECK (r.state == nullptr, "values that do not fit any Insomnia control are never forced in");
    }

    // ---- 5. through the preset library (what the Import tab does)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("insomnia_convert_test");
        dir.deleteRecursively(); dir.createDirectory();
        auto f = dir.getChildFile ("Foreign Chain.fst");
        juce::MemoryBlock fst; fst.append ("XXXXXXXXXXXXXXXXXXXX", 20); fst.append (xmlUtf8.data(), xmlUtf8.size());
        f.replaceWithData (fst.getData(), fst.getSize());
        auto rep = proc.presets.importFstFiles ({ f });
        for (auto& l : rep.lines) std::printf ("        %s\n", l.toRawUTF8());
        CHECK (rep.imported == 1 && rep.failed == 0, "a preset of another plug-in is imported through the library");
        const Preset* pr = nullptr;
        for (auto& p : proc.presets.all()) if (p.converted && p.name == "Foreign Chain") pr = &p;
        CHECK (pr != nullptr, "it is listed as a converted preset");
        if (pr != nullptr)
        {
            proc.applyFactoryPreset (0);
            CHECK (proc.presets.load (*pr) && slotOfType (proc, kReverb) >= 0, "and loads like any other preset");
            const Preset copy = *pr;
            proc.presets.remove (copy);
        }
        PresetManager::getFstDir().getChildFile ("Foreign Chain.fst").deleteFile();

        // a file that cannot be converted leaves a technical report next to the library
        auto bad = dir.getChildFile ("Opaque.fst");
        juce::MemoryBlock junk; junk.setSize (3000); juce::Random rr (3); for (size_t i = 0; i < 3000; ++i) junk[i] = (char) rr.nextInt (256);
        bad.replaceWithData (junk.getData(), junk.getSize());
        auto rep2 = proc.presets.importFstFiles ({ bad });
        CHECK (rep2.failed == 1 && PresetManager::getFstDir().getChildFile ("Opaque - import report.txt").existsAsFile(),
               "an unreadable file gets a technical report saved");
        PresetManager::getFstDir().getChildFile ("Opaque - import report.txt").deleteFile();
        dir.deleteRecursively();
    }
}

static void testNewFactoryPresets()
{
    std::printf ("[new factory presets]\n");
    bool gate = false, chorus = false, limiter = false, reverse = false;
    for (auto& fp : getFactoryPresets())
        for (auto& s : fp.slots)
        {
            gate |= s.type == kNoiseGate; chorus |= s.type == kChorus; limiter |= s.type == kLimiter;
            if (s.type == kConvolver) for (auto& kv : s.values) if (kv.first == idx::Conv::Reverse && kv.second >= 0.5f) reverse = true;
        }
    CHECK (gate && chorus && limiter && reverse, "factory presets showcase the gate, chorus, limiter and reversed convolver");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const bool legacyOrder = argc > 1 && juce::String (argv[1]) == "--legacy-order";
    const bool onlyProcessor = argc > 1 && juce::String (argv[1]) == "--only-processor";
    if (argc > 1 && juce::String (argv[1]) == "--converter") { testConverter(); std::printf ("\n%d checks, %d failed\n", checks, failures); return failures == 0 ? 0 : 1; }
    if (argc > 1 && juce::String (argv[1]) == "--dsp")
    {
        testEqSevenBandsAndSolo(); testNoiseGate(); testChorus(); testLimiter();
        std::printf ("\n%d checks, %d failed\n", checks, failures); return failures == 0 ? 0 : 1;
    }
    if (! onlyProcessor)
    {
        testSpecs();
        testDynEQ();
        testCompressor();
        testDeEsser();
        testReverb();
        testFlangerDelay();
    }
    if (! legacyOrder && ! onlyProcessor)
    {
        testConvolverDirect();
        debugConvolverInProcessor();
    }
    if (! onlyProcessor)
    {
        testEqSevenBandsAndSolo();
        testNoiseGate();
        testChorus();
        testLimiter();
    }
    testProcessor();
    testFstImport();
    testLimiterInProcessor();
    testSoloLifecycle();
    testConvolverReverse();
    testStateMigration();
    testConverter();
    testNewFactoryPresets();

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
