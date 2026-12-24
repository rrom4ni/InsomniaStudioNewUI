#pragma once
#include "Theme.h"
#include "PluginProcessor.h"
#include "Widgets.h"

namespace ins
{
// Picture that goes with each non-EQ effect. It reads the live parameter values,
// so it always matches the knobs and updates while you turn them.
class FxVisual : public juce::Component, private juce::Timer
{
public:
    FxVisual (InsomniaProcessor& p, int slotIndex, int fxType) : proc (p), slot (slotIndex), type (fxType)
    {
        refreshIR();
        startTimerHz (24);
    }
    ~FxVisual() override { stopTimer(); }

    GrMeter* grMeter = nullptr;      // optional, owned by the parent

    void refreshIR()
    {
        if (type == kConvolver) irPreview = proc.getIRPreview (slot, 240);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto whole = getLocalBounds().toFloat();
        theme::paintWell (g, whole, 6.f);

        // the drawings below were laid out for a smaller screen: scale them up
        constexpr float k = 1.30f;
        g.addTransform (juce::AffineTransform::scale (k));
        const auto all = whole / k;

        const auto r = all.reduced (20.f, 14.f);
        switch (type)
        {
            case kCompressor: paintCompressor (g, r); break;
            case kDeEsser:    paintDeEsser (g, r);    break;
            case kReverb:     paintReverb (g, r);     break;
            case kFlanger:    paintFlanger (g, r);    break;
            case kConvolver:  paintConvolver (g, r);  break;
            case kDelay:      paintDelay (g, r);      break;
            case kNoiseGate:  paintGate (g, r);       break;
            case kChorus:     paintChorus (g, r);     break;
            case kLimiter:    paintLimiter (g, r);    break;
            default: break;
        }
    }

private:
    float P (int k) const { return proc.getRealParam (slot, k); }

    void timerCallback() override
    {
        if (grMeter != nullptr) grMeter->setReduction (proc.getSlotMeter (slot));
        if (type == kConvolver)
        {
            const bool rev = P (idx::Conv::Reverse) >= 0.5f;
            if (rev != lastReverse) { lastReverse = rev; irPreview = proc.getIRPreview (slot, 240); }
        }
        repaint();
    }

    void caption (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& left, const juce::String& right = {}) const
    {
        g.setColour (theme::dim.brighter (0.15f));
        g.setFont (theme::caps (11.f, true, 0.20f));
        g.drawText (left.toUpperCase(), r.toNearestInt().removeFromTop (16), juce::Justification::topLeft);
        if (right.isNotEmpty())
        {
            g.setColour (theme::accent);
            g.setFont (theme::font (12.5f, true));
            g.drawText (right, r.toNearestInt().removeFromTop (16), juce::Justification::topRight);
        }
    }

    void glowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w = 2.f) const
    {
        theme::glowStroke (g, p, c, w);
    }

    // ---------------------------------------------------------------- compressor
    void paintCompressor (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Comp;
        const float thr = P (Thr), ratio = P (Ratio), knee = P (Knee), makeup = P (Makeup);
        caption (g, r, "TRANSFER CURVE", "THRESHOLD " + juce::String (thr, 1) + " dB   RATIO " + juce::String (ratio, 1) + ":1");

        auto plot = r.withTrimmedTop (22.f).withTrimmedLeft (4.f);
        const float side = juce::jmin (plot.getWidth(), plot.getHeight());
        plot = plot.withSizeKeepingCentre (side, side);

        auto X = [&] (float db) { return plot.getX() + plot.getWidth() * (db + 60.f) / 60.f; };
        auto Y = [&] (float db) { return plot.getBottom() - plot.getHeight() * (db + 60.f) / 60.f; };

        g.setColour (theme::grid());
        for (int db = -60; db <= 0; db += 12)
        {
            g.drawHorizontalLine ((int) Y ((float) db), plot.getX(), plot.getRight());
            g.drawVerticalLine ((int) X ((float) db), plot.getY(), plot.getBottom());
        }
        g.setColour (theme::accent.withAlpha (0.35f));
        g.drawLine (X (-60.f), Y (-60.f), X (0.f), Y (0.f), 1.f);                   // unity

        juce::Path curve;
        const float slope = 1.f / std::max (1.f, ratio) - 1.f;
        for (int i = 0; i <= 120; ++i)
        {
            const float x = -60.f + 60.f * (float) i / 120.f;
            const float over = x - thr;
            float gr = 0.f;
            if (knee > 0.01f && 2.f * over > -knee && 2.f * over < knee)
            {
                const float t = over + knee * 0.5f;
                gr = slope * t * t / (2.f * knee);
            }
            else if (2.f * over >= knee || (knee <= 0.01f && over > 0.f))
                gr = slope * over;
            const float out = juce::jlimit (-60.f, 6.f, x + gr + makeup);
            const float px = X (x), py = Y (out);
            if (i == 0) curve.startNewSubPath (px, py); else curve.lineTo (px, py);
        }
        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());
        glowPath (g, curve, theme::accent);
        g.restoreState();

        g.setColour (theme::hot.withAlpha (0.7f));
        g.drawVerticalLine ((int) X (thr), plot.getY(), plot.getBottom());
        g.setColour (theme::dim);
        g.setFont (theme::font (10.f, true));
        g.drawText ("IN dB", plot.toNearestInt().removeFromBottom (14), juce::Justification::centredRight);
        g.drawText ("OUT", plot.toNearestInt().removeFromTop (14), juce::Justification::topLeft);
    }

    // ----------------------------------------------------------------- de-esser
    void paintDeEsser (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Ess;
        const float f0 = P (Freq), q = P (Width), range = P (Range);
        caption (g, r, "DETECTION BAND", juce::String (f0, 0) + " Hz   RANGE -" + juce::String (range, 1) + " dB");

        auto plot = r.withTrimmedTop (24.f).withTrimmedBottom (16.f);
        Biquad bp; bp.makeBandpass (48000.0, f0, q);
        const float lo = 1000.f, hi = 20000.f;
        auto X = [&] (float f) { return plot.getX() + plot.getWidth() * std::log (f / lo) / std::log (hi / lo); };
        auto Y = [&] (float db) { return plot.getBottom() - plot.getHeight() * (db + 48.f) / 54.f; };

        g.setColour (theme::grid());
        for (float f : { 1000.f, 2000.f, 5000.f, 10000.f, 20000.f })
        {
            g.drawVerticalLine ((int) X (f), plot.getY(), plot.getBottom());
            g.setColour (theme::dim);
            g.setFont (theme::font (10.f, true));
            g.drawText (f >= 1000.f ? juce::String ((int) (f / 1000.f)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (X (f) - 20.f, plot.getBottom() + 1.f, 40.f, 14.f).toNearestInt(), juce::Justification::centred);
            g.setColour (theme::grid());
        }

        juce::Path curve, fill;
        for (int i = 0; i <= 200; ++i)
        {
            const float f = lo * std::pow (hi / lo, (float) i / 200.f);
            const float y = Y (juce::jlimit (-48.f, 6.f, (float) bp.magnitudeDb (f, 48000.0)));
            const float x = X (f);
            if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, plot.getBottom()); fill.lineTo (x, y); }
            else        { curve.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (theme::hot.withAlpha (0.35f), 0.f, plot.getY(), theme::accent2.withAlpha (0.02f), 0.f, plot.getBottom(), false));
        g.fillPath (fill);
        glowPath (g, curve, theme::hot);
    }

    // ------------------------------------------------------------------- reverb
    void paintReverb (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Rev;
        const float decay = P (Decay), pre = P (PreDelay), size = P (Size);
        caption (g, r, "DECAY TAIL", juce::String (decay, 2) + " s   PRE " + juce::String (pre, 0) + " ms");

        auto plot = r.withTrimmedTop (24.f);
        const float tMax = juce::jmax (1.5f, decay * 1.15f + pre * 0.001f);
        auto X = [&] (float t) { return plot.getX() + plot.getWidth() * t / tMax; };

        g.setColour (theme::grid());
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());

        juce::Random rng (11);
        juce::Path top, bottom;
        const int n = 260;
        for (int i = 0; i <= n; ++i)
        {
            const float t = tMax * (float) i / (float) n;
            const float tt = t - pre * 0.001f;
            float a = tt < 0.f ? 0.f : std::exp (-6.9078f * tt / decay);
            const float early = tt >= 0.f && tt < 0.08f + size * 0.0008f ? 0.25f : 0.f;
            a = juce::jlimit (0.f, 1.f, a * (0.85f + 0.15f * rng.nextFloat()) + early * rng.nextFloat());
            const float h = a * plot.getHeight() * 0.5f;
            if (i == 0) { top.startNewSubPath (X (t), plot.getCentreY() - h); bottom.startNewSubPath (X (t), plot.getCentreY() + h); }
            else        { top.lineTo (X (t), plot.getCentreY() - h); bottom.lineTo (X (t), plot.getCentreY() + h); }
        }
        juce::Path shape = top;
        shape.lineTo (plot.getRight(), plot.getCentreY());
        shape.addPath (bottom);
        g.setGradientFill (juce::ColourGradient (theme::accent2.withAlpha (0.5f), 0.f, plot.getCentreY() - plot.getHeight() * 0.5f,
                                                 theme::accent2.withAlpha (0.03f), 0.f, plot.getCentreY(), false));
        g.fillPath (top);
        g.fillPath (bottom);
        glowPath (g, top, theme::accent, 1.6f);
        glowPath (g, bottom, theme::accent, 1.6f);

        g.setColour (theme::hot);
        g.drawVerticalLine ((int) X (pre * 0.001f), plot.getY(), plot.getBottom());
        g.setColour (theme::dim);
        g.setFont (theme::font (10.f, true));
        g.drawText (juce::String (tMax, 1) + " s", plot.toNearestInt().removeFromBottom (14), juce::Justification::centredRight);
    }

    // ------------------------------------------------------------------ flanger
    void paintFlanger (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Fla;
        const float rate = P (Rate), depth = P (Depth) * 0.01f, off = P (Stereo) / 360.f;
        const bool tri = P (Shape) >= 0.5f;
        caption (g, r, "SWEEP (L / R)", juce::String (rate, 2) + " Hz   " + juce::String (P (Delay), 2) + " ms");

        auto plot = r.withTrimmedTop (24.f);
        const float cycles = 2.f;
        auto wave = [&] (float ph)
        {
            ph -= std::floor (ph);
            return tri ? 2.f * std::abs (2.f * ph - 1.f) - 1.f : std::sin (juce::MathConstants<float>::twoPi * ph);
        };
        g.setColour (theme::grid());
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());

        juce::Path l, rr;
        for (int i = 0; i <= 240; ++i)
        {
            const float ph = cycles * (float) i / 240.f;
            const float x = plot.getX() + plot.getWidth() * (float) i / 240.f;
            const float yl = plot.getCentreY() - wave (ph) * depth * plot.getHeight() * 0.45f;
            const float yr = plot.getCentreY() - wave (ph + off) * depth * plot.getHeight() * 0.45f;
            if (i == 0) { l.startNewSubPath (x, yl); rr.startNewSubPath (x, yr); }
            else        { l.lineTo (x, yl); rr.lineTo (x, yr); }
        }
        glowPath (g, rr, theme::hot, 1.8f);
        glowPath (g, l, theme::accent, 2.f);
    }

    // ---------------------------------------------------------------- convolver
    void paintConvolver (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        const bool rev = P (idx::Conv::Reverse) >= 0.5f;
        caption (g, r, rev ? "IMPULSE RESPONSE  -  REVERSED (swells up instead of fading out)" : "IMPULSE RESPONSE", proc.getIRName (slot));
        auto plot = r.withTrimmedTop (24.f);
        const int n = (int) irPreview.size();
        if (n == 0) return;

        g.setColour (theme::grid());
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());

        const float w = plot.getWidth() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float a = std::pow (irPreview[(size_t) i], 0.6f);
            const float h = a * plot.getHeight() * 0.5f;
            g.setGradientFill (juce::ColourGradient (rev ? theme::hot : theme::accent, 0.f, plot.getCentreY() - h, theme::accent2.withAlpha (0.35f), 0.f, plot.getCentreY(), false));
            g.fillRect (plot.getX() + w * (float) i, plot.getCentreY() - h, std::max (1.f, w - 0.5f), h * 2.f);
        }
    }

    // -------------------------------------------------------------------- delay
    void paintDelay (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Dly;
        const int sync = (int) std::lround (P (Sync));
        double msL = P (TimeL), msR = P (TimeR);
        if (sync > 0) { msL = msR = 60000.0 / 120.0 * DelayFx::beatsFor (sync); }
        const float fb = P (Fb) * 0.01f;
        const bool pp = P (PingPong) >= 0.5f;

        caption (g, r, "ECHOES", sync > 0 ? juce::String ("synced (shown at 120 bpm)")
                                          : juce::String (msL, 0) + " / " + juce::String (msR, 0) + " ms");
        auto plot = r.withTrimmedTop (24.f);
        const double totalMs = std::max (800.0, std::max (msL, msR) * 5.5);
        auto X = [&] (double ms) { return plot.getX() + plot.getWidth() * (float) (ms / totalMs); };

        g.setColour (theme::grid());
        g.drawHorizontalLine ((int) plot.getBottom(), plot.getX(), plot.getRight());

        g.setColour (theme::text);                                                  // dry
        g.fillRoundedRectangle (X (0.0) - 1.5f, plot.getY() + 4.f, 3.f, plot.getHeight() - 4.f, 1.5f);

        auto drawTap = [&] (double ms, float amp, int ch)
        {
            if (amp < 0.02f || ms > totalMs) return;
            const auto col = ch == 0 ? theme::accent : theme::hot;
            const float h = (plot.getHeight() - 4.f) * amp * (ch == 0 ? 0.92f : 0.78f);
            g.setColour (col.withAlpha (0.35f));
            g.fillRoundedRectangle (X (ms) - 3.5f, plot.getBottom() - h, 7.f, h, 3.f);
            g.setColour (col);
            g.fillRoundedRectangle (X (ms) - 1.5f, plot.getBottom() - h, 3.f, h, 1.5f);
        };

        if (pp)
        {
            // L line -> R line -> L line ... : echoes alternate sides, times add up
            double t = 0.0;
            for (int i = 0; i < 40; ++i)
            {
                t += (i % 2 == 0) ? msL : msR;
                drawTap (t, std::pow (fb, (float) i), i % 2);
            }
        }
        else
        {
            for (int i = 1; i < 40; ++i)
            {
                drawTap (msL * i, std::pow (fb, (float) (i - 1)), 0);
                drawTap (msR * i, std::pow (fb, (float) (i - 1)) * 0.85f, 1);
            }
        }
    }


    // --------------------------------------------------------------- noise gate
    void paintGate (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Gate;
        const float thr = P (Thr), range = P (Range), hyst = P (Hyst);
        caption (g, r, "GATE CURVE", "THRESHOLD " + juce::String (thr, 1) + " dB   RANGE -" + juce::String (range, 0) + " dB");

        auto plot = r.withTrimmedTop (22.f).withTrimmedLeft (4.f);
        const float side = juce::jmin (plot.getWidth(), plot.getHeight());
        plot = plot.withSizeKeepingCentre (side, side);
        auto X = [&] (float db) { return plot.getX() + plot.getWidth() * (db + 90.f) / 90.f; };
        auto Y = [&] (float db) { return plot.getBottom() - plot.getHeight() * (db + 90.f) / 90.f; };

        g.setColour (theme::grid());
        for (int db = -90; db <= 0; db += 15)
        {
            g.drawHorizontalLine ((int) Y ((float) db), plot.getX(), plot.getRight());
            g.drawVerticalLine ((int) X ((float) db), plot.getY(), plot.getBottom());
        }
        g.setColour (theme::accent.withAlpha (0.35f));
        g.drawLine (X (-90.f), Y (-90.f), X (0.f), Y (0.f), 1.f);                     // unity

        // below the threshold the signal is turned down by "range", above it passes unchanged
        juce::Path curve;
        curve.startNewSubPath (X (-90.f), Y (juce::jmax (-90.f, -90.f - range)));
        curve.lineTo (X (thr - hyst), Y (thr - hyst - range));
        curve.lineTo (X (thr - hyst), Y (thr - hyst));
        curve.lineTo (X (thr), Y (thr));
        curve.lineTo (X (0.f), Y (0.f));
        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());
        glowPath (g, curve, theme::accent);
        g.restoreState();

        g.setColour (theme::hot.withAlpha (0.7f));
        g.drawVerticalLine ((int) X (thr), plot.getY(), plot.getBottom());
        g.setColour (theme::dim);
        g.setFont (theme::font (10.f, true));
        g.drawText ("IN dB", plot.toNearestInt().removeFromBottom (14), juce::Justification::centredRight);
        g.drawText ("OUT", plot.toNearestInt().removeFromTop (14), juce::Justification::topLeft);
    }

    // ------------------------------------------------------------------- chorus
    void paintChorus (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Cho;
        const int voices = (int) std::lround (P (Voices)) + 1;
        const float depth = P (Depth) * 0.01f, spread = P (Spread) * 0.01f * 0.5f;
        caption (g, r, "VOICES (detuned delay modulation)", juce::String (voices) + (voices == 1 ? " voice  " : " voices  ")
                                                          + juce::String (P (Rate), 2) + " Hz   " + juce::String (P (Delay), 1) + " ms");

        auto plot = r.withTrimmedTop (24.f);
        g.setColour (theme::grid());
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());

        static const float detune[6] = { 1.0f, 0.93f, 1.07f, 0.86f, 1.13f, 0.8f };
        static const float start[6]  = { 0.f, 0.5f, 0.25f, 0.75f, 0.125f, 0.625f };
        for (int v = voices - 1; v >= 0; --v)
        {
            juce::Path l;
            for (int i = 0; i <= 240; ++i)
            {
                const float ph = 2.f * (float) i / 240.f * detune[v] + start[v] + spread * (float) v / 6.f;
                const float x = plot.getX() + plot.getWidth() * (float) i / 240.f;
                const float y = plot.getCentreY() - std::sin (juce::MathConstants<float>::twoPi * ph) * (0.15f + 0.8f * depth) * plot.getHeight() * 0.45f;
                if (i == 0) l.startNewSubPath (x, y); else l.lineTo (x, y);
            }
            glowPath (g, l, v == 0 ? theme::accent : theme::bandColour (v), v == 0 ? 2.f : 1.4f);
        }
    }

    // ------------------------------------------------------------------ limiter
    void paintLimiter (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        using namespace idx::Lim;
        const float ceilDb = P (Ceiling), gainDb = P (Gain);
        caption (g, r, "PEAKS BEFORE / AFTER", "CEILING " + juce::String (ceilDb, 1) + " dB   GAIN +" + juce::String (gainDb, 1) + " dB");

        auto plot = r.withTrimmedTop (24.f);
        const float ceilLin = juce::Decibels::decibelsToGain (ceilDb), inG = juce::Decibels::decibelsToGain (gainDb);
        const int n = 320;
        std::vector<float> x ((size_t) n), env ((size_t) n), gr ((size_t) n), y ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) n;
            const float swell = 0.55f + 0.45f * std::sin (juce::MathConstants<float>::twoPi * t * 1.3f - 0.8f);
            x[(size_t) i] = inG * 0.85f * swell * (std::sin (juce::MathConstants<float>::twoPi * t * 9.f)
                                                   + 0.35f * std::sin (juce::MathConstants<float>::twoPi * t * 23.f + 0.6f));
        }
        const int la = 10;                                                         // look-ahead window, in drawing points
        for (int i = 0; i < n; ++i)
        {
            float m = 0.f;
            for (int k = std::max (0, i - la); k <= std::min (n - 1, i + la); ++k) m = std::max (m, std::abs (x[(size_t) k]));
            env[(size_t) i] = m;
            gr[(size_t) i] = m > ceilLin ? ceilLin / m : 1.f;
        }
        for (int i = 0; i < n; ++i)
        {
            float s = 0.f; int c = 0;
            for (int k = std::max (0, i - la); k <= std::min (n - 1, i + la); ++k) { s += gr[(size_t) k]; ++c; }
            y[(size_t) i] = std::min (x[(size_t) i] * (s / (float) c), ceilLin);
        }

        const float half = plot.getHeight() * 0.5f, scale = half / 1.5f;
        auto Y = [&] (float a) { return plot.getCentreY() - a * scale; };
        g.setColour (theme::grid());
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());

        g.setColour (theme::hot.withAlpha (0.75f));
        g.drawHorizontalLine ((int) Y (ceilLin), plot.getX(), plot.getRight());
        g.drawHorizontalLine ((int) Y (-ceilLin), plot.getX(), plot.getRight());

        juce::Path before, after;
        for (int i = 0; i < n; ++i)
        {
            const float px = plot.getX() + plot.getWidth() * (float) i / (float) (n - 1);
            const float yb = juce::jlimit (plot.getY(), plot.getBottom(), Y (x[(size_t) i]));
            const float ya = Y (y[(size_t) i]);
            if (i == 0) { before.startNewSubPath (px, yb); after.startNewSubPath (px, ya); }
            else        { before.lineTo (px, yb); after.lineTo (px, ya); }
        }
        g.saveState();
        g.reduceClipRegion (plot.toNearestInt());
        g.setColour (theme::dim.withAlpha (0.55f));
        g.strokePath (before, juce::PathStrokeType (1.2f));
        glowPath (g, after, theme::accent, 1.8f);
        g.restoreState();
    }

    InsomniaProcessor& proc;
    int slot, type;
    std::vector<float> irPreview;
    bool lastReverse = false;
};

} // namespace ins
