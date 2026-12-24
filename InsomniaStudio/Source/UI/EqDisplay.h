#pragma once
#include "Theme.h"
#include "PluginProcessor.h"
#include "Widgets.h"

namespace ins
{
// Frequency-response display of the 7-band dynamic EQ with draggable band handles.
//   drag a handle         : frequency (x) and gain (y)
//   mouse wheel           : Q of the band under the cursor (or the selected band)
//   double-click a handle : reset that band's gain
//   Ctrl/Cmd + click      : SOLO that band - you hear only the frequency region the band works on
//   Shift + press + drag  : AUDITION - hear a narrow slice of the sound at the pointer, any frequency
//                           (wheel while pressed = narrower / wider slice)
// Solo is only for listening: it is never saved and is cleared when the editor closes.
class EqDisplay : public juce::Component, private juce::Timer
{
public:
    EqDisplay (InsomniaProcessor& p, int slotIndex) : proc (p), slot (slotIndex) { startTimerHz (30); }
    ~EqDisplay() override { stopTimer(); }

    std::function<void (int)> onBandSelected;
    std::function<void()> onSoloChanged;

    void setSelected (int b)
    {
        selected = juce::jlimit (0, kEqBands - 1, b);
        if (proc.getEqSoloMode (slot) == 1) proc.setEqSolo (slot, 1, selected);     // solo follows the selected band
        repaint();
    }

    void setBandSolo (bool on)
    {
        proc.setEqSolo (slot, on ? 1 : 0, selected);
        if (onSoloChanged) onSoloChanged();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto all = getLocalBounds().toFloat();
        paintWell (g, all, 6.f);

        const auto r = plot();

        // ---- grid: dB lines, and fine frequency lines (decades and their multiples)
        g.setFont (font (15.f, true));
        for (int db = -(int) kRange; db <= (int) kRange; db += 6)
        {
            const float y = yForDb ((float) db);
            g.setColour (db == 0 ? accent.withAlpha (0.40f) : grid());
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (dim);
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (8.f, y - 9.f, 46.f, 18.f).toNearestInt(),
                        juce::Justification::centredRight);
        }
        for (float base : { 10.f, 100.f, 1000.f, 10000.f })
            for (int m = 1; m <= 9; ++m)
            {
                const float f = base * (float) m;
                if (f < kMinF || f > kMaxF) continue;
                const float x = xForFreq (f);
                g.setColour (accent.withAlpha (m == 1 || m == 5 ? 0.20f : (m == 2 ? 0.14f : 0.07f)));
                g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            }
        static const float fl[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        g.setColour (dim);
        for (float f : fl)
            g.drawText (f >= 1000.f ? juce::String (f / 1000.f, 0) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (xForFreq (f) - 24.f, r.getBottom() + 7.f, 48.f, 18.f).toNearestInt(), juce::Justification::centred);

        const int soloMode = proc.getEqSoloMode (slot);
        const int steps = juce::jmax (2, (int) r.getWidth() / 2);

        // ---- solo / audition region
        if (soloMode != 0)
            paintSolo (g, r, steps, soloMode);

        // ---- total response
        juce::Path curve, fill;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) steps;
            const float y = yForDb (juce::jlimit (-kRange, kRange, (float) totalDb (freqForX (x))));
            if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, yForDb (0.f)); fill.lineTo (x, y); }
            else        { curve.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (r.getRight(), yForDb (0.f));
        fill.closeSubPath();

        g.saveState();
        g.reduceClipRegion (r.toNearestInt().expanded (0, 3));
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.34f), 0.f, yForDb (kRange * 0.5f),
                                                 accent2.withAlpha (0.03f), 0.f, yForDb (0.f), false));
        g.fillPath (fill);
        g.saveState();                                              // fine diagonal hatch inside the filled area
        g.reduceClipRegion (fill, juce::AffineTransform());
        g.setColour (accent.withAlpha (0.13f));
        for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 8.f)
            g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 1.f);
        g.restoreState();

        // selected band on its own
        {
            juce::Path one;
            for (int i = 0; i <= steps; ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / (float) steps;
                const float y = yForDb (juce::jlimit (-kRange, kRange, (float) bandDb (selected, freqForX (x))));
                if (i == 0) one.startNewSubPath (x, y); else one.lineTo (x, y);
            }
            g.setColour (hot.withAlpha (0.45f));
            g.strokePath (one, juce::PathStrokeType (1.4f));
        }

        glowStroke (g, curve, accent, 2.4f);
        g.restoreState();

        // ---- handles: numbered discs
        for (int b = 0; b < kEqBands; ++b)
        {
            const auto c = handlePos (b);
            const bool sel = b == selected;
            const bool soloed = soloMode == 1 && proc.getEqSoloBand (slot) == b;
            const float rad = sel ? 15.f : 13.f;
            const float dyn = proc.getRealParam (slot, b * 4 + 3);
            if (dyn > 0.f)
            {
                g.setColour (accent.withAlpha (0.20f + 0.5f * dyn / 100.f));
                g.drawEllipse (c.x - rad - 7.f, c.y - rad - 7.f, (rad + 7.f) * 2.f, (rad + 7.f) * 2.f, 1.8f);
            }
            g.setColour (accent.withAlpha (sel ? 0.30f : 0.14f));
            g.fillEllipse (c.x - rad - 5.f, c.y - rad - 5.f, (rad + 5.f) * 2.f, (rad + 5.f) * 2.f);
            g.setGradientFill (juce::ColourGradient (sel ? hot : bandColour (b).brighter (0.25f), c.x - rad * 0.3f, c.y - rad * 0.4f,
                                                     sel ? accent : bandColour (b).darker (0.25f), c.x + rad * 0.6f, c.y + rad * 0.8f, true));
            g.fillEllipse (c.x - rad, c.y - rad, rad * 2.f, rad * 2.f);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawEllipse (c.x - rad, c.y - rad, rad * 2.f, rad * 2.f, 1.3f);
            if (soloed)
            {
                g.setColour (hot);
                g.drawEllipse (c.x - rad - 4.f, c.y - rad - 4.f, (rad + 4.f) * 2.f, (rad + 4.f) * 2.f, 2.2f);
            }
            g.setColour (bg0);
            g.setFont (font (17.f, true));
            g.drawText (juce::String (b + 1), juce::Rectangle<float> (c.x - rad, c.y - rad, rad * 2.f, rad * 2.f).toNearestInt(),
                        juce::Justification::centred);
            if (soloed)
            {
                const auto tag = juce::Rectangle<float> (c.x - 11.f, c.y - rad - 30.f, 22.f, 20.f);
                g.setColour (hot);
                g.fillRoundedRectangle (tag, 5.f);
                g.setColour (bg0);
                g.setFont (font (15.f, true));
                g.drawText ("S", tag.toNearestInt(), juce::Justification::centred);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = hitTest (e.position);

        if (dragging >= 0 && e.mods.isCommandDown())                 // Ctrl / Cmd + click: solo this band
        {
            const int b = dragging;
            dragging = -1;
            selected = b;
            if (onBandSelected) onBandSelected (b);
            const bool already = proc.getEqSoloMode (slot) == 1 && proc.getEqSoloBand (slot) == b;
            proc.setEqSolo (slot, already ? 0 : 1, b);
            if (onSoloChanged) onSoloChanged();
            repaint();
            return;
        }

        if (dragging < 0)
        {
            if (e.mods.isShiftDown() && plot().contains (e.position))     // Shift + press: audition any frequency
            {
                auditioning = true;
                previousMode = proc.getEqSoloMode (slot);
                previousBand = proc.getEqSoloBand (slot);
                updateAudition (e.position.x);
                if (onSoloChanged) onSoloChanged();
            }
            return;
        }

        selected = dragging;
        if (onBandSelected) onBandSelected (selected);
        for (int k : { 0, 1 }) param (dragging, k)->beginChangeGesture();
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (auditioning) { updateAudition (e.position.x); return; }
        if (dragging < 0) return;
        const auto r = plot();
        const float f = freqForX (juce::jlimit (r.getX(), r.getRight(), e.position.x));
        const float db = dbForY (juce::jlimit (r.getY(), r.getBottom(), e.position.y));
        setReal (dragging, 0, f);
        setReal (dragging, 1, juce::jlimit (-18.f, 18.f, db));
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (auditioning)
        {
            auditioning = false;
            proc.setEqSolo (slot, previousMode == 1 ? 1 : 0, previousMode == 1 ? previousBand : selected);
            if (onSoloChanged) onSoloChanged();
            repaint();
            return;
        }
        if (dragging < 0) return;
        for (int k : { 0, 1 }) param (dragging, k)->endChangeGesture();
        dragging = -1;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int b = hitTest (e.position);
        if (b < 0) return;
        auto* p = param (b, 1);
        p->beginChangeGesture();
        setReal (b, 1, 0.f);
        p->endChangeGesture();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (auditioning)                                                    // narrower / wider slice while auditioning
        {
            auditionQ = juce::jlimit (0.5f, 18.f, auditionQ * std::exp (w.deltaY * 1.2f));
            updateAudition (e.position.x);
            return;
        }
        int b = hitTest (e.position);
        if (b < 0) b = selected;
        const float q = proc.getRealParam (slot, b * 4 + 2);
        auto* p = param (b, 2);
        p->beginChangeGesture();
        setReal (b, 2, q * std::exp (w.deltaY * 1.2f));
        p->endChangeGesture();
        repaint();
    }

private:
    static constexpr float kMinF = 20.f, kMaxF = 20000.f, kRange = 24.f;

    void timerCallback() override { repaint(); }

    juce::RangedAudioParameter* param (int band, int k) const { return slotParamPtr (proc, slot, band * 4 + k); }

    void setReal (int band, int k, float real)
    {
        const auto& s = specsFor (kDynEQ)[(size_t) (band * 4 + k)];
        param (band, k)->setValueNotifyingHost (toNorm (s, juce::jlimit (s.minV, s.maxV, real)));
    }

    void updateAudition (float x)
    {
        const auto r = plot();
        auditionFreq = freqForX (juce::jlimit (r.getX(), r.getRight(), x));
        proc.setEqSolo (slot, 2, selected, auditionFreq, auditionQ);
        repaint();
    }

    // The filter that is currently being listened to, drawn as a shaded region.
    void paintSolo (juce::Graphics& g, juce::Rectangle<float> r, int steps, int mode) const
    {
        using namespace theme;
        int kind = 2;
        float f = 1000.f, q = 2.f;
        int colourBand = selected;
        if (mode == 2) { f = proc.getEqSoloFreq (slot); q = proc.getEqSoloQ (slot); }
        else
        {
            const int b = proc.getEqSoloBand (slot);
            colourBand = b;
            f = proc.getRealParam (slot, b * 4);
            q = proc.getRealParam (slot, b * 4 + 2);
            kind = b == 0 ? 0 : (b == kEqBands - 1 ? 1 : 2);
        }

        // everything that is NOT being heard gets dimmed
        g.setColour (bg0.withAlpha (0.50f));
        g.fillRect (r);

        juce::Path region;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) steps;
            const double db = DynEQFx::soloMagnitudeDb (kind, 48000.0, f, q, freqForX (x));
            const float y = r.getBottom() - r.getHeight() * juce::jlimit (0.f, 1.f, (float) (db + 30.0) / 30.f);
            if (i == 0) { region.startNewSubPath (x, r.getBottom()); region.lineTo (x, y); }
            else region.lineTo (x, y);
        }
        region.lineTo (r.getRight(), r.getBottom());
        region.closeSubPath();

        const auto col = mode == 2 ? hot : bandColour (colourBand);
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.34f), 0.f, r.getY(), col.withAlpha (0.06f), 0.f, r.getBottom(), false));
        g.fillPath (region);
        g.setColour (col.withAlpha (0.95f));
        g.strokePath (region, juce::PathStrokeType (1.5f));

        const auto label = (mode == 2 ? juce::String ("AUDITION ") : juce::String ("SOLO BAND " + juce::String (proc.getEqSoloBand (slot) + 1) + "  "))
                         + (f >= 1000.f ? juce::String (f / 1000.f, 2) + " kHz" : juce::String (f, 0) + " Hz");
        g.setColour (col);
        g.setFont (caps (16.f, true, 0.16f));
        g.drawText (label, r.toNearestInt().removeFromTop (28).reduced (12, 0), juce::Justification::centredRight);
    }

    juce::Rectangle<float> plot() const
    {
        return getLocalBounds().toFloat().withTrimmedLeft (66.f).withTrimmedBottom (38.f).withTrimmedTop (20.f).withTrimmedRight (22.f);
    }

    float xForFreq (float f) const
    {
        const auto r = plot();
        return r.getX() + r.getWidth() * std::log (f / kMinF) / std::log (kMaxF / kMinF);
    }
    float freqForX (float x) const
    {
        const auto r = plot();
        return kMinF * std::exp (std::log (kMaxF / kMinF) * (x - r.getX()) / r.getWidth());
    }
    float yForDb (float db) const
    {
        const auto r = plot();
        return r.getCentreY() - db / kRange * r.getHeight() * 0.5f;
    }
    float dbForY (float y) const
    {
        const auto r = plot();
        return (r.getCentreY() - y) / (r.getHeight() * 0.5f) * kRange;
    }

    double bandDb (int b, float atFreq) const
    {
        const double f = proc.getRealParam (slot, b * 4), g = proc.getRealParam (slot, b * 4 + 1), q = proc.getRealParam (slot, b * 4 + 2);
        return DynEQFx::bandMagnitudeDb (b, 48000.0, f, g, q, atFreq);
    }

    double totalDb (float atFreq) const
    {
        double s = 0.0;
        for (int b = 0; b < kEqBands; ++b) s += bandDb (b, atFreq);
        return s;
    }

    juce::Point<float> handlePos (int b) const
    {
        return { xForFreq (proc.getRealParam (slot, b * 4)), yForDb (juce::jlimit (-kRange, kRange, proc.getRealParam (slot, b * 4 + 1))) };
    }

    int hitTest (juce::Point<float> p) const
    {
        int best = -1;
        float bestD = 24.f;
        for (int b = 0; b < kEqBands; ++b)
        {
            const float d = handlePos (b).getDistanceFrom (p);
            if (d < bestD) { bestD = d; best = b; }
        }
        return best;
    }

    InsomniaProcessor& proc;
    int slot;
    int selected = 0;
    int dragging = -1;

    bool auditioning = false;
    int previousMode = 0, previousBand = 0;
    float auditionFreq = 1000.f, auditionQ = 3.f;
};

} // namespace ins
