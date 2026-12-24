// Renders the editor to PNG files (no host or display needed).
//   InsomniaSnapshot <output-folder>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "UI/ImportPanel.h"
#include "UI/Theme.h"
#include <cstdio>

using namespace ins;

static juce::Component* findByText (juce::Component* root, const juce::String& text)
{
    for (auto* c : root->getChildren())
    {
        if (auto* b = dynamic_cast<juce::Button*> (c))
            if (b->getButtonText() == text) return b;
        if (auto* f = findByText (c, text)) return f;
    }
    return nullptr;
}

static juce::Component* findByName (juce::Component* root, const juce::String& name)
{
    for (auto* c : root->getChildren())
    {
        if (c->getName() == name) return c;
        if (auto* f = findByName (c, name)) return f;
    }
    return nullptr;
}

static void pump (int ms = 150) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static void snap (juce::Component& ed, const juce::File& dir, const juce::String& name)
{
    pump (120);
    auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    auto f = dir.getChildFile (name + ".png");
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (out.openedOk()) png.writeImageToStream (img, out);
    std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
}

static void click (juce::Component& ed, const juce::String& text)
{
    if (auto* c = findByText (&ed, text)) static_cast<juce::Button*> (c)->triggerClick();
    else std::printf ("  (no button '%s')\n", text.toRawUTF8());
    pump (80);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File dir = argc > 1 ? juce::File (argv[1]) : juce::File::getCurrentWorkingDirectory();
    dir.createDirectory();

    InsomniaProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (InsomniaEditor::kBaseW, InsomniaEditor::kBaseH);
    ed->setVisible (true);
    theme::setScheme (0);                   // default look: black / midnight blue / baby blue
    pump (200);

    // Midnight Main: EQ, de-esser, compressor, reverb, delay
    proc.applyFactoryPreset (1);
    pump (200);
    click (*ed, "Advanced");
    snap (*ed, dir, "01_advanced_eq");

    // EQ with a band soloed (what you see while you listen to one band)
    click (*ed, "5");                       // select band 5 ...
    click (*ed, "Solo band");               // ... and listen to it on its own
    pump (300);
    snap (*ed, dir, "01b_eq_solo_band");
    click (*ed, "Solo band");
    proc.setEqSolo (0, 2, 0, 3200.f, 4.f);
    pump (300);
    snap (*ed, dir, "01c_eq_audition");
    proc.clearAllSolos();

    // each other effect in slot 1
    struct Fx { int type; const char* file; };
    const Fx list[] = { { kCompressor, "02_compressor" }, { kDeEsser, "03_deesser" }, { kReverb, "04_reverb" },
                        { kFlanger, "05_flanger" }, { kConvolver, "06_convolver" }, { kDelay, "07_delay" },
                        { kNoiseGate, "07b_noise_gate" }, { kChorus, "07c_chorus" }, { kLimiter, "07d_limiter" } };
    for (auto& f : list)
    {
        proc.setSlotType (0, f.type);
        pump (250);
        snap (*ed, dir, f.file);
    }

    // convolver with the waveform reversed
    proc.setSlotType (0, kConvolver);
    proc.setRealParam (0, idx::Conv::Reverse, 1.f);
    pump (400);
    snap (*ed, dir, "07e_convolver_reversed");

    proc.setSlotType (0, kEmpty);
    pump (250);
    snap (*ed, dir, "08_empty_slot");

    proc.applyFactoryPreset (1);
    pump (250);
    click (*ed, "Simple");
    snap (*ed, dir, "09_simple");

    // import tab: a preset from another plug-in gets converted
    {
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("insomnia_snapshot_import");
        tmp.deleteRecursively(); tmp.createDirectory();
        auto f = tmp.getChildFile ("Other Plugin Vocal.fst");
        const juce::String xml = "<?xml version=\"1.0\"?><PARAMS><PARAM id=\"comp_threshold\" value=\"-22\"/><PARAM id=\"comp_ratio\" value=\"4\"/>"
                                 "<PARAM id=\"comp_attack\" value=\"10\"/><PARAM id=\"comp_release\" value=\"120\"/>"
                                 "<PARAM id=\"reverb_decay\" value=\"2.2\"/><PARAM id=\"reverb_mix\" value=\"0.2\"/>"
                                 "<PARAM id=\"eq_band1_freq\" value=\"90\"/><PARAM id=\"eq_band1_gain\" value=\"-5\"/>"
                                 "<PARAM id=\"eq_band2_freq\" value=\"3200\"/><PARAM id=\"eq_band2_gain\" value=\"3\"/>"
                                 "<PARAM id=\"master_volume\" value=\"0.7\"/></PARAMS>";
        juce::MemoryBlock fst; fst.append ("FLhd....", 8); fst.append (xml.toRawUTF8(), xml.getNumBytesAsUTF8());
        f.replaceWithData (fst.getData(), fst.getSize());
        auto junk = tmp.getChildFile ("Private Format.fst");
        juce::MemoryBlock j; j.setSize (3000); juce::Random rr (9); for (size_t i = 0; i < 3000; ++i) j[i] = (char) rr.nextInt (256);
        junk.replaceWithData (j.getData(), j.getSize());
        click (*ed, "Import");
        if (auto* ip = dynamic_cast<ImportPanel*> (findByName (ed.get(), "importPanel"))) ip->importFiles ({ f, junk });
        snap (*ed, dir, "10_import");
        for (auto& p : proc.presets.all()) if (p.converted) { const Preset c = p; proc.presets.remove (c); break; }
        PresetManager::getFstDir().getChildFile ("Other Plugin Vocal.fst").deleteFile();
        PresetManager::getFstDir().getChildFile ("Private Format - import report.txt").deleteFile();
        tmp.deleteRecursively();
    }

    click (*ed, "Advanced");
    if (auto* sel = findByName (ed.get(), "preset")) static_cast<juce::Button*> (sel)->triggerClick();
    pump (200);
    snap (*ed, dir, "11_preset_browser");

    // the same screens in other colour schemes (the Colours button in the header switches them live)
    // close the browser (its overlay is the last child), back to the Advanced tab
    if (auto* ov = findByName (ed.get(), "overlay")) ov->setVisible (false);
    click (*ed, "Advanced");
    pump (200);
    proc.applyFactoryPreset (1);
    pump (200);
    const int others[] = { 1, 2, 3, 4, 5, 6 };
    for (int sc : others)
    {
        theme::setScheme (sc);
        pump (250);
        snap (*ed, dir, "20_scheme_" + theme::schemeName (sc).toLowerCase());
        if (sc == 1)
        {
            proc.setSlotType (0, kCompressor);
            pump (250);
            snap (*ed, dir, "21_scheme_ember_compressor");
            proc.applyFactoryPreset (1);
            pump (200);
        }
    }
    theme::setCustomAccent (juce::Colour (0xffff4fa3));
    pump (250);
    snap (*ed, dir, "22_scheme_custom_pink");
    theme::setScheme (0);

    ed.reset();
    return 0;
}
