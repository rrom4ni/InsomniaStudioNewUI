#pragma once
#include "Theme.h"
#include "PluginProcessor.h"
#include "Widgets.h"

namespace ins
{
inline juce::String versionText()
{
#ifdef JucePlugin_VersionString
    return juce::String ("v") + JucePlugin_VersionString;
#else
    return "v1.2.0";
#endif
}

// Short names that fit on the chain buttons.
inline const char* chainAbbrev (int type)
{
    static const char* names[] = { "+", "EQ", "COMP", "DEES", "REVB", "FLNG", "CONV", "DLY", "GATE", "CHOR", "LIM" };
    return names[juce::jlimit (0, kNumTypes - 1, type)];
}

// -----------------------------------------------------------------------------
//  The signal chain as a row of ten buttons in the header (signal flows left to right).
//    button      : select the slot (double-click or right-click: change / clear the effect)
//    < and >     : move the effect one place earlier / later in the chain
//    lamp        : effect on / off
// -----------------------------------------------------------------------------
class ChainPanel : public juce::Component
{
public:
    explicit ChainPanel (InsomniaProcessor& p) : proc (p) { refresh(); }

    std::function<void (int)> onSelect;
    std::function<void()> onTypeChanged;

    static constexpr int kCellW = 54, kGap = 5, kMargin = 40, kBtnH = 30;
    static int idealWidth() { return kMargin * 2 + kNumSlots * kCellW + (kNumSlots - 1) * kGap; }

    void setSelected (int s) { if (s != selected) { selected = s; repaint(); } }
    int getSelected() const { return selected; }

    void refresh()
    {
        int sig = 0;
        for (int s = 0; s < kNumSlots; ++s)
            sig = sig * 31 + proc.getSlotType (s) * 2 + (proc.isSlotOn (s) ? 1 : 0);
        if (sig != lastSignature) { lastSignature = sig; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;

        // signal-flow arrows at both ends
        auto arrows = [&] (float x)
        {
            for (int i = 0; i < 3; ++i)
            {
                juce::Path t;
                const float ax = x + (float) i * 9.f;
                t.addTriangle (ax, (float) kBtnH * 0.5f - 5.5f + 2.f, ax, (float) kBtnH * 0.5f + 5.5f + 2.f, ax + 7.f, (float) kBtnH * 0.5f + 2.f);
                g.setColour (accent.withAlpha (0.35f + 0.2f * (float) i));
                g.fillPath (t);
            }
        };
        arrows (4.f);
        arrows ((float) getWidth() - 31.f);

        for (int s = 0; s < kNumSlots; ++s)
        {
            const auto c = cell (s);
            const int type = proc.getSlotType (s);
            const bool on = proc.isSlotOn (s) && type != kEmpty;
            const bool sel = s == selected;
            const bool hov = hoverSlot == s;

            // --- button
            auto b = juce::Rectangle<float> ((float) c.getX(), 2.f, (float) kCellW, (float) kBtnH).reduced (0.5f);
            if (sel)
            {
                g.setColour (accent.withAlpha (0.14f));
                g.fillRoundedRectangle (b.expanded (3.f), 8.f);
                g.setGradientFill (juce::ColourGradient (accentDeep.brighter (0.15f), b.getX(), b.getY(), accentDeep.darker (0.4f), b.getX(), b.getBottom(), false));
            }
            else
                g.setGradientFill (juce::ColourGradient (screen.brighter (hov && hoverZone == 1 ? 0.3f : 0.08f), b.getX(), b.getY(), screen.darker (0.25f), b.getX(), b.getBottom(), false));
            g.fillRoundedRectangle (b, 5.f);

            if (type == kEmpty)
            {
                juce::Path outline;
                outline.addRoundedRectangle (b, 5.f);
                juce::Path dashed;
                const float dashes[] = { 4.f, 3.5f };
                juce::PathStrokeType (1.1f).createDashedStroke (dashed, outline, dashes, 2);
                g.setColour (dim.withAlpha (hov && hoverZone == 1 ? 0.9f : 0.5f));
                g.fillPath (dashed);
            }
            else
            {
                g.setColour (sel ? accent : (on ? accent.withAlpha (0.7f) : line.withAlpha (0.8f)));
                g.drawRoundedRectangle (b, 5.f, sel ? 1.6f : 1.2f);
            }

            g.setColour (sel ? hot : (on ? accent : dim.withAlpha (type == kEmpty ? 0.7f : 1.f)));
            g.setFont (caps (type == kEmpty ? 20.f : 15.f, true, type == kEmpty ? 0.f : 0.10f));
            g.drawText (chainAbbrev (type), b.toNearestInt(), juce::Justification::centred);

            // --- < lamp >
            const float my = (float) (kBtnH + 18);
            auto tri = [&] (float cx, bool left, bool enabled, bool hovered)
            {
                juce::Path t;
                if (left) t.addTriangle (cx + 3.5f, my - 5.f, cx + 3.5f, my + 5.f, cx - 3.5f, my);
                else      t.addTriangle (cx - 3.5f, my - 5.f, cx - 3.5f, my + 5.f, cx + 3.5f, my);
                g.setColour ((hovered && enabled ? hot : dim).withAlpha (enabled ? 0.95f : 0.22f));
                g.fillPath (t);
            };
            tri ((float) c.getX() + 9.f, true, s > 0, hov && hoverZone == 2);
            tri ((float) c.getRight() - 9.f, false, s < kNumSlots - 1, hov && hoverZone == 4);
            if (type != kEmpty)
                drawLed (g, { (float) c.getCentreX(), my }, 3.4f, on, hov && hoverZone == 3);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { hoverSlot = -1; hoverZone = 0; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        int zone = 0;
        const int s = hit (e.getPosition(), zone);
        if (s < 0) return;

        if (e.mods.isPopupMenu()) { select (s); showTypeMenu (s); return; }

        switch (zone)
        {
            case 1: select (s); break;
            case 2: if (s > 0) move (s, s - 1); break;
            case 4: if (s < kNumSlots - 1) move (s, s + 1); break;
            case 3:
                if (proc.getSlotType (s) != kEmpty)
                {
                    auto* p = proc.apvts.getParameter (InsomniaProcessor::onId (s));
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (proc.isSlotOn (s) ? 0.f : 1.f);
                    p->endChangeGesture();
                    repaint();
                }
                break;
            default: break;
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        int zone = 0;
        const int s = hit (e.getPosition(), zone);
        if (s >= 0 && zone == 1) showTypeMenu (s);
    }

    void showTypeMenu (int slot)
    {
        juce::PopupMenu m;
        const int cur = proc.getSlotType (slot);
        m.addSectionHeader ("Slot " + juce::String (slot + 1));
        for (int t : displayOrder())
            m.addItem (100 + t, juce::String (fxName (t)), true, t == cur);
        if (cur != kEmpty)
        {
            m.addSeparator();
            m.addItem (1, "Clear slot");
        }
        m.showMenuAsync (juce::PopupMenu::Options().withParentComponent (getTopLevelComponent()), [this, slot] (int result)
        {
            if (result == 0) return;
            const int t = result == 1 ? (int) kEmpty : result - 100;
            if (t != proc.getSlotType (slot)) proc.setSlotType (slot, t);
            refresh();
            if (onTypeChanged) onTypeChanged();
        });
    }

private:
    juce::Rectangle<int> cell (int s) const { return { kMargin + s * (kCellW + kGap), 0, kCellW, getHeight() }; }

    // slot under a point (-1: none) and which part of its cell: 1 button, 2 move left, 3 lamp, 4 move right
    int hit (juce::Point<int> p, int& zone) const
    {
        zone = 0;
        for (int s = 0; s < kNumSlots; ++s)
        {
            const auto c = cell (s);
            if (p.x < c.getX() - 2 || p.x >= c.getRight() + 2) continue;
            if (p.y < kBtnH + 5) zone = 1;
            else
            {
                const int lx = p.x - c.getX();
                zone = lx < kCellW / 3 ? 2 : (lx < kCellW * 2 / 3 ? 3 : 4);
            }
            return s;
        }
        return -1;
    }

    void setHover (juce::Point<int> p)
    {
        int zone = 0;
        const int s = hit (p, zone);
        if (s != hoverSlot || zone != hoverZone) { hoverSlot = s; hoverZone = zone; repaint(); }
    }

    void select (int s)
    {
        setSelected (s);
        if (onSelect) onSelect (s);
    }

    void move (int from, int to)
    {
        proc.moveSlot (from, to);
        setSelected (to);
        lastSignature = -1;
        refresh();
        if (onSelect) onSelect (to);
        if (onTypeChanged) onTypeChanged();
    }

    InsomniaProcessor& proc;
    int selected = 0, hoverSlot = -1, hoverZone = 0, lastSignature = -1;
};

} // namespace ins
