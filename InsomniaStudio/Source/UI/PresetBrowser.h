#pragma once
#include "Theme.h"
#include "PluginProcessor.h"

namespace ins
{
// Procedural "nebula" artwork so every preset card gets its own picture (tinted by the colour scheme).
inline void paintPresetArt (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& seed, float brightness = 1.f)
{
    juce::Random rng (seed.hashCode());
    const float hue = theme::accent.getHue() + (rng.nextFloat() - 0.5f) * 0.10f;
    const float sat = juce::jmax (0.15f, theme::accent.getSaturation() * 0.9f);

    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    g.setGradientFill (juce::ColourGradient (juce::Colour::fromHSV (hue, sat * 0.8f, 0.30f * brightness, 1.f), r.getX(), r.getY(),
                                             juce::Colour::fromHSV (hue + 0.04f, sat, 0.07f * brightness, 1.f), r.getRight(), r.getBottom(), false));
    g.fillRect (r);

    for (int i = 0; i < 4; ++i)
    {
        const float cx = r.getX() + rng.nextFloat() * r.getWidth();
        const float cy = r.getY() + rng.nextFloat() * r.getHeight();
        const float rad = r.getWidth() * (0.22f + rng.nextFloat() * 0.4f);
        const float h2 = hue + (rng.nextFloat() - 0.4f) * 0.12f;
        g.setGradientFill (juce::ColourGradient (juce::Colour::fromHSV (h2, sat * 0.8f, 0.95f * brightness, 0.5f), cx, cy,
                                                 juce::Colour::fromHSV (h2, sat, 0.6f, 0.f), cx + rad, cy, true));
        g.fillEllipse (cx - rad, cy - rad, rad * 2.f, rad * 2.f);
    }
    for (int i = 0; i < 16; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (0.15f + rng.nextFloat() * 0.5f));
        const float sz = 1.0f + rng.nextFloat() * 1.8f;
        g.fillEllipse (r.getX() + rng.nextFloat() * r.getWidth(), r.getY() + rng.nextFloat() * r.getHeight(), sz, sz);
    }
    g.restoreState();
}

inline juce::Colour bankColour (const juce::String& bank)
{
    if (bank == "Main Vocals") return theme::accent;
    if (bank == "Adlibs")      return theme::hot;
    return theme::accent2.brighter (0.3f);
}

inline void drawStar (juce::Graphics& g, juce::Point<float> c, float rad, bool filled, juce::Colour col)
{
    juce::Path p;
    for (int i = 0; i < 10; ++i)
    {
        const float a = -juce::MathConstants<float>::halfPi + (float) i * juce::MathConstants<float>::pi / 5.f;
        const float rr = i % 2 == 0 ? rad : rad * 0.42f;
        const juce::Point<float> pt (c.x + std::cos (a) * rr, c.y + std::sin (a) * rr);
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    p.closeSubPath();
    g.setColour (col);
    if (filled) g.fillPath (p);
    else        g.strokePath (p, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
}

// -----------------------------------------------------------------------------
class PresetBrowser : public juce::Component,
                      private juce::ListBoxModel
{
public:
    explicit PresetBrowser (InsomniaProcessor& p) : proc (p)
    {
        search.setTextToShowWhenEmpty ("Search presets...", theme::dim);
        search.setFont (theme::font (24.f));
        search.setIndents (18, 0);
        search.setJustification (juce::Justification::centredLeft);
        search.onTextChange = [this] { refresh(); };
        search.onEscapeKey = [this] { if (onClose) onClose(); };
        search.onReturnKey = [this] { if (results.getNumSelectedRows() == 0 && ! shown.empty()) loadRow (0); else loadRow (results.getSelectedRow()); };
        addAndMakeVisible (search);

        banksList.setModel (&banksModel);
        banksList.setRowHeight (62);
        banksList.setOutlineThickness (0);
        banksList.selectRow (0);
        addAndMakeVisible (banksList);

        results.setModel (this);
        results.setRowHeight (80);
        results.setOutlineThickness (0);
        addAndMakeVisible (results);

        saveAs.setButtonText ("Save as...");
        importBtn.setButtonText ("Import...");
        saveAs.onClick = [this] { if (onSaveAs) onSaveAs(); };
        importBtn.onClick = [this] { if (onImport) onImport(); };
        addAndMakeVisible (saveAs);
        addAndMakeVisible (importBtn);

        banksModel.owner = this;
        refresh();
    }

    std::function<void()> onClose, onSaveAs, onImport;

    void open()
    {
        search.clear();
        bank = 0;
        banksList.selectRow (0);
        refresh();
        // put the current preset in view
        for (size_t i = 0; i < shown.size(); ++i)
            if (shown[i].name == proc.getPresetName()) { results.scrollToEnsureRowIsOnscreen ((int) i); break; }
        if (isShowing()) search.grabKeyboardFocus();
    }

    void refresh()
    {
        const auto query = search.getText().trim();
        shown.clear();
        for (const auto& pr : proc.presets.all())
        {
            bool ok = true;
            switch (bank)
            {
                case 1: ok = pr.bank == "Main Vocals"; break;
                case 2: ok = pr.bank == "Adlibs"; break;
                case 3: ok = ! pr.factory; break;
                case 4: ok = proc.presets.isFavorite (pr.id); break;
                default: break;
            }
            if (ok && query.isNotEmpty())
                ok = pr.name.containsIgnoreCase (query) || pr.bank.containsIgnoreCase (query);
            if (ok) shown.push_back (pr);
        }
        results.updateContent();
        banksList.updateContent();
        results.repaint();
        banksList.repaint();
        repaint();
    }

    void lookAndFeelChanged() override { search.setTextToShowWhenEmpty ("Search presets...", theme::dim); }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0.f, 8.f).expanded (3.f), 12.f);
        paintMetal (g, r, 8.f);
        drawScrews (g, r, 13.f, 5.f);

        g.setColour (dim.brighter (0.15f));
        g.setFont (caps (14.f, true, 0.32f));
        g.drawText ("BANKS", 30, bankCaptionY, 160, 20, juce::Justification::centredLeft);

        paintWell (g, resultsArea.toFloat().expanded (4.f), 5.f);
        if (shown.empty())
        {
            g.setColour (dim);
            g.setFont (font (20.f));
            g.drawText (bank == 4 ? "No favourites yet. Click the star on a preset."
                                  : (bank == 3 ? "No saved presets yet. Use Save as... or the Import tab."
                                               : "No presets match your search."),
                        resultsArea.reduced (10), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (30, 30);
        search.setBounds (r.removeFromTop (54));
        r.removeFromTop (14);
        auto bottom = r.removeFromBottom (48);
        r.removeFromBottom (14);
        saveAs.setBounds (bottom.removeFromLeft (170));
        bottom.removeFromLeft (12);
        importBtn.setBounds (bottom.removeFromLeft (170));

        bankCaptionY = r.getY() - 2;
        r.removeFromTop (28);                        // "BANKS" caption
        banksList.setBounds (r.removeFromLeft (200));
        r.removeFromLeft (22);
        resultsArea = r;
        results.setBounds (r);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
        return false;
    }

private:
    // ---- results list --------------------------------------------------------
    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        using namespace theme;
        const auto& pr = shown[(size_t) row];
        const auto r = juce::Rectangle<float> (4.f, 4.f, (float) w - 16.f, (float) h - 8.f);
        const bool current = pr.name == proc.getPresetName();

        juce::Path clip;
        clip.addRoundedRectangle (r, 6.f);
        g.saveState();
        g.reduceClipRegion (clip);
        g.setColour (panel);
        g.fillRect (r);
        paintPresetArt (g, r.withTrimmedLeft (r.getWidth() * 0.45f), pr.name + pr.bank);
        g.setGradientFill (juce::ColourGradient (panel, r.getX() + r.getWidth() * 0.35f, 0.f,
                                                 panel.withAlpha (0.f), r.getX() + r.getWidth() * 0.72f, 0.f, false));
        g.fillRect (r);
        if (selected) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRect (r); }
        g.restoreState();

        g.setColour (current ? accent : (selected ? accent2 : line.withAlpha (0.7f)));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.f, current ? 1.8f : 1.1f);

        g.setColour (text);
        g.setFont (font (25.f, true));
        g.drawText (pr.name, 24, 10, w - 200, 32, juce::Justification::centredLeft);

        drawStar (g, { 34.f, (float) h - 25.f }, 9.f, proc.presets.isFavorite (pr.id), proc.presets.isFavorite (pr.id) ? juce::Colour (0xffffd479) : dim);
        g.setColour (bankColour (pr.bank));
        g.setFont (caps (14.f, true, 0.24f));
        g.drawText (pr.bank.toUpperCase() + (pr.converted ? "  -  CONVERTED" : (pr.fromFst ? "  -  FST" : "")), 58, h - 36, 320, 18, juce::Justification::centredLeft);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto pr = shown[(size_t) row];

        if (e.mods.isPopupMenu() && ! pr.factory)
        {
            juce::PopupMenu m;
            m.addItem (1, "Delete preset");
            m.addItem (2, "Show in folder");
            m.showMenuAsync (juce::PopupMenu::Options(), [this, pr] (int res)
            {
                if (res == 1) { proc.presets.remove (pr); refresh(); }
                if (res == 2) pr.file.revealToUser();
            });
            return;
        }

        if (e.x < 62 && e.y > getRowHeightOf() - 44)
        {
            proc.presets.toggleFavorite (pr.id);
            refresh();
            return;
        }
        loadRow (row);
    }

    void returnKeyPressed (int row) override { loadRow (row); }

    int getRowHeightOf() const { return 80; }

    void loadRow (int row)
    {
        if (row < 0 || row >= (int) shown.size()) return;
        proc.presets.load (shown[(size_t) row]);
        if (onClose) onClose();
    }

    // ---- banks list ------------------------------------------------------------
    struct BanksModel : juce::ListBoxModel
    {
        PresetBrowser* owner = nullptr;
        int getNumRows() override { return PresetManager::bankNames().size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            using namespace theme;
            const auto name = PresetManager::bankNames()[row];
            const auto r = juce::Rectangle<float> (0.f, 4.f, (float) w, (float) h - 8.f);

            juce::Path clip;
            clip.addRoundedRectangle (r, 6.f);
            g.saveState();
            g.reduceClipRegion (clip);
            g.setColour (panel);
            g.fillRect (r);
            if (row < 4) paintPresetArt (g, r.withTrimmedLeft (r.getWidth() * 0.5f), "bank" + name, 0.85f);
            g.setGradientFill (juce::ColourGradient (panel, r.getX() + r.getWidth() * 0.3f, 0.f,
                                                     panel.withAlpha (0.f), r.getRight(), 0.f, false));
            g.fillRect (r);
            g.restoreState();

            g.setColour (selected ? accent : line.withAlpha (0.7f));
            g.drawRoundedRectangle (r.reduced (0.5f), 6.f, selected ? 1.7f : 1.1f);

            if (row == 4) drawStar (g, { 26.f, r.getCentreY() }, 9.f, false, accent);
            g.setColour (selected ? hot : text.withAlpha (0.8f));
            g.setFont (font (21.f, selected));
            g.drawText (name, row == 4 ? 48 : 16, 0, w - 28, h, juce::Justification::centredLeft);
        }

        void selectedRowsChanged (int row) override
        {
            if (row >= 0 && owner != nullptr && row != owner->bank)
            {
                owner->bank = row;
                owner->refresh();
            }
        }
    };

    InsomniaProcessor& proc;
    juce::TextEditor search;
    BanksModel banksModel;
    juce::ListBox banksList, results;
    juce::TextButton saveAs, importBtn;
    std::vector<Preset> shown;
    juce::Rectangle<int> resultsArea;
    int bank = 0, bankCaptionY = 0;
};

} // namespace ins
