#include "PresetManager.h"
#include "PluginProcessor.h"
#include "FactoryPresets.h"
#include "Converter.h"

namespace ins
{
namespace
{
    const char* kStateTag = "INSOMNIA_STUDIO";

    // Plain substring search in a byte blob.
    int findBytes (const char* hay, size_t hayLen, const char* needle, size_t from = 0)
    {
        const size_t nl = std::strlen (needle);
        if (nl == 0 || hayLen < nl) return -1;
        for (size_t i = from; i + nl <= hayLen; ++i)
            if (hay[i] == needle[0] && std::memcmp (hay + i, needle, nl) == 0)
                return (int) i;
        return -1;
    }
}

PresetManager::PresetManager (InsomniaProcessor& owner) : processor (owner)
{
    getPresetDir().createDirectory();
    getFstDir().createDirectory();

    auto favFile = getUserDir().getChildFile ("favorites.txt");
    if (favFile.existsAsFile())
        favorites.addLines (favFile.loadFileAsString());
    favorites.removeEmptyStrings();

    rescan();
}

juce::File PresetManager::getUserDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Insomnia Studio");
}

const juce::StringArray& PresetManager::bankNames()
{
    static const juce::StringArray names { "All presets", "Main Vocals", "Adlibs", "My presets", "Favorites" };
    return names;
}

void PresetManager::rescan()
{
    library.clear();

    const auto& factory = getFactoryPresets();
    for (int i = 0; i < (int) factory.size(); ++i)
    {
        Preset p;
        p.id = "f:" + juce::String (factory[(size_t) i].name);
        p.name = factory[(size_t) i].name;
        p.bank = factory[(size_t) i].bank;
        p.factory = true;
        p.factoryIndex = i;
        library.push_back (p);
    }

    std::vector<Preset> user;
    for (const auto& f : getPresetDir().findChildFiles (juce::File::findFiles, false, "*.insomnia"))
    {
        if (auto xml = juce::XmlDocument::parse (f))
        {
            if (! xml->hasTagName (kStateTag)) continue;
            Preset p;
            p.id = "u:" + f.getFileName();
            p.name = xml->getStringAttribute ("presetName", f.getFileNameWithoutExtension());
            p.bank = xml->getStringAttribute ("presetBank", "My presets");
            p.file = f;
            p.fromFst = xml->getStringAttribute ("presetOrigin") == "fst" || xml->getStringAttribute ("presetOrigin") == "converted";
            p.converted = xml->getStringAttribute ("presetOrigin") == "converted";
            p.sourceName = xml->getStringAttribute ("presetSource");
            user.push_back (p);
        }
    }
    std::sort (user.begin(), user.end(), [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });
    library.insert (library.end(), user.begin(), user.end());

    // forget favourites of presets that no longer exist
    juce::StringArray valid;
    for (auto& f : favorites)
        for (auto& p : library)
            if (p.id == f) { valid.add (f); break; }
    favorites = valid;

    if (onLibraryChanged) onLibraryChanged();
}

void PresetManager::saveFavorites() const
{
    getUserDir().getChildFile ("favorites.txt").replaceWithText (favorites.joinIntoString ("\n"));
}

void PresetManager::toggleFavorite (const juce::String& id)
{
    if (favorites.contains (id)) favorites.removeString (id);
    else                         favorites.add (id);
    saveFavorites();
    if (onLibraryChanged) onLibraryChanged();
}

bool PresetManager::load (const Preset& p)
{
    if (p.factory)
    {
        processor.applyFactoryPreset (p.factoryIndex);
        return true;
    }

    if (auto xml = juce::XmlDocument::parse (p.file))
        return processor.applyStateXml (*xml);

    return false;
}

juce::String PresetManager::uniqueName (const juce::String& wanted) const
{
    auto exists = [this] (const juce::String& n)
    {
        for (auto& p : library)
            if (! p.factory && p.name.equalsIgnoreCase (n)) return true;
        return false;
    };
    if (! exists (wanted)) return wanted;
    for (int i = 2; i < 1000; ++i)
        if (! exists (wanted + " " + juce::String (i)))
            return wanted + " " + juce::String (i);
    return wanted;
}

bool PresetManager::saveCurrentAs (const juce::String& nameIn, const juce::String& bankIn, juce::String& error)
{
    const auto name = nameIn.trim();
    if (name.isEmpty()) { error = "Please type a name for the preset."; return false; }

    auto bank = bankIn;
    if (bank != "Main Vocals" && bank != "Adlibs") bank = "My presets";

    // saving over an existing user preset with the same name replaces it
    juce::File target = getPresetDir().getChildFile (juce::File::createLegalFileName (name) + ".insomnia");

    auto xml = processor.createStateXml();
    if (xml == nullptr) { error = "Could not read the current plugin state."; return false; }
    xml->setAttribute ("presetName", name);
    xml->setAttribute ("presetBank", bank);

    if (! getPresetDir().createDirectory().wasOk() || ! target.replaceWithText (xml->toString()))
    {
        error = "Could not write " + target.getFullPathName();
        return false;
    }

    processor.setPresetName (name);
    rescan();
    return true;
}

bool PresetManager::remove (const Preset& p)
{
    if (p.factory) return false;
    const bool ok = p.file.deleteFile();
    favorites.removeString (p.id);
    saveFavorites();
    rescan();
    return ok;
}

namespace
{
    std::unique_ptr<juce::XmlElement> scanForState (const char* bytes, size_t size, int depth);

    int stdBase64Value (char c)
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    }

    // RFC 4648 base64 (JUCE's own base64 uses a different alphabet, so it is tried separately).
    bool decodeStdBase64 (const char* s, size_t n, juce::MemoryBlock& out)
    {
        juce::MemoryOutputStream os (out, false);
        uint32_t acc = 0; int bits = 0;
        for (size_t i = 0; i < n; ++i)
        {
            if (s[i] == '=') break;
            const int v = stdBase64Value (s[i]);
            if (v < 0) return false;
            acc = (acc << 6) | (uint32_t) v; bits += 6;
            if (bits >= 8) { bits -= 8; os.writeByte ((char) ((acc >> bits) & 0xff)); }
        }
        return out.getSize() > 0;
    }

    std::unique_ptr<juce::XmlElement> scanForState (const char* bytes, size_t size, int depth)
    {
        if (bytes == nullptr || size < 16) return nullptr;

        auto valid = [] (std::unique_ptr<juce::XmlElement> x) -> std::unique_ptr<juce::XmlElement>
        {
            return (x != nullptr && x->hasTagName (kStateTag)) ? std::move (x) : nullptr;
        };

        // 1) the state is stored as plain XML text somewhere inside the data
        const int start = findBytes (bytes, size, "<INSOMNIA_STUDIO");
        if (start >= 0)
        {
            const char* closeTag = "</INSOMNIA_STUDIO>";
            const int end = findBytes (bytes, size, closeTag, (size_t) start);
            const size_t stop = end >= 0 ? (size_t) end + std::strlen (closeTag) : size;
            auto text = safeUtf8String (bytes + start, stop - (size_t) start);
            if (auto xml = valid (juce::XmlDocument::parse (text)))
                return xml;
        }

        // 2) JUCE's binary XML wrapper ("VC2!" magic) at any offset
        for (size_t off = 0; off + 8 < size; ++off)
            if (bytes[off] == 'V' && bytes[off + 1] == 'C' && bytes[off + 2] == '2' && bytes[off + 3] == '!')
                if (auto xml = valid (juce::AudioProcessor::getXmlFromBinary (bytes + off, (int) (size - off))))
                    return xml;

        // 3) hosts sometimes wrap plugin state in base64: decode long base64-looking runs and look again
        if (depth < 2 && size < 16u * 1024u * 1024u)
        {
            auto isB64 = [] (char c) { return std::isalnum ((unsigned char) c) || c == '+' || c == '/' || c == '=' || c == '.'; };
            size_t i = 0;
            while (i < size)
            {
                if (! isB64 (bytes[i])) { ++i; continue; }
                size_t j = i;
                while (j < size && isB64 (bytes[j])) ++j;
                if (j - i >= 64)
                {
                    juce::MemoryBlock decoded;
                    if (decodeStdBase64 (bytes + i, j - i, decoded))
                        if (auto xml = scanForState (static_cast<const char*> (decoded.getData()), decoded.getSize(), depth + 1))
                            return xml;

                    juce::MemoryBlock decoded2;
                    juce::MemoryOutputStream os (decoded2, false);
                    if (juce::Base64::convertFromBase64 (os, juce::String::fromUTF8 (bytes + i, (int) (j - i))))
                        if (auto xml = scanForState (static_cast<const char*> (decoded2.getData()), decoded2.getSize(), depth + 1))
                            return xml;
                }
                i = j;
            }
        }
        return nullptr;
    }
}

std::unique_ptr<juce::XmlElement> PresetManager::extractStateFromBinary (const void* data, size_t size)
{
    return scanForState (static_cast<const char*> (data), size, 0);
}

PresetManager::ImportReport PresetManager::importFstFiles (const juce::Array<juce::File>& files, const juce::String& bank)
{
    ImportReport report;
    getPresetDir().createDirectory();
    getFstDir().createDirectory();

    for (const auto& f : files)
    {
        if (! f.existsAsFile())
        {
            ++report.failed;
            report.lines.add (f.getFileName() + ": file not found");
            continue;
        }

        juce::MemoryBlock data;
        if (! f.loadFileAsData (data) || data.getSize() == 0)
        {
            ++report.failed;
            report.lines.add (f.getFileName() + ": could not read the file");
            continue;
        }

        bool converted = false;
        auto xml = extractStateFromBinary (data.getData(), data.getSize());
        juce::StringArray convertLines;
        if (xml == nullptr)
        {
            // not an Insomnia preset: try to read the settings of another plug-in and map them onto our effects
            auto conv = convertForeignPreset (data.getData(), data.getSize(), f.getFileName());
            if (conv.state == nullptr)
            {
                ++report.failed;
                report.lines.addArray (conv.report);
                if (conv.diagnostics.isNotEmpty())
                {
                    const auto diag = getFstDir().getChildFile (f.getFileNameWithoutExtension() + " - import report.txt");
                    if (diag.replaceWithText ("Insomnia Studio - import report for " + f.getFileName() + "\n\n" + conv.diagnostics))
                        report.lines.add ("    A technical report was saved to: " + diag.getFullPathName()
                                          + "  (send it, together with the original file, to have a dedicated converter added)");
                }
                continue;
            }
            xml = std::move (conv.state);
            convertLines = conv.report;
            converted = true;
        }

        const auto name = uniqueName (f.getFileNameWithoutExtension());
        xml->setAttribute ("presetName", name);
        xml->setAttribute ("presetBank", bank == "Main Vocals" || bank == "Adlibs" ? bank : juce::String ("My presets"));
        xml->setAttribute ("presetOrigin", converted ? "converted" : "fst");
        xml->setAttribute ("presetSource", f.getFileName());

        const auto target = getPresetDir().getChildFile (juce::File::createLegalFileName (name) + ".insomnia");
        if (! target.replaceWithText (xml->toString()))
        {
            ++report.failed;
            report.lines.add (f.getFileName() + ": could not save to the preset library");
            continue;
        }

        // keep a copy of the original .fst next to the library
        auto copy = getFstDir().getChildFile (f.getFileName());
        if (copy != f) f.copyFileTo (copy);

        ++report.imported;
        if (converted)
        {
            report.lines.add (f.getFileName() + ": converted and saved as \"" + name + "\"");
            report.lines.addArray (convertLines);
        }
        else
            report.lines.add (f.getFileName() + ": imported as \"" + name + "\"");
        library.push_back ({});                 // placeholder so uniqueName sees it during a batch import
        library.back().name = name;
    }

    rescan();
    return report;
}

PresetManager::ImportReport PresetManager::importFstFolder (const juce::File& folder, const juce::String& bank)
{
    juce::Array<juce::File> files;
    for (const auto& f : folder.findChildFiles (juce::File::findFiles, true, "*.fst;*.fxp;*.fxb;*.vstpreset;*.insomnia;*.xml;*.json"))
        files.add (f);

    if (files.isEmpty())
    {
        ImportReport r;
        r.lines.add ("No preset files (.fst, .fxp, .fxb, .vstpreset ...) found in " + folder.getFileName());
        return r;
    }
    return importFstFiles (files, bank);
}

} // namespace ins
