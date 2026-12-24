#include "PluginEditor.h"
#include "UI/Widgets.h"
#include "UI/ChainPanel.h"
#include "UI/SlotEditor.h"
#include "UI/PresetBrowser.h"
#include "UI/ImportPanel.h"

namespace ins
{
namespace
{
    using theme::kDesignW;
    using theme::kDesignH;

    constexpr int kRail = 26;                                  // side rails
    constexpr int kHeaderH = 92;
    constexpr int kBodyTop = 108, kBodyH = 776;

    // The preset box in the header:  < >  |  PRESETS  name  |  SAVE / MENU
    class PresetBar : public juce::Button
    {
    public:
        PresetBar() : juce::Button ("preset") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        std::function<void (int)> onPrevNext;                 // -1 / +1
        std::function<void()> onOpenBrowser, onSave, onMenu;

        void setName_ (const juce::String& s) { if (s != label) { label = s; repaint(); } }

        void paintButton (juce::Graphics& g, bool, bool) override
        {
            using namespace theme;
            const auto r = getLocalBounds().toFloat();
            paintWell (g, r, 5.f);

            auto drawTri = [&] (float cx, bool left, bool hov)
            {
                juce::Path t;
                const float cy = r.getCentreY();
                if (left) t.addTriangle (cx + 6.f, cy - 9.f, cx + 6.f, cy + 9.f, cx - 6.f, cy);
                else      t.addTriangle (cx - 6.f, cy - 9.f, cx - 6.f, cy + 9.f, cx + 6.f, cy);
                g.setColour (hov ? hot : accent);
                g.fillPath (t);
            };
            drawTri (22.f, true, zoneHover == 1);
            drawTri (62.f, false, zoneHover == 2);

            const float sx = r.getRight() - kStackW;
            drawGroove (g, 84.f, 8.f, 84.f, r.getBottom() - 8.f);
            drawGroove (g, sx, 8.f, sx, r.getBottom() - 8.f);

            const auto nameArea = juce::Rectangle<float> (88.f, 0.f, sx - 88.f, r.getHeight());
            if (zoneHover == 3)
            {
                g.setColour (juce::Colours::white.withAlpha (0.05f));
                g.fillRect (nameArea.reduced (2.f, 4.f));
            }
            g.setColour (dim.brighter (0.2f));
            g.setFont (caps (13.f, true, 0.40f));
            g.drawText ("PRESETS", nameArea.withHeight (r.getHeight() * 0.46f).toNearestInt(), juce::Justification::centredBottom);
            g.setColour (zoneHover == 3 ? hot : accent);
            g.setFont (font (22.f, true));
            g.drawFittedText (label.isEmpty() ? juce::String ("Init") : label,
                              nameArea.withTrimmedTop (r.getHeight() * 0.46f).toNearestInt().reduced (6, 0), juce::Justification::centredTop, 1, 0.7f);

            const auto top = juce::Rectangle<float> (sx, 0.f, kStackW, r.getHeight() * 0.5f);
            const auto bot = juce::Rectangle<float> (sx, r.getHeight() * 0.5f, kStackW, r.getHeight() * 0.5f);
            drawGroove (g, sx + 6.f, r.getCentreY(), r.getRight() - 6.f, r.getCentreY());
            for (int i = 0; i < 2; ++i)
            {
                const auto z = i == 0 ? top : bot;
                if (zoneHover == 4 + i)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.06f));
                    g.fillRect (z.reduced (3.f, 2.f));
                }
                g.setColour (zoneHover == 4 + i ? hot : theme::text);
                g.setFont (caps (14.f, true, 0.20f));
                g.drawText (i == 0 ? "SAVE" : "MENU", z.toNearestInt(), juce::Justification::centred);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override { setHoverZone (zoneAt (e.position)); juce::Button::mouseMove (e); }
        void mouseExit (const juce::MouseEvent& e) override { setHoverZone (0); juce::Button::mouseExit (e); }
        void mouseDown (const juce::MouseEvent& e) override { lastZone = zoneAt (e.position); juce::Button::mouseDown (e); }

        void clicked() override
        {
            switch (lastZone)
            {
                case 1: if (onPrevNext) onPrevNext (-1); break;
                case 2: if (onPrevNext) onPrevNext (+1); break;
                case 4: if (onSave) onSave(); break;
                case 5: if (onMenu) onMenu(); break;
                default: if (onOpenBrowser) onOpenBrowser(); break;     // name area (also a programmatic click)
            }
            lastZone = 3;
        }

    private:
        static constexpr float kStackW = 84.f;

        int zoneAt (juce::Point<float> p) const
        {
            if (p.x < 42.f) return 1;
            if (p.x < 84.f) return 2;
            if (p.x >= (float) getWidth() - kStackW) return p.y < (float) getHeight() * 0.5f ? 4 : 5;
            return 3;
        }

        void setHoverZone (int z) { if (z != zoneHover) { zoneHover = z; repaint(); } }

        juce::String label;
        int zoneHover = 0, lastZone = 3;
    };

    // One effect of the chain on the "Simple" tab: a rack plate with power lamp, name and its main knob.
    class SimpleCard : public juce::Component
    {
    public:
        SimpleCard (InsomniaProcessor& p, int slotIndex, int orderIndex)
            : proc (p), slot (slotIndex), order (orderIndex), type (p.getSlotType (slotIndex))
        {
            addAndMakeVisible (power);
            powerAttachment = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (InsomniaProcessor::onId (slot)), power, nullptr);
            knob = std::make_unique<ParamKnob> (proc, slot, mainParamFor (type));
            knob->maxKnob = 150;
            addAndMakeVisible (*knob);
        }

        std::function<void (int)> onOpen;

        void paint (juce::Graphics& g) override
        {
            using namespace theme;
            const auto r = getLocalBounds().toFloat();
            const bool on = proc.isSlotOn (slot);
            paintMetal (g, r, 6.f);
            drawScrews (g, r, 15.f, 5.5f);

            g.setColour (on ? text : dim);
            g.setFont (caps (28.f, true, 0.08f));
            g.drawFittedText (juce::String (fxName (type)).toUpperCase(), 62, 20, getWidth() - 124, 40, juce::Justification::centredLeft, 1, 0.55f);
            g.setColour (dim.withAlpha (0.8f));
            g.setFont (caps (13.f, true, 0.3f));
            g.drawText ("SLOT " + juce::String (slot + 1).paddedLeft ('0', 2), 62, 54, 120, 16, juce::Justification::centredLeft);

            g.setColour (on ? accent.withAlpha (0.85f) : dim.withAlpha (0.6f));
            g.strokePath (fxIcon (type, { (float) getWidth() - 50.f, 26.f, 30.f, 24.f }),
                          juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            drawGroove (g, 18.f, 82.f, (float) getWidth() - 18.f, 82.f);
        }

        void resized() override
        {
            power.setBounds (16, 22, 40, 40);
            knob->setBounds (getLocalBounds().withTrimmedTop (92).reduced (16, 10).withTrimmedBottom (6));
        }

        void mouseDoubleClick (const juce::MouseEvent&) override { if (onOpen) onOpen (slot); }

        int slotIndex() const { return slot; }

    private:
        InsomniaProcessor& proc;
        int slot, order, type;
        PowerDot power;
        std::unique_ptr<juce::ButtonParameterAttachment> powerAttachment;
        std::unique_ptr<ParamKnob> knob;
    };

    class SimpleView : public juce::Component
    {
    public:
        explicit SimpleView (InsomniaProcessor& p) : proc (p) { rebuild(); }

        std::function<void (int)> onOpen;

        void rebuild()
        {
            cards.clear();
            int order = 0;
            for (int s = 0; s < kNumSlots; ++s)
            {
                if (proc.getSlotType (s) == kEmpty) continue;
                auto* c = new SimpleCard (proc, s, order++);
                c->onOpen = [this] (int slot) { if (onOpen) onOpen (slot); };
                cards.add (c);
                addAndMakeVisible (c);
            }
            resized();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            using namespace theme;
            if (cards.isEmpty())
            {
                paintMetal (g, getLocalBounds().toFloat(), 6.f);
                g.setColour (dim);
                g.setFont (font (22.f));
                g.drawText ("The chain is empty. Open the Advanced tab to add effects.", getLocalBounds(), juce::Justification::centred);
            }
            else if (cards.size() <= 5)
            {
                g.setColour (dim);
                g.setFont (font (19.f));
                g.drawFittedText ("Each plate is one effect of your chain, in processing order. Turn the main knob, click the lamp to switch an effect off, "
                                  "or double-click a plate to open it in Advanced.",
                                  getLocalBounds().withTrimmedTop (kCardH1 + 36).reduced (60, 0).withHeight (80), juce::Justification::centredTop, 3);
            }
        }

        void resized() override
        {
            const int perRow = 5, gap = 12;
            const int w = (getWidth() - gap * (perRow - 1)) / perRow;
            const int h = cards.size() > perRow ? (getHeight() - gap) / 2 : kCardH1;
            for (int i = 0; i < cards.size(); ++i)
                cards[i]->setBounds ((i % perRow) * (w + gap), (i / perRow) * (h + gap), w, h);
        }

    private:
        static constexpr int kCardH1 = 640;
        InsomniaProcessor& proc;
        juce::OwnedArray<SimpleCard> cards;
    };

    // Dims the plugin and hosts the preset browser; a click outside the browser closes it.
    class Overlay : public juce::Component
    {
    public:
        explicit Overlay (InsomniaProcessor& p) : browser (p)
        {
            setName ("overlay");
            addAndMakeVisible (browser);
            browser.onClose = [this] { if (onClose) onClose(); };
            setVisible (false);
        }

        PresetBrowser browser;
        std::function<void()> onClose;

        void placeBrowser (int centreX)
        {
            const int w = 860, h = juce::jmax (0, juce::jmin (getHeight() - 130, 700));
            browser.setBounds (juce::jlimit (40, juce::jmax (40, getWidth() - w - 40), centreX - w / 2), 104, w, h);
        }

        void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black.withAlpha (0.55f)); }
        void mouseDown (const juce::MouseEvent& e) override { if (! browser.getBounds().contains (e.getPosition()) && onClose) onClose(); }
        bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey && onClose) { onClose(); return true; } return false; }
    };

    // Colour picker for the "Custom colour" scheme.
    class CustomColourPicker : public juce::ColourSelector, private juce::ChangeListener
    {
    public:
        CustomColourPicker()
            : juce::ColourSelector (juce::ColourSelector::showColourAtTop | juce::ColourSelector::showSliders
                                    | juce::ColourSelector::showColourspace, 4, 4)
        {
            setCurrentColour (theme::customAccent, juce::dontSendNotification);
            setSize (320, 380);
            addChangeListener (this);
        }
        ~CustomColourPicker() override { removeChangeListener (this); }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override { theme::setCustomAccent (getCurrentColour()); }
    };

    int lastSelectedSlot = 0;     // survives closing and reopening the editor
}

// =============================================================================
class EditorContent : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      private theme::Listener,
                      private juce::Timer
{
public:
    enum Tab { TabSimple = 0, TabAdvanced, TabImport };

    EditorContent (InsomniaProcessor& p, InsomniaLookAndFeel& lookAndFeel)
        : proc (p), laf (lookAndFeel), chain (p), simple (p), importPanel (p), overlay (p),
          inGain (p, "in_gain", "Input"), outGain (p, "out_gain", "Output")
    {
        theme::loadSettings();
        theme::listeners().add (this);

        // ---- header
        addAndMakeVisible (presetBar);
        presetBar.onOpenBrowser = [this] { openBrowser(); };
        presetBar.onSave = [this] { showSaveDialog(); };
        presetBar.onMenu = [this] { showMenu(); };
        presetBar.onPrevNext = [this] (int dir) { stepPreset (dir); };

        const char* tabNames[] = { "Simple", "Advanced", "Import" };
        for (int i = 0; i < 3; ++i)
        {
            tabButtons[i].setButtonText (tabNames[i]);
            tabButtons[i].setClickingTogglesState (true);
            tabButtons[i].setRadioGroupId (101);
            tabButtons[i].getProperties().set ("tab", true);
            tabButtons[i].onClick = [this, i] { setTab ((Tab) i); };
            addAndMakeVisible (tabButtons[i]);
        }

        bypassButton.setButtonText ("Bypass");
        bypassButton.setClickingTogglesState (true);
        bypassButton.getProperties().set ("led", true);
        bypassAttachment = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("bypass"), bypassButton, nullptr);
        addAndMakeVisible (bypassButton);

        colourButton.setButtonText ("Colours");
        colourButton.getProperties().set ("pill", true);
        colourButton.onClick = [this] { showColourMenu(); };
        addAndMakeVisible (colourButton);

        addAndMakeVisible (inMeter);
        addAndMakeVisible (outMeter);
        addAndMakeVisible (inGain);
        addAndMakeVisible (outGain);

        // ---- body
        chain.onSelect = [this] (int s) { showSlot (s); };
        chain.onTypeChanged = [this] { syncTypes (true); };
        addAndMakeVisible (chain);

        simple.onOpen = [this] (int s) { chain.setSelected (s); showSlot (s); setTab (TabAdvanced); };
        addChildComponent (simple);

        importPanel.onSaveAs = [this] { showSaveDialog(); };
        addChildComponent (importPanel);

        overlay.onClose = [this] { closeBrowser(); };
        overlay.browser.onSaveAs = [this] { closeBrowser(); showSaveDialog(); };
        overlay.browser.onImport = [this] { closeBrowser(); setTab (TabImport); importPanel.browseForFiles(); };
        addChildComponent (overlay);

        proc.presets.onLibraryChanged = [this] { importPanel.refresh(); overlay.browser.refresh(); };

        for (int s = 0; s < kNumSlots; ++s) lastTypes[(size_t) s] = proc.getSlotType (s);
        chain.setSelected (lastSelectedSlot);
        showSlot (lastSelectedSlot);
        setTab (TabAdvanced);
        startTimerHz (30);
    }

    ~EditorContent() override
    {
        theme::listeners().remove (this);
        stopTimer();
        proc.presets.onLibraryChanged = nullptr;
        if (saveDialog != nullptr)
        {
            saveDialog->setLookAndFeel (nullptr);
            saveDialog->exitModalState (0);
        }
    }

    // ------------------------------------------------------------------ painting
    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto b = getLocalBounds().toFloat();
        const float W = b.getWidth(), H = b.getHeight();

        g.setGradientFill (juce::ColourGradient (bg1, 0.f, 0.f, bg0, 0.f, H, false));
        g.fillRect (b);

        // side rails
        for (int side = 0; side < 2; ++side)
        {
            const auto rail = juce::Rectangle<float> (side == 0 ? 0.f : W - (float) kRail, 0.f, (float) kRail, H);
            g.setGradientFill (juce::ColourGradient (metalLo.darker (0.5f), rail.getX(), 0.f, bg0, rail.getRight(), 0.f, false));
            g.fillRect (rail);
            g.setTiledImageFill (brushedTexture(), 0, 0, 0.45f);
            g.fillRect (rail);
            const float edge = side == 0 ? rail.getRight() : rail.getX();
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawVerticalLine ((int) edge - (side == 0 ? 1 : 0), 0.f, H);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawVerticalLine ((int) edge + (side == 0 ? -2 : 1), 0.f, H);
        }

        // header bar
        const auto hdr = juce::Rectangle<float> ((float) kRail, 0.f, W - 2.f * (float) kRail, (float) kHeaderH);
        g.setGradientFill (juce::ColourGradient (metalHi.darker (0.6f), 0.f, 0.f, bg0.brighter (0.01f), 0.f, (float) kHeaderH, false));
        g.fillRect (hdr);
        g.setTiledImageFill (brushedTexture(), 0, 0, 0.35f);
        g.fillRect (hdr);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), 0.f, (float) kHeaderH, juce::Colours::black.withAlpha (0.f), 0.f, (float) kHeaderH + 14.f, false));
        g.fillRect (hdr.getX(), (float) kHeaderH, hdr.getWidth(), 14.f);
        drawGroove (g, hdr.getX(), (float) kHeaderH - 1.f, hdr.getRight(), (float) kHeaderH - 1.f);

        // logo plate
        const auto logo = juce::Rectangle<float> (44.f, 18.f, 170.f, 58.f);
        g.setColour (text.withAlpha (0.92f));
        g.drawRoundedRectangle (logo, 4.f, 1.6f);
        g.setColour (text.withAlpha (0.25f));
        g.drawRoundedRectangle (logo.reduced (4.f), 2.f, 1.f);
        drawMoon (g, { logo.getX() + 14.f, logo.getY() + 14.f, 28.f, 28.f }, bg0.brighter (0.04f));
        g.setColour (text);
        g.setFont (caps (23.f, true, 0.10f));
        g.drawFittedText ("INSOMNIA", (int) logo.getX() + 50, (int) logo.getY() + 8, 112, 26, juce::Justification::centredLeft, 1, 0.6f);
        g.setColour (accent);
        g.setFont (caps (14.f, true, 0.50f));
        g.drawFittedText ("STUDIO", (int) logo.getX() + 51, (int) logo.getY() + 33, 112, 16, juce::Justification::centredLeft, 1, 0.6f);

        // panels
        if (tab != TabSimple)
        {
            paintMetal (g, mainPanel.toFloat(), 6.f);
            drawScrews (g, mainPanel.toFloat(), 15.f, 6.f);
        }

        const auto io = ioPanel.toFloat();
        paintMetal (g, io, 6.f);
        drawScrews (g, io, 15.f, 6.f);

        g.setColour (text);
        g.setFont (caps (27.f, true, 0.12f));
        g.drawText ("LEVELS", ioPanel.withTrimmedTop (22).removeFromTop (34), juce::Justification::centred);
        g.setColour (dim.brighter (0.2f));
        g.setFont (caps (14.f, true, 0.30f));
        g.drawText ("IN", inMeter.getX() - 6, inMeter.getY() - 26, inMeter.getWidth() + 12, 20, juce::Justification::centred);
        g.drawText ("OUT", outMeter.getX() - 6, outMeter.getY() - 26, outMeter.getWidth() + 12, 20, juce::Justification::centred);

        // dB scale between the two meters
        g.setColour (dim);
        g.setFont (font (14.f, true));
        const auto scale = juce::Rectangle<int> (inMeter.getRight(), inMeter.getY() + 4, outMeter.getX() - inMeter.getRight(), inMeter.getHeight() - 8);
        for (int db = 0; db >= -60; db -= 12)
            g.drawText (juce::String (db), scale.getX(), scale.getY() + (int) ((float) scale.getHeight() * (float) -db / 60.f) - 8, scale.getWidth(), 16, juce::Justification::centred);

        g.setColour (accent);
        g.setFont (font (17.f, true));
        g.drawText (inPeakText, inMeter.getX() - 10, inMeter.getBottom() + 6, inMeter.getWidth() + 20, 22, juce::Justification::centred);
        g.drawText (outPeakText, outMeter.getX() - 10, outMeter.getBottom() + 6, outMeter.getWidth() + 20, 22, juce::Justification::centred);
        drawGroove (g, (float) ioPanel.getX() + 20.f, (float) inGain.getY() - 8.f, (float) ioPanel.getRight() - 20.f, (float) inGain.getY() - 8.f);
    }

    void resized() override
    {
        const auto b = getLocalBounds();

        presetBar.setBounds (224, 18, 326, 58);
        chain.setBounds (560, 16, ChainPanel::idealWidth(), 62);

        for (int i = 0; i < 3; ++i) tabButtons[i].setBounds (1240 + i * 106, 16, 100, 34);
        bypassButton.setBounds (1240, 56, 146, 30);
        colourButton.setBounds (1398, 56, 154, 30);

        mainPanel = { 40, kBodyTop, 1332, kBodyH };
        ioPanel = { 1386, kBodyTop, 186, kBodyH };

        inMeter.setBounds (ioPanel.getX() + 26, ioPanel.getY() + 100, 44, 320);
        outMeter.setBounds (ioPanel.getRight() - 26 - 44, ioPanel.getY() + 100, 44, 320);
        inGain.setBounds (ioPanel.getX() + 12, ioPanel.getY() + 492, ioPanel.getWidth() - 24, 134);
        outGain.setBounds (ioPanel.getX() + 12, ioPanel.getY() + 628, ioPanel.getWidth() - 24, 134);

        if (slotEditor != nullptr) slotEditor->setBounds (mainPanel.reduced (26, 22));
        simple.setBounds (mainPanel);
        importPanel.setBounds (mainPanel.reduced (26, 22));

        overlay.setBounds (b);
        overlay.placeBrowser (presetBar.getBounds().getCentreX());
    }

    // -------------------------------------------------------------- drag and drop
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files)
        {
            const juce::File file (f);
            if (file.isDirectory() || file.hasFileExtension ("fst;fxp;fxb;vstpreset;insomnia;xml;json")) return true;
        }
        return false;
    }

    void fileDragEnter (const juce::StringArray&, int, int) override { setTab (TabImport); importPanel.setDragHighlight (true); }
    void fileDragExit (const juce::StringArray&) override { importPanel.setDragHighlight (false); }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        importPanel.setDragHighlight (false);
        setTab (TabImport);
        juce::Array<juce::File> arr;
        for (auto& f : files) arr.add (juce::File (f));
        importPanel.importFiles (arr);
    }

private:
    // ------------------------------------------------------------------- behaviour
    void schemeChanged() override
    {
        laf.applyPalette();
        sendLookAndFeelChange();
        repaint();
    }

    void setTab (Tab t)
    {
        tab = t;
        for (int i = 0; i < 3; ++i) tabButtons[i].setToggleState (i == (int) t, juce::dontSendNotification);
        simple.setVisible (t == TabSimple);
        importPanel.setVisible (t == TabImport);
        chain.setVisible (true);
        if (slotEditor != nullptr) slotEditor->setVisible (t == TabAdvanced);
        if (t == TabSimple) simple.rebuild();
        resized();
        repaint();
    }

    void showSlot (int s)
    {
        lastSelectedSlot = s;
        slotEditor.reset();
        slotEditor = std::make_unique<SlotEditor> (proc, s);
        addChildComponent (*slotEditor);
        slotEditor->setVisible (tab == TabAdvanced);
        slotEditor->setBounds (mainPanel.reduced (26, 22));
        overlay.toFront (false);
    }

    // Called when effects are added, removed, reordered or replaced (by the user or by loading a preset).
    void syncTypes (bool force)
    {
        bool changed = force;
        for (int s = 0; s < kNumSlots; ++s)
        {
            const int t = proc.getSlotType (s);
            if (t != lastTypes[(size_t) s]) { changed = true; lastTypes[(size_t) s] = t; }
        }
        if (! changed) return;
        chain.refresh();
        showSlot (chain.getSelected());
        if (tab == TabSimple) simple.rebuild();
    }

    void timerCallback() override
    {
        inMeter.setLevel (proc.inPeak.exchange (0.f));
        outMeter.setLevel (proc.outPeak.exchange (0.f));
        const auto ip = inMeter.getPeakText(), op = outMeter.getPeakText();
        if (ip != inPeakText || op != outPeakText)
        {
            inPeakText = ip; outPeakText = op;
            repaint (ioPanel.getX(), inMeter.getBottom(), ioPanel.getWidth(), 40);
        }
        presetBar.setName_ (proc.getPresetName());
        syncTypes (false);
        chain.refresh();
    }

    void stepPreset (int dir)
    {
        const auto& all = proc.presets.all();
        if (all.empty()) return;
        const auto cur = proc.getPresetName();
        int idx = -1;
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].name == cur) { idx = (int) i; break; }
        const int n = (int) all.size();
        idx = idx < 0 ? (dir > 0 ? 0 : n - 1) : (idx + dir + n) % n;
        proc.presets.load (all[(size_t) idx]);
    }

    void openBrowser()
    {
        overlay.setVisible (true);
        overlay.toFront (true);
        overlay.browser.open();
    }

    void closeBrowser() { overlay.setVisible (false); }

    void showMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Reset to Init Chain");
        m.addItem (2, "Open preset folder");
        m.addSeparator();
        m.addItem (3, "About Insomnia Studio");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presetBar), [this, alive = juce::Component::SafePointer<EditorContent> (this)] (int r)
        {
            if (alive == nullptr) return;
            if (r == 1) proc.applyFactoryPreset (0);
            if (r == 2) PresetManager::getPresetDir().revealToUser();
            if (r == 3)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Insomnia Studio " + versionText().substring (1),
                                                        "Noise gate, 7-band dynamic EQ, compressor, de-esser, chorus, flanger, delay, reverb, convolver and "
                                                        "limiter in one 10-slot signal chain.\n\nPresets are stored in:\n" + PresetManager::getUserDir().getFullPathName());
        });
    }

    // Colour schemes: pick one of the built-in looks or a colour of your own.
    void showColourMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Colour scheme");
        for (int i = 0; i < theme::kNumPresetSchemes; ++i)
        {
            juce::PopupMenu::Item item (theme::schemeName (i));
            item.itemID = 10 + i;
            item.isTicked = theme::currentScheme == i;
            item.colour = juce::Colour (theme::schemeTable()[i].accent);
            m.addItem (item);
        }
        m.addSeparator();
        juce::PopupMenu::Item custom ("Custom colour...");
        custom.itemID = 50;
        custom.isTicked = theme::currentScheme == theme::kCustomScheme;
        custom.colour = theme::customAccent;
        m.addItem (custom);

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (colourButton), [this, alive = juce::Component::SafePointer<EditorContent> (this)] (int r)
        {
            if (alive == nullptr || r == 0) return;
            if (r >= 10 && r < 10 + theme::kNumPresetSchemes) theme::setScheme (r - 10);
            if (r == 50)
            {
                theme::setScheme (theme::kCustomScheme);
                juce::CallOutBox::launchAsynchronously (std::make_unique<CustomColourPicker>(), colourButton.getBounds(), this);
            }
        });
    }

    void showSaveDialog()
    {
        if (saveDialog != nullptr) return;
        auto* aw = new juce::AlertWindow ("Save preset", "Name your preset and choose a bank. Saving with an existing name replaces it.",
                                          juce::MessageBoxIconType::NoIcon, this);
        aw->setLookAndFeel (&laf);
        auto suggested = proc.getPresetName();
        for (auto& pr : proc.presets.all())
            if (pr.factory && pr.name == suggested) { suggested += " (mine)"; break; }
        aw->addTextEditor ("name", suggested.isEmpty() ? juce::String ("My preset") : suggested, "Name");
        aw->addComboBox ("bank", { "My presets", "Main Vocals", "Adlibs" }, "Bank");
        aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        saveDialog = aw;

        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, alive = juce::Component::SafePointer<EditorContent> (this)] (int result)
        {
            if (alive == nullptr || result != 1) return;
            juce::String error;
            const auto name = aw->getTextEditorContents ("name");
            const auto bank = aw->getComboBoxComponent ("bank")->getText();
            if (! proc.presets.saveCurrentAs (name, bank, error))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not save preset", error);
        }), true);
    }

    InsomniaProcessor& proc;
    InsomniaLookAndFeel& laf;
    Tab tab = TabAdvanced;

    PresetBar presetBar;
    juce::TextButton tabButtons[3], bypassButton, colourButton;
    std::unique_ptr<juce::ButtonParameterAttachment> bypassAttachment;
    LevelMeter inMeter, outMeter;
    juce::String inPeakText { "-inf" }, outPeakText { "-inf" };

    ChainPanel chain;
    SimpleView simple;
    ImportPanel importPanel;
    Overlay overlay;
    GainKnob inGain, outGain;
    std::unique_ptr<SlotEditor> slotEditor;
    juce::Rectangle<int> mainPanel, ioPanel;
    std::array<int, kNumSlots> lastTypes {};
    juce::Component::SafePointer<juce::AlertWindow> saveDialog;
};

// =============================================================================
InsomniaEditor::InsomniaEditor (InsomniaProcessor& p) : juce::AudioProcessorEditor (p)
{
    setLookAndFeel (&laf);
    content = std::make_unique<EditorContent> (p, laf);
    addAndMakeVisible (*content);

    constrainer.setFixedAspectRatio ((double) kBaseW / (double) kBaseH);
    constrainer.setSizeLimits (kBaseW * 7 / 10, kBaseH * 7 / 10, kBaseW * 2, kBaseH * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize (kBaseW, kBaseH);
}

InsomniaEditor::~InsomniaEditor()
{
    content.reset();
    setLookAndFeel (nullptr);
}

void InsomniaEditor::resized()
{
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) theme::kDesignW));
    content->setBounds (0, 0, theme::kDesignW, theme::kDesignH);
}

} // namespace ins
