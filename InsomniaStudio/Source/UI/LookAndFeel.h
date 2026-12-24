#pragma once
#include "Theme.h"

namespace ins
{
// Draws every standard control (knobs, buttons, combo boxes, menus ...) in the "rack" style.
// Colours are read from the current palette, so applyPalette() is all that is needed
// after the colour scheme changed.
//
// Button properties:  "pill" (fully rounded)   "tab" (flat, header tabs)   "led" (lamp on the left)
class InsomniaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    InsomniaLookAndFeel() { theme::loadSettings(); applyPalette(); }

    void applyPalette()
    {
        using namespace theme;
        setColour (juce::ResizableWindow::backgroundColourId, bg0);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Label::outlineWhenEditingColourId, accent);
        setColour (juce::TextEditor::backgroundColourId, screen);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, line.withAlpha (0.8f));
        setColour (juce::TextEditor::focusedOutlineColourId, accent);
        setColour (juce::TextEditor::highlightColourId, accentDeep);
        setColour (juce::TextEditor::highlightedTextColourId, hot);
        setColour (juce::CaretComponent::caretColourId, accent);
        setColour (juce::ComboBox::backgroundColourId, screen);
        setColour (juce::ComboBox::textColourId, accent);
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::ComboBox::arrowColourId, accent);
        setColour (juce::PopupMenu::backgroundColourId, panel.darker (0.35f));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, dim);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDeep);
        setColour (juce::PopupMenu::highlightedTextColourId, hot);
        setColour (juce::AlertWindow::backgroundColourId, panel.darker (0.2f));
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, line);
        setColour (juce::TextButton::buttonColourId, panel2);
        setColour (juce::TextButton::buttonOnColourId, accentDeep);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, hot);
        setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::ScrollBar::thumbColourId, accent2.withAlpha (0.6f));
        setColour (juce::TooltipWindow::backgroundColourId, panel.darker (0.3f));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, line);
    }

    // ------------------------------------------------------------------ knobs
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using namespace theme;
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float d = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 2.f;
        const auto c = bounds.getCentre();
        const float R = d * 0.5f;
        const float sc = juce::jlimit (0.55f, 1.3f, d / 92.f);
        const float arcW = juce::jmax (3.f, d * 0.058f);
        const float arcR = R - arcW * 0.5f - 1.f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const float zero = (float) (double) s.getProperties().getWithDefault ("zero", -1.0);
        const bool active = s.isEnabled();

        // groove
        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.f, startAngle, endAngle, true);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.strokePath (track, juce::PathStrokeType (arcW + 2.5f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (screen.brighter (0.15f));
        g.strokePath (track, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // glowing value arc
        const float from = zero >= 0.f ? startAngle + zero * (endAngle - startAngle) : startAngle;
        if (active && std::abs (angle - from) > 0.002f)
        {
            juce::Path val;
            val.addCentredArc (c.x, c.y, arcR, arcR, 0.f, from, angle, true);
            g.setColour (accent.withAlpha (0.10f));
            g.strokePath (val, juce::PathStrokeType (arcW + 9.f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent.withAlpha (0.20f));
            g.strokePath (val, juce::PathStrokeType (arcW + 4.5f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent);
            g.strokePath (val, juce::PathStrokeType (arcW * 0.85f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (hot.withAlpha (0.55f));
            g.strokePath (val, juce::PathStrokeType (arcW * 0.28f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // knob body: glossy black cap
        const float bodyR = R - arcW - 5.f * sc;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (c.x - bodyR - 2.f, c.y - bodyR + 1.5f, (bodyR + 2.f) * 2.f, (bodyR + 2.f) * 2.f);

        const auto hi = juce::Colour::greyLevel (0.24f).interpolatedWith (metalHi, 0.30f);
        g.setGradientFill (juce::ColourGradient (hi, c.x - bodyR * 0.30f, c.y - bodyR * 0.45f,
                                                 juce::Colour::greyLevel (0.025f), c.x + bodyR * 0.55f, c.y + bodyR * 0.95f, true));
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.f, bodyR * 2.f);

        if (bodyR > 22.f)                                         // knurled rim on the larger knobs
        {
            juce::Path ticks;
            for (int i = 0; i < 56; ++i)
            {
                const float a = (float) i / 56.f * juce::MathConstants<float>::twoPi;
                ticks.startNewSubPath (c.x + std::sin (a) * bodyR * 0.90f, c.y - std::cos (a) * bodyR * 0.90f);
                ticks.lineTo (c.x + std::sin (a) * bodyR * 0.985f, c.y - std::cos (a) * bodyR * 0.985f);
            }
            g.setColour (juce::Colours::white.withAlpha (0.09f));
            g.strokePath (ticks, juce::PathStrokeType (1.f));
        }

        g.saveState();
        juce::Path bodyClip;
        bodyClip.addEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.f, bodyR * 2.f);
        g.reduceClipRegion (bodyClip);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f), c.x, c.y - bodyR,
                                                 juce::Colours::white.withAlpha (0.f), c.x, c.y - bodyR * 0.05f, false));
        g.fillEllipse (c.x - bodyR * 0.86f, c.y - bodyR * 0.98f, bodyR * 1.72f, bodyR * 1.2f);        // gloss
        g.restoreState();

        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.30f), c.x, c.y - bodyR,
                                                 juce::Colours::white.withAlpha (0.02f), c.x, c.y + bodyR, false));
        g.drawEllipse (c.x - bodyR + 0.6f, c.y - bodyR + 0.6f, bodyR * 2.f - 1.2f, bodyR * 2.f - 1.2f, 1.2f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.f, bodyR * 2.f, 1.2f);

        // pointer: a small lamp near the rim
        const float pr = juce::jmax (2.2f, bodyR * 0.085f);
        const juce::Point<float> pp (c.x + std::sin (angle) * bodyR * 0.70f, c.y - std::cos (angle) * bodyR * 0.70f);
        if (active)
        {
            g.setColour (accent.withAlpha (0.28f));
            g.fillEllipse (pp.x - pr * 2.2f, pp.y - pr * 2.2f, pr * 4.4f, pr * 4.4f);
        }
        g.setColour ((active ? hot : dim).withAlpha (active ? 1.f : 0.5f));
        g.fillEllipse (pp.x - pr, pp.y - pr, pr * 2.f, pr * 2.f);
    }

    // ---------------------------------------------------------------- buttons
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down) override
    {
        using namespace theme;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const bool tab = (bool) b.getProperties()["tab"];
        const bool led = (bool) b.getProperties()["led"];
        const bool pill = led || (bool) b.getProperties()["pill"];
        const float corner = pill ? juce::jmin (r.getHeight() * 0.5f, 14.f) : 4.f;
        const bool enabled = b.isEnabled();

        if (on && ! tab)                                           // glow around lit buttons
        {
            g.setColour (accent.withAlpha (0.13f));
            g.fillRoundedRectangle (r.expanded (2.5f), corner + 2.5f);
        }

        juce::Colour top = tab ? screen.brighter (0.05f) : panelHi.interpolatedWith (panel2, 0.35f);
        juce::Colour bottom = tab ? screen.darker (0.2f) : panel.brighter (0.05f);
        if (on) { top = accentDeep.interpolatedWith (screen, 0.45f); bottom = screen.interpolatedWith (accentDeep, 0.25f); }
        if (hover && enabled) { top = top.brighter (0.12f); bottom = bottom.brighter (0.08f); }
        if (down) { top = top.darker (0.25f); bottom = bottom.darker (0.25f); }
        if (! enabled) { top = top.withMultipliedAlpha (0.5f); bottom = bottom.withMultipliedAlpha (0.5f); }

        g.setGradientFill (juce::ColourGradient (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);

        if (! tab)
        {
            g.setColour (juce::Colours::white.withAlpha (on ? 0.05f : 0.09f));
            g.drawRoundedRectangle (r.reduced (1.2f), juce::jmax (0.f, corner - 1.f), 1.f);
        }
        g.setColour ((on ? accent : (tab ? accent.withAlpha (hover ? 0.75f : 0.45f) : line)).withMultipliedAlpha (enabled ? 1.f : 0.4f));
        g.drawRoundedRectangle (r, corner, on ? 1.5f : 1.2f);

        if (led)
            drawLed (g, { r.getX() + r.getHeight() * 0.5f + 3.f, r.getCentreY() }, juce::jmax (3.f, r.getHeight() * 0.17f), on, hover);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const bool on = b.getToggleState();
        const bool led = (bool) b.getProperties()["led"];
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour ((on ? theme::hot : theme::text).withMultipliedAlpha (b.isEnabled() ? 1.f : 0.4f));
        auto area = b.getLocalBounds().reduced (6, 0);
        if (led) area = area.withTrimmedLeft ((int) (b.getHeight() * 0.55f));
        g.drawFittedText (b.getButtonText().toUpperCase(), area, juce::Justification::centred, 1, 0.7f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override
    {
        return theme::caps (juce::jmin (17.f, (float) h * 0.50f), true, 0.10f);
    }

    // --------------------------------------------------------------- combo box
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace theme;
        const auto r = juce::Rectangle<float> (0.f, 0.f, (float) w, (float) h);
        paintWell (g, r.reduced (0.5f), 4.f);
        if (box.hasKeyboardFocus (true))
        {
            g.setColour (accent.withAlpha (0.8f));
            g.drawRoundedRectangle (r.reduced (1.f), 4.f, 1.2f);
        }

        // two small triangles (up / down)
        const float cx = (float) w - 15.f, cy = (float) h * 0.5f;
        juce::Path arrows;
        arrows.addTriangle (cx - 4.5f, cy - 2.2f, cx + 4.5f, cy - 2.2f, cx, cy - 7.f);
        arrows.addTriangle (cx - 4.5f, cy + 2.2f, cx + 4.5f, cy + 2.2f, cx, cy + 7.f);
        g.setColour (accent.withAlpha (box.isEnabled() ? 1.f : 0.4f));
        g.fillPath (arrows);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return theme::font (17.f, true); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (10, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    juce::Font getPopupMenuFont() override { return theme::font (18.f); }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (theme::panel.darker (0.35f));
        g.setColour (theme::accent.withAlpha (0.35f));
        g.drawRect (0, 0, w, h, 1);
    }

    // --------------------------------------------------------------- scrollbar
    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override
    {
        juce::ignoreUnused (x, y);
        auto thumb = vertical ? juce::Rectangle<float> ((float) w * 0.5f - 3.f, (float) thumbStart, 6.f, (float) thumbSize)
                              : juce::Rectangle<float> ((float) thumbStart, (float) h * 0.5f - 3.f, (float) thumbSize, 6.f);
        g.setColour (theme::accent2.withAlpha (down ? 0.95f : over ? 0.8f : 0.55f));
        g.fillRoundedRectangle (thumb, 3.f);
    }

    int getDefaultScrollbarWidth() override { return 14; }

    // ------------------------------------------------------- window resize grip
    void drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging) override
    {
        g.setColour (theme::accent.withAlpha (dragging ? 0.95f : over ? 0.8f : 0.45f));
        for (int i = 0; i < 3; ++i)
        {
            const float o = 4.f + (float) i * 4.5f;
            g.drawLine ((float) w - o, (float) h - 2.f, (float) w - 2.f, (float) h - o, 1.2f);
        }
    }
};

} // namespace ins
