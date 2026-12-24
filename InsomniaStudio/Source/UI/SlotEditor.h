#pragma once
#include "Theme.h"
#include "PluginProcessor.h"
#include "Widgets.h"
#include "EqDisplay.h"
#include "FxVisual.h"

namespace ins
{
// Big button used on an empty slot to pick an effect.
class FxPickButton : public juce::Button
{
public:
    explicit FxPickButton (int fxType) : juce::Button (fxName (fxType)), type (fxType) {}

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (1.f);
        paintWell (g, r, 6.f);
        if (hover || down)
        {
            g.setColour (accent.withAlpha (down ? 0.18f : 0.10f));
            g.fillRoundedRectangle (r, 6.f);
        }
        g.setColour (hover ? accent : line.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.f, hover ? 1.6f : 1.1f);

        g.setColour (hover ? hot : accent);
        g.strokePath (fxIcon (type, r.withSizeKeepingCentre (54.f, 40.f).translated (0.f, -22.f)),
                      juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (hover ? hot : theme::text);
        g.setFont (caps (24.f, true, 0.12f));
        g.drawText (juce::String (fxName (type)).toUpperCase(), r.toNearestInt().removeFromBottom (50), juce::Justification::centred);
    }

private:
    int type;
};

// -----------------------------------------------------------------------------
//  The centre panel: title, effect picker, display and all controls of one slot.
// -----------------------------------------------------------------------------
class SlotEditor : public juce::Component
{
public:
    SlotEditor (InsomniaProcessor& p, int slotIndex) : proc (p), slot (slotIndex), type (p.getSlotType (slotIndex))
    {
        // effect selector (always available)
        typeBox.addItem (fxName (kEmpty), kEmpty + 1);
        for (int t : displayOrder()) typeBox.addItem (fxName (t), t + 1);
        typeBox.setSelectedId (type + 1, juce::dontSendNotification);
        typeBox.onChange = [this]
        {
            const int t = typeBox.getSelectedId() - 1;
            if (t != proc.getSlotType (slot)) proc.setSlotType (slot, t);
        };
        addAndMakeVisible (typeBox);

        if (type != kEmpty)
        {
            addAndMakeVisible (power);
            onAttachment = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (InsomniaProcessor::onId (slot)), power, nullptr);
        }

        switch (type)
        {
            case kEmpty:     buildEmpty(); break;
            case kDynEQ:     buildEq(); break;
            default:         buildGeneric(); break;
        }
    }

    ~SlotEditor() override { proc.clearAllSolos(); }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        g.setColour (type == kEmpty ? dim.brighter (0.2f) : text);
        g.setFont (caps (48.f, true, 0.10f));
        g.drawText (type == kEmpty ? juce::String ("EMPTY SLOT") : juce::String (fxName (type)).toUpperCase(),
                    type == kEmpty ? 0 : 64, 0, 620, 56, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (caps (14.f, true, 0.34f));
        g.drawText ("SLOT " + juce::String (slot + 1).paddedLeft ('0', 2), type == kEmpty ? 2 : 66, 52, 200, 18, juce::Justification::centredLeft);
        drawGroove (g, 0.f, 82.f, (float) getWidth(), 82.f);

        if (type == kEmpty)
        {
            g.setColour (dim);
            g.setFont (font (21.f));
            g.drawText ("Pick an effect for this slot", 0, 96, getWidth(), 30, juce::Justification::centredLeft);
        }

        if (type == kDynEQ)
        {
            g.setColour (dim.brighter (0.15f));
            g.setFont (caps (15.f, true, 0.30f));
            g.drawText ("BAND", 0, bandRowY, 60, 38, juce::Justification::centredLeft);
            if (soloHint.getWidth() > 60)
            {
                g.setColour (dim);
                g.setFont (font (16.f));
                g.drawFittedText ("Ctrl/Cmd+click a band, or hold Shift and drag on the graph, to hear just that part of the sound",
                                  soloHint, juce::Justification::centredRight, 2, 1.f);
            }
            if (bottomPanel.getWidth() > 0)
            {
                drawGroove (g, (float) dividerX, (float) bottomPanel.getY() + 6.f, (float) dividerX, (float) bottomPanel.getBottom() - 6.f);

                // SHAPE of the selected band (fixed: low shelf, bell, bell, high shelf)
                static const char* shapes[] = { "Low Shelf", "Bell", "Bell", "Bell", "Bell", "Bell", "High Shelf" };
                g.setColour (dim.brighter (0.15f));
                g.setFont (caps (15.f, true, 0.18f));
                g.drawText ("SHAPE", shapeBox.getX(), shapeBox.getBottom() - 22, shapeBox.getWidth(), 22, juce::Justification::centred);
                const auto box = juce::Rectangle<float> ((float) shapeBox.getX(), (float) shapeBox.getY() + 30.f, (float) shapeBox.getWidth(), 36.f);
                paintWell (g, box, 4.f);
                g.setColour (accent);
                g.setFont (font (19.f, true));
                g.drawText (shapes[juce::jlimit (0, kEqBands - 1, band)], box.toNearestInt(), juce::Justification::centred);
                g.setColour (dim.brighter (0.15f));
                g.setFont (caps (15.f, true, 0.18f));
                g.drawText ("BAND " + juce::String (band + 1), box.toNearestInt().translated (0, 44).withHeight (20), juce::Justification::centred);
            }
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (74);
        power.setBounds (0, 6, 48, 48);
        typeBox.setBounds (head.removeFromRight (196).withSizeKeepingCentre (196, 40));
        r.removeFromTop (16);

        if (type == kEmpty)
        {
            auto grid = r.withTrimmedTop (44);
            const int cols = 5, gap = 14;
            const int w = (grid.getWidth() - gap * (cols - 1)) / cols, h = 190;
            for (int i = 0; i < picks.size(); ++i)
                picks[i]->setBounds (grid.getX() + (i % cols) * (w + gap), grid.getY() + (i / cols) * (h + gap), w, h);
        }
        else if (type == kDynEQ)
        {
            auto bands = r.removeFromTop (44);
            bandRowY = bands.getY();
            bands.removeFromLeft (68);
            for (auto* b : bandButtons) { b->setBounds (bands.removeFromLeft (50).withSizeKeepingCentre (46, 36)); bands.removeFromLeft (6); }
            bands.removeFromLeft (18);
            soloButton.setBounds (bands.removeFromLeft (168).withSizeKeepingCentre (168, 36));
            bands.removeFromLeft (20);
            soloHint = bands;

            r.removeFromTop (6);
            bottomPanel = r.removeFromBottom (150);
            r.removeFromBottom (10);
            eqDisplay->setBounds (r);

            auto bp = bottomPanel;
            shapeBox = bp.removeFromLeft (150).reduced (6, 10);
            const int cell = juce::jmin (136, (bp.getWidth() - 30) / 8);
            const int total = cell * 8 + 24;
            bp = bp.withSizeKeepingCentre (total, bp.getHeight());
            for (auto* k : bandKnobs) k->setBounds (bp.removeFromLeft (cell));
            bp.removeFromLeft (12);
            dividerX = bp.getX() - 6;
            bp.removeFromLeft (12);
            for (auto* k : globalKnobs) k->setBounds (bp.removeFromLeft (cell));
        }
        else
        {
            const int n = controls.size();
            const int rows = n > 8 ? 2 : 1;
            const int perRow = juce::jmax (1, (n + rows - 1) / rows);
            const int cellH = 150, cellW = juce::jmin (170, r.getWidth() / perRow);
            auto ctrl = r.removeFromBottom (rows * cellH + (rows - 1) * 4);
            r.removeFromBottom (14);

            if (type == kConvolver)
            {
                auto strip = r.removeFromBottom (44);
                r.removeFromBottom (12);
                loadIR.setBounds (strip.removeFromLeft (190));
                strip.removeFromLeft (12);
                builtinIR.setBounds (strip.removeFromLeft (190));
            }

            if (visual != nullptr)
            {
                auto v = r;
                if (grMeter != nullptr) grMeter->setBounds (v.removeFromRight (96));
                if (grMeter != nullptr) v.removeFromRight (14);
                visual->setBounds (v);
            }

            for (int i = 0; i < n; ++i)
            {
                const int row = i / perRow, col = i % perRow;
                const int inRow = juce::jmin (perRow, n - row * perRow);
                const int x0 = ctrl.getX() + (ctrl.getWidth() - inRow * cellW) / 2;
                controls[i]->setBounds (x0 + col * cellW, ctrl.getY() + row * (cellH + 4), cellW, cellH);
            }
        }
    }

private:
    // ------------------------------------------------------------------ builders
    void buildEmpty()
    {
        for (int t : displayOrder())
        {
            auto* b = new FxPickButton (t);
            b->onClick = [this, t] { proc.setSlotType (slot, t); };
            picks.add (b);
            addAndMakeVisible (b);
        }
    }

    void buildEq()
    {
        using namespace idx::EQ;
        eqDisplay = std::make_unique<EqDisplay> (proc, slot);
        eqDisplay->onBandSelected = [this] (int b) { selectBand (b); };
        addAndMakeVisible (*eqDisplay);

        for (int b = 0; b < kEqBands; ++b)
        {
            auto* btn = new juce::TextButton (juce::String (b + 1));
            btn->setClickingTogglesState (false);
            btn->getProperties().set ("pill", true);
            btn->onClick = [this, b] { selectBand (b); };
            bandButtons.add (btn);
            addAndMakeVisible (btn);
        }

        for (int k : { Thr, Atk, Rel, Out })
        {
            auto* kn = new ParamKnob (proc, slot, k);
            globalKnobs.add (kn);
            addAndMakeVisible (kn);
        }

        soloButton.setButtonText ("Solo band");
        soloButton.setClickingTogglesState (true);
        soloButton.getProperties().set ("led", true);
        soloButton.setTooltip ("Listen to only the frequency region of the selected band");
        soloButton.onClick = [this] { eqDisplay->setBandSolo (soloButton.getToggleState()); };
        addAndMakeVisible (soloButton);
        eqDisplay->onSoloChanged = [this] { syncSoloButton(); };

        selectBand (0);
    }

    void syncSoloButton()
    {
        soloButton.setToggleState (proc.getEqSoloMode (slot) == 1, juce::dontSendNotification);
    }

    void selectBand (int b)
    {
        band = b;
        eqDisplay->setSelected (b);
        for (int i = 0; i < bandButtons.size(); ++i) bandButtons[i]->setToggleState (i == b, juce::dontSendNotification);

        bandKnobs.clear();
        syncSoloButton();
        for (int k = 0; k < 4; ++k)
        {
            auto* kn = new ParamKnob (proc, slot, b * 4 + k);
            bandKnobs.add (kn);
            addAndMakeVisible (kn);
        }
        resized();
        repaint();
    }

    void buildGeneric()
    {
        const auto& specs = specsFor (type);
        for (int k = 0; k < (int) specs.size(); ++k)
        {
            juce::Component* c = nullptr;
            switch (specs[(size_t) k].kind)
            {
                case Kind::Continuous: c = new ParamKnob (proc, slot, k); break;
                case Kind::Choice:     c = new ParamChoice (proc, slot, k); break;
                case Kind::Toggle:     c = new ParamToggle (proc, slot, k); break;
            }
            controls.add (c);
            addAndMakeVisible (c);
        }

        visual = std::make_unique<FxVisual> (proc, slot, type);
        addAndMakeVisible (*visual);

        if (type == kCompressor || type == kDeEsser || type == kNoiseGate || type == kLimiter)
        {
            grMeter = std::make_unique<GrMeter>();
            visual->grMeter = grMeter.get();
            addAndMakeVisible (*grMeter);
        }

        if (type == kConvolver)
        {
            loadIR.setButtonText ("Load IR file...");
            builtinIR.setButtonText ("Built-in hall");
            loadIR.onClick = [this] { chooseIR(); };
            builtinIR.onClick = [this] { proc.useDefaultIR (slot); visual->refreshIR(); };
            addAndMakeVisible (loadIR);
            addAndMakeVisible (builtinIR);
        }
    }

    void chooseIR()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose an impulse response (WAV, AIFF or FLAC)", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, alive = juce::Component::SafePointer<SlotEditor> (this)] (const juce::FileChooser& fc)
        {
            if (alive == nullptr) return;
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            const auto err = proc.loadIRFromFile (slot, f);
            if (err.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not load impulse response", err);
            else if (visual != nullptr)
                visual->refreshIR();
        });
    }

    InsomniaProcessor& proc;
    int slot, type;

    juce::ComboBox typeBox;
    PowerDot power;
    std::unique_ptr<juce::ButtonParameterAttachment> onAttachment;

    // empty slot
    juce::OwnedArray<FxPickButton> picks;

    // dynamic EQ
    std::unique_ptr<EqDisplay> eqDisplay;
    juce::OwnedArray<juce::TextButton> bandButtons;
    juce::OwnedArray<ParamKnob> bandKnobs, globalKnobs;
    juce::TextButton soloButton;
    juce::Rectangle<int> bottomPanel, shapeBox, soloHint;
    int band = 0, dividerX = 0, bandRowY = 0;

    // everything else
    juce::OwnedArray<juce::Component> controls;
    std::unique_ptr<FxVisual> visual;
    std::unique_ptr<GrMeter> grMeter;
    juce::TextButton loadIR, builtinIR;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace ins
