#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "FxSpec.h"
#include "Effects.h"
#include "FactoryPresets.h"
#include "PresetManager.h"

namespace ins
{
class InsomniaProcessor;

// Generic slot parameter: stored 0..1, shown to the host in real units according
// to whatever effect type the slot currently holds.
class SlotParam : public juce::AudioParameterFloat
{
public:
    SlotParam (const juce::ParameterID& id, int slot, int index, InsomniaProcessor& owner);

    juce::String getName (int maximumStringLength) const override;
    juce::String getText (float normalisedValue, int maximumStringLength) const override;
    float getValueForText (const juce::String& text) const override;

private:
    int slotIndex, paramIndex;
    InsomniaProcessor& proc;
};

class InsomniaProcessor : public juce::AudioProcessor,
                          private juce::AsyncUpdater,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    InsomniaProcessor();
    ~InsomniaProcessor() override;

    // --- AudioProcessor ------------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // host-side bypass: audio passes, limiter latency is kept

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Insomnia Studio"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- state / presets -----------------------------------------------------
    std::unique_ptr<juce::XmlElement> createStateXml();
    bool applyStateXml (const juce::XmlElement& xml);
    void applyFactoryPreset (int index);
    juce::String getPresetName() const;
    void setPresetName (const juce::String& name);

    // --- slot helpers (message thread) -----------------------------------------
    int   getSlotType (int slot) const;
    bool  isSlotOn (int slot) const;
    void  setSlotType (int slot, int type);
    void  setSlotOn (int slot, bool on);
    void  moveSlot (int from, int to);
    float getRealParam (int slot, int k) const;
    void  setRealParam (int slot, int k, float realValue);

    // --- EQ solo / audition (monitoring only, never saved) -------------------------------------
    //   mode 0 = off, 1 = play the region of one band, 2 = free band-pass at freq / q
    void setEqSolo (int slot, int mode, int band, float freq = 1000.f, float q = 2.f);
    int  getEqSoloMode (int slot) const;
    int  getEqSoloBand (int slot) const;
    float getEqSoloFreq (int slot) const;
    float getEqSoloQ (int slot) const;
    void clearAllSolos();

    // --- convolver impulse responses --------------------------------------------
    juce::String loadIRFromFile (int slot, const juce::File& file);   // returns "" on success, else an error
    void useDefaultIR (int slot);
    juce::String getIRName (int slot) const;
    std::vector<float> getIRPreview (int slot, int points) const;   // peak envelope 0..1, for the UI (mirrored when Reverse is on)
    bool isReverseOn (int slot) const;

    // --- metering -------------------------------------------------------------
    std::atomic<float> inPeak { 0.f }, outPeak { 0.f };
    float getSlotMeter (int slot) const { return slotMeter[(size_t) slot].load(); }

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets;

    static juce::String typeId (int slot) { return "s" + juce::String (slot + 1) + "_type"; }
    static juce::String onId   (int slot) { return "s" + juce::String (slot + 1) + "_on"; }
    static juce::String paramId (int slot, int k) { return "s" + juce::String (slot + 1) + "_p" + juce::String (k); }
    static constexpr int kStateVersion = 2;

private:
    struct Slot
    {
        std::array<std::unique_ptr<Effect>, kNumTypes> fx;
        ConvolverFx* conv = nullptr;
        DynEQFx* eq = nullptr;
        LimiterFx* limiter = nullptr;
    };

    struct SlotSnapshot
    {
        float type = 0.f, on = 0.f;
        float p[kMaxParams] {};
        juce::MemoryBlock ir;
        juce::String irName;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (InsomniaProcessor&);
    void handleAsyncUpdate() override;
    void parameterChanged (const juce::String& id, float newValue) override;
    void ensureConvolverIRs();
    int  wantedLatency() const;
    void updateLatency();
    static void normaliseState (juce::ValueTree& tree);       // version migration + fill in anything missing
    bool loadIRData (int slot, const juce::MemoryBlock& data, juce::String& error);
    void setNorm (const juce::String& id, float norm);
    SlotSnapshot captureSlot (int slot) const;
    void applySlot (int slot, const SlotSnapshot& s);

    juce::dsp::ConvolutionMessageQueue convQueue;
    std::array<Slot, kNumSlots> slots;

    std::array<std::atomic<float>*, kNumSlots> typeRaw {}, onRaw {};
    std::array<std::array<std::atomic<float>*, kMaxParams>, kNumSlots> pRaw {};
    std::atomic<float>* inGainRaw = nullptr;
    std::atomic<float>* outGainRaw = nullptr;
    std::atomic<float>* bypassRaw = nullptr;

    std::array<std::atomic<float>, kNumSlots> slotMeter;
    std::array<int, kNumSlots> lastType {};
    std::array<bool, kNumSlots> lastActive {};
    std::array<std::atomic<bool>, kNumSlots> convReady;
    std::array<juce::MemoryBlock, kNumSlots> irData;
    std::array<juce::String, kNumSlots> irName;
    std::array<bool, kNumSlots> irReversed {};
    std::array<int, kNumSlots> lastSeenType {};
    std::atomic<int> reportedLatency { 0 };

    double currentSampleRate = 44100.0;
    int maxBlock = 512;
    float lastInGain = 1.f, lastOutGain = 1.f;
    FxContext ctx;
    float realParams[kMaxParams] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InsomniaProcessor)
};

} // namespace ins
