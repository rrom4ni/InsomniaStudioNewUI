#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/LookAndFeel.h"

namespace ins
{
class EditorContent;

class InsomniaEditor : public juce::AudioProcessorEditor
{
public:
    explicit InsomniaEditor (InsomniaProcessor&);
    ~InsomniaEditor() override;

    void resized() override;

    static constexpr int kBaseW = 1280, kBaseH = 720;      // default window size (16:9); the interface scales from 1600 x 900

private:
    InsomniaLookAndFeel laf;
    std::unique_ptr<EditorContent> content;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InsomniaEditor)
};

} // namespace ins
