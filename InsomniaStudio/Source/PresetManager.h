#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <vector>

namespace ins
{
class InsomniaProcessor;

struct Preset
{
    juce::String id;          // "f:<name>" for factory, "u:<file name>" for user presets
    juce::String name;
    juce::String bank;        // "Main Vocals", "Adlibs" or "My presets"
    bool factory = false;
    int factoryIndex = -1;
    juce::File file;          // user presets only
    bool fromFst = false;     // created by importing an FL Studio .fst file (or another plug-in's preset)
    bool converted = false;   // ... and its settings were converted from another plug-in
    juce::String sourceName;  // original .fst file name
};

// Keeps the factory + user preset library, favourites, saving and .fst import.
//
// User data lives in  <AppData>/Insomnia Studio/ :
//     Presets/        *.insomnia   (the saved presets, XML)
//     ImportedFST/    copies of every .fst file that was imported
//     favorites.txt
class PresetManager
{
public:
    explicit PresetManager (InsomniaProcessor& owner);

    static juce::File getUserDir();
    static juce::File getPresetDir()  { return getUserDir().getChildFile ("Presets"); }
    static juce::File getFstDir()     { return getUserDir().getChildFile ("ImportedFST"); }

    static const juce::StringArray& bankNames();   // All presets, Main Vocals, Adlibs, My presets, Favorites

    void rescan();
    const std::vector<Preset>& all() const { return library; }

    bool isFavorite (const juce::String& id) const { return favorites.contains (id); }
    void toggleFavorite (const juce::String& id);

    bool load (const Preset& p);
    bool saveCurrentAs (const juce::String& name, const juce::String& bank, juce::String& error);
    bool remove (const Preset& p);

    struct ImportReport
    {
        int imported = 0, failed = 0;
        juce::StringArray lines;
    };
    ImportReport importFstFiles (const juce::Array<juce::File>& files, const juce::String& bank = "My presets");
    ImportReport importFstFolder (const juce::File& folder, const juce::String& bank = "My presets");

    // Looks for a native Insomnia Studio state inside an .fst (or any binary) blob. Presets of other plug-ins go
    // through convertForeignPreset() (Converter.h) instead.
    static std::unique_ptr<juce::XmlElement> extractStateFromBinary (const void* data, size_t size);

    std::function<void()> onLibraryChanged;

private:
    juce::String uniqueName (const juce::String& wanted) const;
    void saveFavorites() const;

    InsomniaProcessor& processor;
    std::vector<Preset> library;
    juce::StringArray favorites;
};

} // namespace ins
