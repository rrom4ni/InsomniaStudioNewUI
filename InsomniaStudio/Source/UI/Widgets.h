#pragma once
#include "Theme.h"
#include "PluginProcessor.h"

namespace ins
{
inline juce::RangedAudioParameter* slotParamPtr (InsomniaProcessor& p, int slot, int k)
{
    return p.apvts.getParameter (InsomniaProcessor::paramId (slot, k));
}

// Label shown under a knob: the band prefix of the EQ ("B3 Freq") is dropped and a few
// abbreviations are spelled out. (The host-visible parameter names are not touched.)
inline juce::String knobLabel (const char* raw)
{
    juce::String n (raw);
    if (n.length() > 3 && n[0] == 'B' && juce::CharacterFunctions::isDigit (n[1]) && n[2] == ' ')
        n = n.substring (3);
    if (n == "Freq") return "Frequency";
    if (n == "Dyn")  return "Dynamics";
    return n;
}

// -----------------------------------------------------------------------------
//  Round knob with its name underneath and a small display for the value.
//  Double-click the knob to reset it, double-click the value to type a number.
// -----------------------------------------------------------------------------
class RackKnob : public juce::Component
{
public:
    RackKnob (juce::RangedAudioParameter& p, const juce::String& caption,
              std::function<juce::String (double)> textForValue,
              std::function<float (const juce::String&)> normalisedForText,
              double doubleClickValue, double zeroNormalised)
        : param (p), captionText (caption), toText (std::move (textForValue)), fromText (std::move (normalisedForText))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::degreesToRadians (225.f), juce::degreesToRadians (495.f), true);
        slider.setMouseDragSensitivity (220);
        if (zeroNormalised >= 0.0) slider.getProperties().set ("zero", zeroNormalised);
        addAndMakeVisible (slider);

        attachment = std::make_unique<juce::SliderParameterAttachment> (param, slider, nullptr);
        slider.setDoubleClickReturnValue (true, doubleClickValue);
        slider.onValueChange = [this] { refreshText(); };

        value.setJustificationType (juce::Justification::centred);
        value.setFont (theme::font (18.f, true));
        value.setEditable (false, true, false);
        value.onTextChange = [this]
        {
            param.beginChangeGesture();
            param.setValueNotifyingHost (fromText (value.getText()));
            param.endChangeGesture();
            refreshText();
        };
        addAndMakeVisible (value);
        lookAndFeelChanged();
        refreshText();
    }

    void lookAndFeelChanged() override
    {
        value.setColour (juce::Label::textColourId, theme::accent);
        value.setColour (juce::Label::textWhenEditingColourId, theme::hot);
        value.setColour (juce::Label::backgroundWhenEditingColourId, theme::screen);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::dim.brighter (0.15f));
        g.setFont (theme::caps (15.f, true, 0.18f));
        g.drawFittedText (captionText.toUpperCase(), captionArea, juce::Justification::centred, 1, 0.7f);
        theme::paintWell (g, valueArea.toFloat(), 4.f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        valueArea = r.removeFromBottom (28).reduced (juce::jmax (0, (r.getWidth() - 112) / 2), 0);
        value.setBounds (valueArea.reduced (2, 1));
        r.removeFromBottom (4);
        captionArea = r.removeFromBottom (22);
        const int d = juce::jmin (r.getWidth() - 4, r.getHeight(), maxKnob);
        slider.setBounds (r.withSizeKeepingCentre (d, d));
    }

    int maxKnob = 100;        // largest knob diameter

private:
    void refreshText()
    {
        if (! value.isBeingEdited())
            value.setText (toText (slider.getValue()), juce::dontSendNotification);
    }

    juce::RangedAudioParameter& param;
    juce::String captionText;
    std::function<juce::String (double)> toText;
    std::function<float (const juce::String&)> fromText;
    juce::Slider slider;
    juce::Label value;
    juce::Rectangle<int> captionArea, valueArea;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

// Knob for one generic slot parameter (its range and text come from the parameter table).
class ParamKnob : public RackKnob
{
public:
    ParamKnob (InsomniaProcessor& proc, int slot, int k)
        : RackKnob (*slotParamPtr (proc, slot, k),
                    knobLabel (specsFor (proc.getSlotType (slot))[(size_t) k].name),
                    [p = slotParamPtr (proc, slot, k)] (double v) { return p->getText ((float) v, 0); },
                    [p = slotParamPtr (proc, slot, k)] (const juce::String& t) { return p->getValueForText (t); },
                    (double) defaultNorm (proc.getSlotType (slot), k),
                    zeroFor (specsFor (proc.getSlotType (slot))[(size_t) k]))
    {}

private:
    static double zeroFor (const ParamSpec& s) { return (s.minV < 0.f && s.maxV > 0.f) ? (double) toNorm (s, 0.f) : -1.0; }
};

// Knob for the plug-in's input / output gain (real dB range).
class GainKnob : public RackKnob
{
public:
    GainKnob (InsomniaProcessor& proc, const char* paramId, const juce::String& caption)
        : RackKnob (*proc.apvts.getParameter (paramId), caption,
                    [] (double v) { return juce::String (v, 1) + " dB"; },
                    [p = proc.apvts.getParameter (paramId)] (const juce::String& t)
                    { return p->convertTo0to1 (juce::jlimit (-24.f, 24.f, t.getFloatValue())); },
                    0.0, 0.5)
    {}
};

// -----------------------------------------------------------------------------
class ParamChoice : public juce::Component
{
public:
    ParamChoice (InsomniaProcessor& proc, int slot, int k)
    {
        param = slotParamPtr (proc, slot, k);
        spec = specsFor (proc.getSlotType (slot))[(size_t) k];
        captionText = knobLabel (spec.name);

        auto items = juce::StringArray::fromTokens (spec.choices, "|", "");
        for (int i = 0; i < items.size(); ++i) box.addItem (items[i], i + 1);
        addAndMakeVisible (box);

        attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            box.setSelectedId ((int) std::lround (v * spec.maxV) + 1, juce::dontSendNotification);
        }, nullptr);
        attachment->sendInitialUpdate();

        box.onChange = [this]
        {
            attachment->setValueAsCompleteGesture (toNorm (spec, (float) (box.getSelectedId() - 1)));
        };
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::dim.brighter (0.15f));
        g.setFont (theme::caps (15.f, true, 0.18f));
        g.drawFittedText (captionText.toUpperCase(), captionArea, juce::Justification::centred, 1, 0.7f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        captionArea = r.removeFromBottom (22);
        r.removeFromBottom (4);
        box.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 10, 132), 36));
    }

private:
    juce::RangedAudioParameter* param = nullptr;
    ParamSpec spec {};
    juce::String captionText;
    juce::Rectangle<int> captionArea;
    juce::ComboBox box;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// -----------------------------------------------------------------------------
class ParamToggle : public juce::Component
{
public:
    ParamToggle (InsomniaProcessor& proc, int slot, int k)
    {
        param = slotParamPtr (proc, slot, k);
        spec = specsFor (proc.getSlotType (slot))[(size_t) k];
        captionText = knobLabel (spec.name);

        button.setButtonText ("Off");
        button.setClickingTogglesState (true);
        button.getProperties().set ("led", true);
        addAndMakeVisible (button);

        attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            const bool on = v >= 0.5f;
            button.setToggleState (on, juce::dontSendNotification);
            button.setButtonText (on ? "On" : "Off");
        }, nullptr);
        attachment->sendInitialUpdate();

        button.onClick = [this]
        {
            attachment->setValueAsCompleteGesture (button.getToggleState() ? 1.f : 0.f);
            button.setButtonText (button.getToggleState() ? "On" : "Off");
        };
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::dim.brighter (0.15f));
        g.setFont (theme::caps (15.f, true, 0.18f));
        g.drawFittedText (captionText.toUpperCase(), captionArea, juce::Justification::centred, 1, 0.7f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        captionArea = r.removeFromBottom (22);
        r.removeFromBottom (4);
        button.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 12, 104), 36));
    }

private:
    juce::RangedAudioParameter* param = nullptr;
    ParamSpec spec {};
    juce::String captionText;
    juce::Rectangle<int> captionArea;
    juce::TextButton button;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// -----------------------------------------------------------------------------
//  Round glowing power lamp (the on/off light of a module).
// -----------------------------------------------------------------------------
class PowerDot : public juce::Button
{
public:
    PowerDot() : juce::Button ("power") { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void paintButton (juce::Graphics& g, bool hover, bool) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float rad = juce::jmax (4.f, juce::jmin ((float) getWidth(), (float) getHeight()) * 0.5f - 5.f);
        theme::drawLed (g, c, rad, getToggleState(), hover);
    }
};

// -----------------------------------------------------------------------------
//  Vertical LED level meter (IN / OUT).  Shows the level and a held peak, and keeps
//  the held peak so the number under it can be read.
// -----------------------------------------------------------------------------
class LevelMeter : public juce::Component
{
public:
    void setLevel (float linear)
    {
        const float db = linear > 1.0e-5f ? gainToDb (linear) : -90.f;
        if (db > shown) shown = db;
        else            shown = shown - 3.2f > db ? shown - 3.2f : db;      // decay ~ 3 dB per frame

        if (db >= peak) { peak = db; hold = 45; }                           // ~1.5 s at 30 fps
        else if (--hold < 0) peak = juce::jmax (-90.f, peak - 1.0f);
        repaint();
    }

    juce::String getPeakText() const
    {
        return peak > -89.f ? juce::String (peak, 1) : juce::String ("-inf");
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds().toFloat();
        paintWell (g, r, 4.f);

        const auto in = r.reduced (4.f);
        constexpr int segs = 26;
        const float gap = 2.f;
        const float h = (in.getHeight() - gap * (segs - 1)) / segs;
        auto segDb = [] (int i) { return -60.f + 60.f * (float) (i + 1) / (float) segs; };
        int peakSeg = -1;
        for (int i = 0; i < segs; ++i) if (peak >= segDb (i) - 60.f / segs * 0.5f) peakSeg = i;

        for (int i = 0; i < segs; ++i)
        {
            const auto seg = juce::Rectangle<float> (in.getX(), in.getBottom() - (h + gap) * (float) (i + 1) + gap, in.getWidth(), h);
            const bool lit = shown >= segDb (i) - 60.f / segs * 0.5f;
            juce::Colour c = i >= segs - 3 ? hot : accent2.interpolatedWith (accent, (float) i / (float) segs);
            if (lit)
            {
                g.setColour (c.withAlpha (0.25f));
                g.fillRoundedRectangle (seg.expanded (1.5f, 1.f), 2.f);
                g.setColour (c);
            }
            else if (i == peakSeg) g.setColour (c.withAlpha (0.85f));
            else                   g.setColour (accent.withAlpha (0.07f));
            g.fillRoundedRectangle (seg, 1.5f);
        }
    }

private:
    float shown = -90.f, peak = -90.f;
    int hold = 0;
};

// Vertical gain-reduction meter (compressor / de-esser / gate / limiter): segments fill downwards.
class GrMeter : public juce::Component
{
public:
    void setReduction (float db)           // db <= 0
    {
        const float target = juce::jlimit (0.f, 24.f, -db);
        shown = target > shown ? target : shown * 0.82f + target * 0.18f;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat();
        g.setColour (dim.brighter (0.15f));
        g.setFont (caps (15.f, true, 0.18f));
        g.drawText ("GR", r.removeFromTop (22.f).toNearestInt(), juce::Justification::centred);

        auto readout = r.removeFromBottom (24.f);
        auto scale = r.removeFromLeft (28.f);
        auto bar = r;
        paintWell (g, bar, 4.f);

        const auto in = bar.reduced (4.f);
        constexpr int segs = 20;
        const float gap = 2.f;
        const float h = (in.getHeight() - gap * (segs - 1)) / segs;
        for (int i = 0; i < segs; ++i)                      // i = 0 is the top segment (0 dB)
        {
            const auto seg = juce::Rectangle<float> (in.getX(), in.getY() + (h + gap) * (float) i, in.getWidth(), h);
            const bool lit = shown >= 24.f * (float) (i + 1) / (float) segs - 0.6f;
            if (lit)
            {
                const auto c = accent2.interpolatedWith (hot, (float) i / (float) segs);
                g.setColour (c.withAlpha (0.25f));
                g.fillRoundedRectangle (seg.expanded (1.5f, 1.f), 2.f);
                g.setColour (c);
            }
            else g.setColour (accent.withAlpha (0.07f));
            g.fillRoundedRectangle (seg, 1.5f);
        }

        g.setColour (dim);
        g.setFont (font (14.f, true));
        for (int db = 0; db <= 24; db += 6)
            g.drawText (db == 0 ? "0" : "-" + juce::String (db),
                        juce::Rectangle<float> (scale.getX(), in.getY() + in.getHeight() * (float) db / 24.f - 8.f, scale.getWidth() - 4.f, 16.f).toNearestInt(),
                        juce::Justification::centredRight);
        g.setColour (accent);
        g.setFont (font (17.f, true));
        g.drawText (juce::String (-shown, 1), readout.toNearestInt(), juce::Justification::centred);
    }

private:
    float shown = 0.f;
};

} // namespace ins
