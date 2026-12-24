#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <map>

namespace ins
{
// =============================================================================
//  SlotParam
// =============================================================================
SlotParam::SlotParam (const juce::ParameterID& id, int slot, int index, InsomniaProcessor& owner)
    : juce::AudioParameterFloat (id,
                                 "Slot " + juce::String (slot + 1) + " Param " + juce::String (index + 1),
                                 juce::NormalisableRange<float> (0.f, 1.f), 0.5f),
      slotIndex (slot), paramIndex (index), proc (owner)
{
}

juce::String SlotParam::getName (int maximumStringLength) const
{
    const int t = proc.getSlotType (slotIndex);
    const auto& specs = specsFor (t);
    juce::String n = "Slot " + juce::String (slotIndex + 1) + " ";
    if (t != kEmpty && paramIndex < (int) specs.size())
        n += juce::String (fxShortName (t)) + " " + specs[(size_t) paramIndex].name;
    else
        n += "Param " + juce::String (paramIndex + 1);
    return maximumStringLength > 0 ? n.substring (0, maximumStringLength) : n;
}

juce::String SlotParam::getText (float normalisedValue, int maximumStringLength) const
{
    const int t = proc.getSlotType (slotIndex);
    const auto& specs = specsFor (t);
    juce::String s;
    if (t != kEmpty && paramIndex < (int) specs.size())
    {
        const auto& sp = specs[(size_t) paramIndex];
        s = formatValue (sp, toReal (sp, normalisedValue));
    }
    else
        s = juce::String (juce::roundToInt (normalisedValue * 100.f)) + "%";
    return maximumStringLength > 0 ? s.substring (0, maximumStringLength) : s;
}

float SlotParam::getValueForText (const juce::String& text) const
{
    const int t = proc.getSlotType (slotIndex);
    const auto& specs = specsFor (t);
    if (t != kEmpty && paramIndex < (int) specs.size())
    {
        const auto& sp = specs[(size_t) paramIndex];
        return toNorm (sp, parseValue (sp, text, toReal (sp, get())));
    }
    return juce::jlimit (0.f, 1.f, text.getFloatValue() * 0.01f);
}

// =============================================================================
//  Processor
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout InsomniaProcessor::createLayout (InsomniaProcessor& self)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "in_gain", 1 }, "Input Gain",
                juce::NormalisableRange<float> (-24.f, 24.f, 0.01f), 0.f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "out_gain", 1 }, "Output Gain",
                juce::NormalisableRange<float> (-24.f, 24.f, 0.01f), 0.f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));

    juce::StringArray typeNames;
    for (int t = 0; t < kNumTypes; ++t) typeNames.add (fxName (t));

    for (int s = 0; s < kNumSlots; ++s)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { typeId (s), 1 },
                                                                  "Slot " + juce::String (s + 1) + " Type", typeNames, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { onId (s), 1 },
                                                                "Slot " + juce::String (s + 1) + " On", true));
        for (int k = 0; k < kMaxParams; ++k)
            layout.add (std::make_unique<SlotParam> (juce::ParameterID { paramId (s, k), 1 }, s, k, self));
    }
    return layout;
}

InsomniaProcessor::InsomniaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "INSOMNIA_STUDIO", createLayout (*this)),
      presets (*this)
{
    for (int s = 0; s < kNumSlots; ++s)
    {
        auto& fx = slots[(size_t) s].fx;
        fx[kDynEQ]      = std::make_unique<DynEQFx>();
        fx[kCompressor] = std::make_unique<CompressorFx>();
        fx[kDeEsser]    = std::make_unique<DeEsserFx>();
        fx[kReverb]     = std::make_unique<ReverbFx>();
        fx[kFlanger]    = std::make_unique<FlangerFx>();
        fx[kDelay]      = std::make_unique<DelayFx>();
        fx[kConvolver]  = std::make_unique<ConvolverFx> (convQueue);
        fx[kNoiseGate]  = std::make_unique<NoiseGateFx>();
        fx[kChorus]     = std::make_unique<ChorusFx>();
        fx[kLimiter]    = std::make_unique<LimiterFx>();
        slots[(size_t) s].conv    = static_cast<ConvolverFx*> (fx[kConvolver].get());
        slots[(size_t) s].eq      = static_cast<DynEQFx*> (fx[kDynEQ].get());
        slots[(size_t) s].limiter = static_cast<LimiterFx*> (fx[kLimiter].get());

        typeRaw[(size_t) s] = apvts.getRawParameterValue (typeId (s));
        onRaw[(size_t) s]   = apvts.getRawParameterValue (onId (s));
        for (int k = 0; k < kMaxParams; ++k)
            pRaw[(size_t) s][(size_t) k] = apvts.getRawParameterValue (paramId (s, k));

        slotMeter[(size_t) s].store (0.f);
        convReady[(size_t) s].store (false);
        lastType[(size_t) s] = -1;
        lastSeenType[(size_t) s] = -1;
        lastActive[(size_t) s] = false;
        irReversed[(size_t) s] = false;
        apvts.addParameterListener (paramId (s, idx::Conv::Reverse), this);
    }
    inGainRaw  = apvts.getRawParameterValue ("in_gain");
    outGainRaw = apvts.getRawParameterValue ("out_gain");
    bypassRaw  = apvts.getRawParameterValue ("bypass");

    applyFactoryPreset (0);
}

InsomniaProcessor::~InsomniaProcessor()
{
    for (int s = 0; s < kNumSlots; ++s)
        apvts.removeParameterListener (paramId (s, idx::Conv::Reverse), this);
    cancelPendingUpdate();
}

bool InsomniaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

void InsomniaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    maxBlock = std::max (samplesPerBlock, 512);
    ctx.sampleRate = sampleRate;

    for (int s = 0; s < kNumSlots; ++s)
    {
        for (auto& fx : slots[(size_t) s].fx)
            if (fx) fx->prepare (sampleRate, maxBlock);
        lastActive[(size_t) s] = false;
        lastType[(size_t) s] = -1;
        lastSeenType[(size_t) s] = -1;
    }

    lastInGain  = dbToGain (inGainRaw->load());
    lastOutGain = dbToGain (outGainRaw->load());
    ensureConvolverIRs();
    updateLatency();
}

void InsomniaProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // The host bypasses us: the audio passes straight through, but it is still delayed by the limiters' look-ahead,
    // so the latency we reported stays true and nothing jumps in time when the host toggles bypass.
    if (buffer.getNumChannels() < 2) return;
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int s = 0; s < kNumSlots; ++s)
        if (getSlotType (s) == kLimiter)
            slots[(size_t) s].limiter->processBypassed (l, r, buffer.getNumSamples());
}

void InsomniaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;

    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);

    auto peakOf = [&] { return std::max (buffer.getMagnitude (0, 0, n), buffer.getMagnitude (1, 0, n)); };

    if (bypassRaw->load() >= 0.5f)
    {
        const float pk = peakOf();
        inPeak.store (std::max (inPeak.load(), pk));
        outPeak.store (std::max (outPeak.load(), pk));
        for (auto& m : slotMeter) m.store (0.f);
        // limiters keep delaying the audio so the reported latency is the same whether or not we are bypassed
        for (int s = 0; s < kNumSlots; ++s)
            if (getSlotType (s) == kLimiter)
                slots[(size_t) s].limiter->processBypassed (l, r, n);
        return;
    }

    ctx.sampleRate = currentSampleRate;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                ctx.bpm = *bpm;

    // input gain
    const float inG = dbToGain (inGainRaw->load());
    buffer.applyGainRamp (0, 0, n, lastInGain, inG);
    buffer.applyGainRamp (1, 0, n, lastInGain, inG);
    lastInGain = inG;
    inPeak.store (std::max (inPeak.load(), peakOf()));

    // the chain
    bool needAsync = false;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto si = (size_t) s;
        const int type = (int) std::lround (typeRaw[si]->load());
        if (type != lastSeenType[si])
        {
            lastSeenType[si] = type;
            if (type == kLimiter) slots[si].limiter->clearDelay();     // do not replay old audio from a previous life of this slot
        }

        const bool active = onRaw[si]->load() >= 0.5f && type > kEmpty && type < kNumTypes;
        if (! active)
        {
            lastActive[si] = false;
            slotMeter[si].store (0.f);
            if (type == kLimiter)                                       // switched-off limiter still delays: constant latency
                slots[si].limiter->processBypassed (l, r, n);
            continue;
        }

        if (type == kConvolver && (! convReady[si].load() || irReversed[si] != isReverseOn (s)))
        {
            needAsync = true;
            if (! convReady[si].load()) continue;
        }

        auto* fx = slots[si].fx[(size_t) type].get();
        if (fx == nullptr) continue;

        if (! lastActive[si] || lastType[si] != type)
            fx->reset();
        lastActive[si] = true;
        lastType[si] = type;

        const auto& specs = specsFor (type);
        for (size_t k = 0; k < specs.size(); ++k)
            realParams[k] = toReal (specs[k], pRaw[si][k]->load());

        fx->process (l, r, n, realParams, ctx);
        slotMeter[si].store (fx->meter.load());
    }
    if (wantedLatency() != reportedLatency.load()) needAsync = true;
    if (needAsync) triggerAsyncUpdate();

    // output gain
    const float outG = dbToGain (outGainRaw->load());
    buffer.applyGainRamp (0, 0, n, lastOutGain, outG);
    buffer.applyGainRamp (1, 0, n, lastOutGain, outG);
    lastOutGain = outG;
    outPeak.store (std::max (outPeak.load(), peakOf()));
}

juce::AudioProcessorEditor* InsomniaProcessor::createEditor()
{
    return new InsomniaEditor (*this);
}

// =============================================================================
//  State
// =============================================================================
std::unique_ptr<juce::XmlElement> InsomniaProcessor::createStateXml()
{
    auto tree = apvts.copyState();
    for (int i = tree.getNumChildren(); --i >= 0;)
        if (tree.getChild (i).hasType ("IR"))
            tree.removeChild (i, nullptr);

    for (int s = 0; s < kNumSlots; ++s)
    {
        if (irData[(size_t) s].getSize() == 0) continue;
        juce::ValueTree ir ("IR");
        ir.setProperty ("slot", s, nullptr);
        ir.setProperty ("name", irName[(size_t) s], nullptr);
        ir.setProperty ("data", juce::Base64::toBase64 (irData[(size_t) s].getData(), irData[(size_t) s].getSize()), nullptr);
        tree.appendChild (ir, nullptr);
    }
    tree.setProperty ("ver", kStateVersion, nullptr);
    normaliseState (tree);                       // every saved state is complete, so it never depends on what was loaded before
    return tree.createXml();
}

// Brings any saved state up to the current layout:
//   v1 (4-band EQ, 20 params per slot)  ->  v2 (7-band EQ, 32 params per slot)
// and adds every parameter the file does not mention with its default value.
void InsomniaProcessor::normaliseState (juce::ValueTree& tree)
{
    const int ver = tree.getProperty ("ver", 1);
    static const juce::Identifier idProp ("id"), valueProp ("value"), paramType ("PARAM");

    std::map<juce::String, juce::ValueTree> byId;
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto c = tree.getChild (i);
        if (c.hasType (paramType)) byId[c.getProperty (idProp).toString()] = c;
    }

    auto get = [&] (const juce::String& id, float& out) -> bool
    {
        auto it = byId.find (id);
        if (it == byId.end()) return false;
        out = (float) (double) it->second.getProperty (valueProp);
        return true;
    };
    auto put = [&] (const juce::String& id, float v)
    {
        auto it = byId.find (id);
        if (it != byId.end()) { it->second.setProperty (valueProp, v, nullptr); return; }
        juce::ValueTree n (paramType);
        n.setProperty (idProp, id, nullptr);
        n.setProperty (valueProp, v, nullptr);
        tree.appendChild (n, nullptr);
        byId[id] = n;
    };

    if (ver < 2)
    {
        // old band b (0..3) -> new band 0, 2, 4, 6;  old Thr/Atk/Rel/Out (16..19) -> new 28..31.
        // The value ranges of those parameters did not change, so the stored 0..1 values carry over unchanged.
        for (int s = 0; s < kNumSlots; ++s)
        {
            float typeV = 0.f;
            if (! get (typeId (s), typeV) || (int) std::lround (typeV) != kDynEQ) continue;

            float old[20];
            bool have[20];
            for (int k = 0; k < 20; ++k) have[k] = get (paramId (s, k), old[k]);

            for (int k = 0; k < kMaxParams; ++k)
                put (paramId (s, k), defaultNorm (kDynEQ, k));          // start from the new defaults

            for (int k = 0; k < 20; ++k)
            {
                if (! have[k]) continue;
                const int dst = k < 16 ? (k / 4) * 8 + (k % 4) : idx::EQ::Thr + (k - 16);
                put (paramId (s, dst), old[k]);
            }
        }
    }

    // anything still missing gets its default
    float v = 0.f;
    if (! get ("in_gain", v))  put ("in_gain", 0.f);
    if (! get ("out_gain", v)) put ("out_gain", 0.f);
    if (! get ("bypass", v))   put ("bypass", 0.f);

    for (int s = 0; s < kNumSlots; ++s)
    {
        float typeV = 0.f;
        if (! get (typeId (s), typeV)) { typeV = 0.f; put (typeId (s), 0.f); }
        const int type = juce::jlimit (0, kNumTypes - 1, (int) std::lround (typeV));
        if (! get (onId (s), v)) put (onId (s), type == kEmpty ? 0.f : 1.f);
        for (int k = 0; k < kMaxParams; ++k)
            if (! get (paramId (s, k), v))
                put (paramId (s, k), defaultNorm (type, k));
    }
}

bool InsomniaProcessor::applyStateXml (const juce::XmlElement& xml)
{
    auto tree = juce::ValueTree::fromXml (xml);
    if (! tree.isValid() || ! tree.hasType (apvts.state.getType()))
        return false;

    std::array<juce::MemoryBlock, kNumSlots> irs;
    std::array<juce::String, kNumSlots> names;
    for (int i = tree.getNumChildren(); --i >= 0;)
    {
        auto c = tree.getChild (i);
        if (! c.hasType ("IR")) continue;
        const int slot = c.getProperty ("slot", -1);
        if (slot >= 0 && slot < kNumSlots)
        {
            juce::MemoryOutputStream out (irs[(size_t) slot], false);
            if (juce::Base64::convertFromBase64 (out, c.getProperty ("data").toString()))
                names[(size_t) slot] = c.getProperty ("name").toString();
            else
                irs[(size_t) slot].reset();
        }
        tree.removeChild (i, nullptr);
    }

    // Start from defaults so a preset that omits something never inherits the previous chain.
    for (int s = 0; s < kNumSlots; ++s)
        irData[(size_t) s].reset(), irName[(size_t) s] = {}, convReady[(size_t) s].store (false);

    normaliseState (tree);
    clearAllSolos();
    apvts.replaceState (tree);

    for (int s = 0; s < kNumSlots; ++s)
    {
        irData[(size_t) s] = irs[(size_t) s];
        irName[(size_t) s] = names[(size_t) s];
    }
    ensureConvolverIRs();
    updateLatency();
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
    return true;
}

void InsomniaProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createStateXml())
        copyXmlToBinary (*xml, destData);
}

void InsomniaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        applyStateXml (*xml);
    else if (auto txt = juce::XmlDocument::parse (juce::String::fromUTF8 (static_cast<const char*> (data), sizeInBytes)))
        applyStateXml (*txt);
}

juce::String InsomniaProcessor::getPresetName() const
{
    return apvts.state.getProperty ("presetName", "Init Chain").toString();
}

void InsomniaProcessor::setPresetName (const juce::String& name)
{
    apvts.state.setProperty ("presetName", name, nullptr);
}

void InsomniaProcessor::applyFactoryPreset (int index)
{
    const auto& all = getFactoryPresets();
    if (index < 0 || index >= (int) all.size()) return;
    const auto& fp = all[(size_t) index];

    for (int s = 0; s < kNumSlots; ++s)
        irData[(size_t) s].reset(), irName[(size_t) s] = {}, convReady[(size_t) s].store (false);

    for (int s = 0; s < kNumSlots; ++s)
    {
        if (s < (int) fp.slots.size())
        {
            const auto& init = fp.slots[(size_t) s];
            setSlotType (s, init.type);
            for (auto& kv : init.values)
                setRealParam (s, kv.first, kv.second);
            setSlotOn (s, init.on);
        }
        else
            setSlotType (s, kEmpty);
    }

    setNorm ("in_gain", apvts.getParameter ("in_gain")->convertTo0to1 (0.f));
    setNorm ("out_gain", apvts.getParameter ("out_gain")->convertTo0to1 (fp.outGainDb));
    setNorm ("bypass", 0.f);

    ensureConvolverIRs();
    updateLatency();
    setPresetName (fp.name);
}

// =============================================================================
//  Slot helpers
// =============================================================================
void InsomniaProcessor::setNorm (const juce::String& id, float norm)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (juce::jlimit (0.f, 1.f, norm));
}

int InsomniaProcessor::getSlotType (int slot) const
{
    if (slot < 0 || slot >= kNumSlots || typeRaw[(size_t) slot] == nullptr) return kEmpty;
    return juce::jlimit (0, kNumTypes - 1, (int) std::lround (typeRaw[(size_t) slot]->load()));
}

bool InsomniaProcessor::isSlotOn (int slot) const
{
    return onRaw[(size_t) slot] != nullptr && onRaw[(size_t) slot]->load() >= 0.5f;
}

void InsomniaProcessor::setSlotType (int slot, int type)
{
    type = juce::jlimit (0, kNumTypes - 1, type);
    clearAllSolos();
    const auto& specs = specsFor (type);
    for (int k = 0; k < kMaxParams; ++k)
        setNorm (paramId (slot, k), k < (int) specs.size() ? toNorm (specs[(size_t) k], specs[(size_t) k].defV) : 0.f);

    setNorm (typeId (slot), (float) type / (float) (kNumTypes - 1));
    setNorm (onId (slot), type == kEmpty ? 0.f : 1.f);

    if (type == kConvolver) ensureConvolverIRs();
    updateLatency();
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void InsomniaProcessor::setSlotOn (int slot, bool on)
{
    setNorm (onId (slot), on ? 1.f : 0.f);
}

float InsomniaProcessor::getRealParam (int slot, int k) const
{
    const int t = getSlotType (slot);
    const auto& specs = specsFor (t);
    if (k < 0 || k >= (int) specs.size() || pRaw[(size_t) slot][(size_t) k] == nullptr) return 0.f;
    return toReal (specs[(size_t) k], pRaw[(size_t) slot][(size_t) k]->load());
}

void InsomniaProcessor::setRealParam (int slot, int k, float realValue)
{
    const auto& specs = specsFor (getSlotType (slot));
    if (k < 0 || k >= (int) specs.size()) return;
    setNorm (paramId (slot, k), toNorm (specs[(size_t) k], realValue));
}

InsomniaProcessor::SlotSnapshot InsomniaProcessor::captureSlot (int slot) const
{
    SlotSnapshot s;
    s.type = apvts.getParameter (typeId (slot))->getValue();
    s.on   = apvts.getParameter (onId (slot))->getValue();
    for (int k = 0; k < kMaxParams; ++k)
        s.p[k] = apvts.getParameter (paramId (slot, k))->getValue();
    s.ir = irData[(size_t) slot];
    s.irName = irName[(size_t) slot];
    return s;
}

void InsomniaProcessor::applySlot (int slot, const SlotSnapshot& s)
{
    for (int k = 0; k < kMaxParams; ++k)
        apvts.getParameter (paramId (slot, k))->setValueNotifyingHost (s.p[k]);
    apvts.getParameter (typeId (slot))->setValueNotifyingHost (s.type);
    apvts.getParameter (onId (slot))->setValueNotifyingHost (s.on);
    irData[(size_t) slot] = s.ir;
    irName[(size_t) slot] = s.irName;
    convReady[(size_t) slot].store (false);
}

void InsomniaProcessor::moveSlot (int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= kNumSlots || to >= kNumSlots) return;

    std::vector<SlotSnapshot> snaps;
    for (int s = 0; s < kNumSlots; ++s) snaps.push_back (captureSlot (s));

    auto moved = snaps[(size_t) from];
    snaps.erase (snaps.begin() + from);
    snaps.insert (snaps.begin() + to, moved);

    clearAllSolos();
    for (int s = 0; s < kNumSlots; ++s) applySlot (s, snaps[(size_t) s]);
    ensureConvolverIRs();
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

// =============================================================================
//  Convolver IRs
// =============================================================================
bool InsomniaProcessor::loadIRData (int slot, const juce::MemoryBlock& data, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (
        fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (data.getData(), data.getSize(), false)));

    if (reader == nullptr)
    {
        error = "Could not decode this file. Use a WAV, AIFF or FLAC impulse response.";
        return false;
    }

    const int numCh = juce::jmin (2, (int) reader->numChannels);
    const juce::int64 maxLen = (juce::int64) (reader->sampleRate * 15.0);
    const int len = (int) juce::jmin (reader->lengthInSamples, maxLen);
    if (len < 16 || numCh < 1)
    {
        error = "This file is too short to be an impulse response.";
        return false;
    }

    juce::AudioBuffer<float> tmp (numCh, len), ir (2, len);
    reader->read (&tmp, 0, len, 0, true, numCh > 1);
    ir.copyFrom (0, 0, tmp, 0, 0, len);
    ir.copyFrom (1, 0, tmp, numCh > 1 ? 1 : 0, 0, len);

    const bool rev = isReverseOn (slot);
    if (rev)
        for (int ch = 0; ch < 2; ++ch)
            std::reverse (ir.getWritePointer (ch), ir.getWritePointer (ch) + len);
    irReversed[(size_t) slot] = rev;

    slots[(size_t) slot].conv->loadIR (std::move (ir), reader->sampleRate);
    return true;
}

juce::String InsomniaProcessor::loadIRFromFile (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= kNumSlots) return "Invalid slot.";
    if (! file.existsAsFile())         return "File not found.";
    if (file.getSize() > 10 * 1024 * 1024) return "That file is larger than 10 MB. Please use a shorter impulse response.";

    juce::MemoryBlock data;
    if (! file.loadFileAsData (data)) return "Could not read the file.";

    juce::String error;
    if (! loadIRData (slot, data, error)) return error;

    irData[(size_t) slot] = data;
    irName[(size_t) slot] = file.getFileName();
    convReady[(size_t) slot].store (true);
    return {};
}

void InsomniaProcessor::useDefaultIR (int slot)
{
    if (slot < 0 || slot >= kNumSlots) return;
    irData[(size_t) slot].reset();
    irName[(size_t) slot] = {};

    auto ir = makeDefaultIR();
    const bool rev = isReverseOn (slot);
    if (rev)
        for (int ch = 0; ch < ir.getNumChannels(); ++ch)
            std::reverse (ir.getWritePointer (ch), ir.getWritePointer (ch) + ir.getNumSamples());
    irReversed[(size_t) slot] = rev;

    slots[(size_t) slot].conv->loadIR (std::move (ir), 44100.0);
    convReady[(size_t) slot].store (true);
}

bool InsomniaProcessor::isReverseOn (int slot) const
{
    if (slot < 0 || slot >= kNumSlots || pRaw[(size_t) slot][(size_t) idx::Conv::Reverse] == nullptr) return false;
    if (getSlotType (slot) != kConvolver) return false;
    return pRaw[(size_t) slot][(size_t) idx::Conv::Reverse]->load() >= 0.5f;
}

juce::String InsomniaProcessor::getIRName (int slot) const
{
    const auto& n = irName[(size_t) slot];
    return n.isEmpty() ? juce::String ("Built-in hall") : n;
}

std::vector<float> InsomniaProcessor::getIRPreview (int slot, int points) const
{
    std::vector<float> out ((size_t) std::max (points, 1), 0.f);
    if (slot < 0 || slot >= kNumSlots) return out;

    juce::AudioBuffer<float> buf;
    if (irData[(size_t) slot].getSize() > 0)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (
            fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (irData[(size_t) slot].getData(),
                                                                          irData[(size_t) slot].getSize(), false)));
        if (reader != nullptr)
        {
            const int len = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 15.0));
            buf.setSize (1, len);
            juce::AudioBuffer<float> tmp ((int) juce::jmax (1u, reader->numChannels), len);
            reader->read (&tmp, 0, len, 0, true, reader->numChannels > 1);
            buf.copyFrom (0, 0, tmp, 0, 0, len);
        }
    }
    if (buf.getNumSamples() == 0)
    {
        auto def = makeDefaultIR();
        buf.setSize (1, def.getNumSamples());
        buf.copyFrom (0, 0, def, 0, 0, def.getNumSamples());
    }

    const int len = buf.getNumSamples();
    const float* d = buf.getReadPointer (0);
    float peak = 1.0e-9f;
    for (int i = 0; i < points; ++i)
    {
        const int a = (int) ((juce::int64) len * i / points), b = std::max (a + 1, (int) ((juce::int64) len * (i + 1) / points));
        float m = 0.f;
        for (int s = a; s < std::min (b, len); ++s) m = std::max (m, std::abs (d[s]));
        out[(size_t) i] = m;
        peak = std::max (peak, m);
    }
    for (auto& v : out) v /= peak;
    if (isReverseOn (slot))
        std::reverse (out.begin(), out.end());
    return out;
}

void InsomniaProcessor::ensureConvolverIRs()
{
    for (int s = 0; s < kNumSlots; ++s)
    {
        if (getSlotType (s) != kConvolver) continue;
        if (convReady[(size_t) s].load() && irReversed[(size_t) s] == isReverseOn (s)) continue;

        juce::String error;
        if (irData[(size_t) s].getSize() > 0 && loadIRData (s, irData[(size_t) s], error))
            convReady[(size_t) s].store (true);
        else
            useDefaultIR (s);
    }
}

void InsomniaProcessor::handleAsyncUpdate()
{
    ensureConvolverIRs();
    updateLatency();
}

void InsomniaProcessor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate();          // the "Reverse" switch of a convolver slot: rebuild its impulse response
}

// =============================================================================
//  Latency: every Limiter slot looks ahead by a fixed number of samples (about 2 ms).
// =============================================================================
int InsomniaProcessor::wantedLatency() const
{
    int n = 0;
    for (int s = 0; s < kNumSlots; ++s)
        if (getSlotType (s) == kLimiter) ++n;
    return n * limiterDelaySamples (currentSampleRate);
}

void InsomniaProcessor::updateLatency()
{
    const int w = wantedLatency();
    reportedLatency.store (w);
    if (w != getLatencySamples())
        setLatencySamples (w);
}

// =============================================================================
//  EQ solo
// =============================================================================
void InsomniaProcessor::setEqSolo (int slot, int mode, int band, float freq, float q)
{
    if (slot < 0 || slot >= kNumSlots) return;
    auto* eq = slots[(size_t) slot].eq;
    eq->soloBand.store (juce::jlimit (0, kEqBands - 1, band));
    eq->soloFreq.store (juce::jlimit (20.f, 20000.f, freq));
    eq->soloQ.store (juce::jlimit (0.3f, 20.f, q));
    eq->soloMode.store (juce::jlimit (0, 2, mode));
}

int InsomniaProcessor::getEqSoloMode (int slot) const
{
    return (slot < 0 || slot >= kNumSlots) ? 0 : slots[(size_t) slot].eq->soloMode.load();
}

int InsomniaProcessor::getEqSoloBand (int slot) const
{
    return (slot < 0 || slot >= kNumSlots) ? 0 : slots[(size_t) slot].eq->soloBand.load();
}

float InsomniaProcessor::getEqSoloFreq (int slot) const
{
    return (slot < 0 || slot >= kNumSlots) ? 1000.f : slots[(size_t) slot].eq->soloFreq.load();
}

float InsomniaProcessor::getEqSoloQ (int slot) const
{
    return (slot < 0 || slot >= kNumSlots) ? 2.f : slots[(size_t) slot].eq->soloQ.load();
}

void InsomniaProcessor::clearAllSolos()
{
    for (auto& s : slots)
        if (s.eq != nullptr) s.eq->soloMode.store (0);
}

} // namespace ins

// The host creates the plugin through this function.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ins::InsomniaProcessor();
}
