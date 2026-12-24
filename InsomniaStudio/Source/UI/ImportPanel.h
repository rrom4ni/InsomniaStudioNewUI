#pragma once
#include "Theme.h"
#include "PluginProcessor.h"
#include "PresetBrowser.h"

namespace ins
{
// The "Import" tab: bring premade FL Studio .fst presets into Insomnia Studio, keep them in
// a library and save new presets.
class ImportPanel : public juce::Component, private juce::ListBoxModel
{
public:
    explicit ImportPanel (InsomniaProcessor& p) : proc (p)
    {
        chooseFiles.setButtonText ("Choose preset files...");
        chooseFolder.setButtonText ("Import a folder...");
        chooseFiles.onClick = [this] { browseForFiles(); };
        chooseFolder.onClick = [this] { pickFolder(); };
        addAndMakeVisible (chooseFiles);
        addAndMakeVisible (chooseFolder);

        bankBox.addItem ("My presets", 1);
        bankBox.addItem ("Main Vocals", 2);
        bankBox.addItem ("Adlibs", 3);
        bankBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (bankBox);

        setName ("importPanel");
        log.setMultiLine (true, true);
        log.setReadOnly (true);
        log.setScrollbarsShown (true);
        log.setFont (theme::font (19.f));
        log.setText ("Nothing imported yet.\nDrop .fst files (from Insomnia Studio or from other plug-ins) on this window, or use the buttons above.\n\nPresets made by other plug-ins are converted when their settings can be read - the log below tells you what was carried over.");
        addAndMakeVisible (log);

        list.setModel (this);
        list.setRowHeight (64);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);

        loadBtn.setButtonText ("Load");
        saveBtn.setButtonText ("Save current as...");
        deleteBtn.setButtonText ("Delete");
        folderBtn.setButtonText ("Open folder");
        loadBtn.onClick = [this] { if (auto* pr = selectedPreset()) proc.presets.load (*pr); };
        saveBtn.onClick = [this] { if (onSaveAs) onSaveAs(); };
        deleteBtn.onClick = [this] { deleteSelected(); };
        folderBtn.onClick = [] { PresetManager::getPresetDir().revealToUser(); };
        for (auto* b : { &loadBtn, &saveBtn, &deleteBtn, &folderBtn }) addAndMakeVisible (b);

        refresh();
    }

    std::function<void()> onSaveAs;

    void browseForFiles()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose preset files", juce::File(), "*.fst;*.fxp;*.fxb;*.vstpreset;*.insomnia;*.xml;*.json");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this, alive = juce::Component::SafePointer<ImportPanel> (this)] (const juce::FileChooser& fc)
                              {
                                  if (alive != nullptr && fc.getResults().size() > 0) importFiles (fc.getResults());
                              });
    }

    void setDragHighlight (bool on) { if (on != dragOver) { dragOver = on; repaint(); } }

    void refresh()
    {
        mine.clear();
        for (auto& pr : proc.presets.all())
            if (! pr.factory) mine.push_back (pr);
        list.updateContent();
        list.repaint();
        const bool any = ! mine.empty();
        loadBtn.setEnabled (any);
        deleteBtn.setEnabled (any);
        repaint();
    }

    void importFiles (const juce::Array<juce::File>& files)
    {
        juce::Array<juce::File> plain;
        juce::StringArray lines;
        int imported = 0, failed = 0;
        const auto bank = bankBox.getText();

        for (const auto& f : files)
        {
            if (f.isDirectory())
            {
                auto rep = proc.presets.importFstFolder (f, bank);
                imported += rep.imported; failed += rep.failed; lines.addArray (rep.lines);
            }
            else plain.add (f);
        }
        if (! plain.isEmpty())
        {
            auto rep = proc.presets.importFstFiles (plain, bank);
            imported += rep.imported; failed += rep.failed; lines.addArray (rep.lines);
        }

        lines.add ({});
        lines.add ("Done: " + juce::String (imported) + " imported, " + juce::String (failed) + " could not be imported.");
        log.setText (lines.joinIntoString ("\n"));
        log.moveCaretToStartOfLine (false); log.setCaretPosition (0);
        refresh();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        g.setColour (text);
        g.setFont (caps (46.f, true, 0.08f));
        g.drawText ("IMPORT & CONVERT PRESETS", 0, 0, 1000, 56, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (21.f));
        g.drawText ("Bring your own .fst files (also from other plug-ins) into Insomnia Studio and keep them in your preset library.",
                    2, 56, getWidth() - 4, 26, juce::Justification::centredLeft);
        drawGroove (g, 0.f, 90.f, (float) getWidth(), 90.f);

        // drop zone: recessed glass with a dashed outline
        auto z = dropZone.toFloat();
        paintWell (g, z, 8.f);
        if (dragOver)
        {
            g.setColour (accent.withAlpha (0.12f));
            g.fillRoundedRectangle (z, 8.f);
        }
        juce::Path outline;
        outline.addRoundedRectangle (z.reduced (9.f), 6.f);
        juce::Path dashed;
        const float dashes[] = { 9.f, 7.f };
        juce::PathStrokeType (1.8f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (dragOver ? accent : accent.withAlpha (0.45f));
        g.fillPath (dashed);

        // arrow-into-tray icon
        juce::Path icon;
        icon.startNewSubPath (0.f, -20.f); icon.lineTo (0.f, 8.f);
        icon.startNewSubPath (-11.f, -3.f); icon.lineTo (0.f, 9.f); icon.lineTo (11.f, -3.f);
        icon.startNewSubPath (-18.f, 14.f); icon.lineTo (-18.f, 22.f); icon.lineTo (18.f, 22.f); icon.lineTo (18.f, 14.f);
        const auto c = z.getCentre().translated (0.f, -34.f);
        g.setColour (dragOver ? hot : accent);
        g.strokePath (icon, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::scale (1.6f).translated (c.x, c.y));
        g.setColour (text);
        g.setFont (caps (22.f, true, 0.08f));
        g.drawText ("DROP .FST / .FXP / .VSTPRESET FILES OR FOLDERS HERE", z.toNearestInt().withTrimmedTop ((int) (z.getHeight() * 0.62f)).removeFromTop (34),
                    juce::Justification::centred);

        // library list backing + empty state
        paintWell (g, list.getBounds().toFloat().expanded (3.f), 6.f);
        if (mine.empty())
        {
            g.setColour (dim);
            g.setFont (font (21.f));
            g.drawFittedText ("No saved presets yet.\n\nImported .fst files and presets you save with\n\"Save current as...\" will appear here.",
                              list.getBounds().reduced (24), juce::Justification::centred, 5);
        }

        g.setColour (dim.brighter (0.15f));
        g.setFont (caps (14.f, true, 0.30f));
        g.drawText ("IMPORT INTO", bankLabel, juce::Justification::centredRight);
        g.drawText ("IMPORT LOG", logLabel, juce::Justification::centredLeft);
        g.drawText ("YOUR LIBRARY", libLabel, juce::Justification::centredLeft);

        g.setColour (screen.withAlpha (0.55f));
        g.fillRoundedRectangle (note.toFloat(), 6.f);
        g.setColour (line.withAlpha (0.5f));
        g.drawRoundedRectangle (note.toFloat().reduced (0.5f), 6.f, 1.f);
        g.setColour (dim.brighter (0.1f));
        g.setFont (font (18.f));
        g.drawFittedText ("Insomnia Studio presets are restored exactly. Presets from OTHER plug-ins are converted: every setting that can be read "
                          "and recognised (threshold, ratio, decay, EQ band gains ...) is mapped onto the matching Insomnia effect - the log lists what was "
                          "carried over. Presets that keep their data in a private format are reported instead of guessed.",
                          note.reduced (18, 10), juce::Justification::centredLeft, 4);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (106);
        auto left = r.removeFromLeft (640);
        r.removeFromLeft (34);
        auto right = r;

        note = left.removeFromBottom (112);
        left.removeFromBottom (16);
        dropZone = left.removeFromTop (226);
        left.removeFromTop (16);
        auto btnRow = left.removeFromTop (48);
        chooseFiles.setBounds (btnRow.removeFromLeft (196));
        btnRow.removeFromLeft (10);
        chooseFolder.setBounds (btnRow.removeFromLeft (172));
        btnRow.removeFromLeft (4);
        bankLabel = btnRow.removeFromLeft (112);
        btnRow.removeFromLeft (8);
        bankBox.setBounds (btnRow);
        left.removeFromTop (16);
        logLabel = left.removeFromTop (22);
        log.setBounds (left);

        libLabel = right.removeFromTop (22);
        auto btns = right.removeFromBottom (48);
        right.removeFromBottom (14);
        list.setBounds (right);
        const int w = (btns.getWidth() - 3 * 10) / 4;
        loadBtn.setBounds (btns.removeFromLeft (w - 14)); btns.removeFromLeft (10);
        saveBtn.setBounds (btns.removeFromLeft (w + 40)); btns.removeFromLeft (10);
        deleteBtn.setBounds (btns.removeFromLeft (w - 26)); btns.removeFromLeft (10);
        folderBtn.setBounds (btns);
    }

private:
    void pickFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a folder with preset files", juce::File());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this, alive = juce::Component::SafePointer<ImportPanel> (this)] (const juce::FileChooser& fc)
                              {
                                  if (alive != nullptr && fc.getResult() != juce::File()) importFiles ({ fc.getResult() });
                              });
    }

    const Preset* selectedPreset() const
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < (int) mine.size() ? &mine[(size_t) row] : nullptr;
    }

    void deleteSelected()
    {
        auto* pr = selectedPreset();
        if (pr == nullptr) return;
        const Preset copy = *pr;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Delete preset")
                                          .withMessage ("Delete \"" + copy.name + "\" from your library?")
                                          .withButton ("Delete").withButton ("Cancel"),
                                      [this, copy, alive = juce::Component::SafePointer<ImportPanel> (this)] (int res)
                                      {
                                          if (alive != nullptr && res == 1) { proc.presets.remove (copy); refresh(); }
                                      });
    }

    // list model
    int getNumRows() override { return (int) mine.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) mine.size()) return;
        using namespace theme;
        const auto& pr = mine[(size_t) row];
        const auto r = juce::Rectangle<float> (4.f, 3.f, (float) w - 14.f, (float) h - 6.f);
        g.setGradientFill (juce::ColourGradient (selected ? panelHi : panel2, r.getX(), r.getY(), panel, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.f);
        g.setColour (selected ? accent : line.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.f, selected ? 1.6f : 1.f);

        g.setColour (text);
        g.setFont (font (23.f, true));
        g.drawText (pr.name, 20, 6, w - 160, 28, juce::Justification::centredLeft);
        g.setColour (bankColour (pr.bank));
        g.setFont (caps (13.f, true, 0.24f));
        g.drawText (pr.bank.toUpperCase(), 20, h - 28, 240, 18, juce::Justification::centredLeft);

        if (pr.fromFst)
        {
            const auto badge = juce::Rectangle<float> ((float) w - 96.f, r.getCentreY() - 12.f, 68.f, 24.f);
            g.setColour (pr.converted ? accent2.darker (0.2f) : accentDeep);
            g.fillRoundedRectangle (badge, 12.f);
            g.setColour (hot);
            g.setFont (caps (14.f, true, 0.16f));
            g.drawText (pr.converted ? "CONV" : "FST", badge.toNearestInt(), juce::Justification::centred);
        }
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (row >= 0 && row < (int) mine.size()) proc.presets.load (mine[(size_t) row]);
    }

    InsomniaProcessor& proc;
    juce::TextButton chooseFiles, chooseFolder, loadBtn, saveBtn, deleteBtn, folderBtn;
    juce::ComboBox bankBox;
    juce::TextEditor log;
    juce::ListBox list;
    std::vector<Preset> mine;
    juce::Rectangle<int> dropZone, bankLabel, logLabel, libLabel, note;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragOver = false;
};

} // namespace ins
