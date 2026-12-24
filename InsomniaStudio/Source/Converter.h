#pragma once
#include <juce_core/juce_core.h>
#include <memory>

namespace ins
{
// Result of trying to turn a preset / state file of ANOTHER plug-in into an Insomnia Studio chain.
struct ConvertResult
{
    std::unique_ptr<juce::XmlElement> state;   // an INSOMNIA_STUDIO state (version 2), or null when nothing could be mapped
    juce::StringArray report;                  // lines for the import log (first line = summary)
    juce::String diagnostics;                  // technical description of the file; only filled when conversion failed
    juce::String sourceHint;                   // name of the original plug-in when the file reveals it
    int found = 0;                             // settings (name + number) that could be read from the file
    int mapped = 0;                            // settings that were carried over into the chain
};

// Looks inside an arbitrary preset file (FL Studio .fst, .fxp / .fxb, .vstpreset, XML, JSON, text ...)
// for readable, NAMED settings and maps the ones it understands (threshold, ratio, decay, band gains ...)
// onto Insomnia effects.
//
// What it can do:   read settings that are stored as XML, JSON, "name = value" text, JUCE binary XML,
//                   optionally inside gzip / zlib / base64 / UTF-16 wrappers or FXP / FXB / .vstpreset containers.
// What it cannot do: decode settings that a plug-in keeps in a private binary layout, or lists of parameters
//                   without names (plain FXP programs). In that case `state` stays null and `diagnostics` explains
//                   what was found, so the format can be added later.
ConvertResult convertForeignPreset (const void* data, size_t size, const juce::String& fileName);

// Turns arbitrary bytes into a VALID juce::String (invalid UTF-8 sequences become '?', NULs become spaces).
// juce::String::fromUTF8 on unchecked binary data builds a malformed string and can corrupt memory, so every
// piece of file data that becomes text must go through this.
juce::String safeUtf8String (const char* data, size_t size);

} // namespace ins
