// PluginProcessor-2.cpp
#include "PluginProcessor.h"
#include "PresetRegistry.h"
#include <cstring>
#include <cmath>

//==============================================================================
// Parameters
static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // MIX (0..1) = cantidad de efecto que sale (dry/wet)
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        "mix", "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f),
        1.0f));

    // GRASA (0..1) = control del preset (bipolar alrededor de 0.5)
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        "grasa", "Grasa",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f),
        0.5f));

    // Selector de preset (se controla con botones en el editor)
    juce::StringArray preampChoices;
    for (const auto& it : PresetRegistry::items)
        preampChoices.add (it.displayName);

    if (preampChoices.isEmpty())
        preampChoices.add ("(none)");

    params.push_back (std::make_unique<juce::AudioParameterChoice>(
        "preamp", "Preset",
        preampChoices,
        0));

    return { params.begin(), params.end() };
}

//==============================================================================
// Constructor / basic overrides
YourPluginAudioProcessor::YourPluginAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                            .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                            .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    , apvts (*this, nullptr, "PARAMS", makeLayout())
{
    pMix    = apvts.getRawParameterValue ("mix");
    pGrasa  = apvts.getRawParameterValue ("grasa");
    pPreamp = apvts.getRawParameterValue ("preamp");
}

const juce::String YourPluginAudioProcessor::getName() const { return JucePlugin_Name; }
bool YourPluginAudioProcessor::acceptsMidi() const { return false; }
bool YourPluginAudioProcessor::producesMidi() const { return false; }
bool YourPluginAudioProcessor::isMidiEffect() const { return false; }
double YourPluginAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int YourPluginAudioProcessor::getNumPrograms() { return 1; }
int YourPluginAudioProcessor::getCurrentProgram() { return 0; }
void YourPluginAudioProcessor::setCurrentProgram (int) {}
const juce::String YourPluginAudioProcessor::getProgramName (int) { return {}; }
void YourPluginAudioProcessor::changeProgramName (int, const juce::String&) {}
bool YourPluginAudioProcessor::hasEditor() const { return true; }

//==============================================================================
// Layout
bool YourPluginAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    if (in != out)
        return false;

    return (in == juce::AudioChannelSet::mono()
         || in == juce::AudioChannelSet::stereo());
}

//==============================================================================
// State save/load
void YourPluginAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void YourPluginAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
// Prepare
static inline float loadOr (const std::atomic<float>* p, float def) noexcept
{
    return (p != nullptr) ? p->load() : def;
}

void YourPluginAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = (sampleRate > 1000.0 ? sampleRate : 48000.0);

    maxBlockSizePrepared = juce::jmax (1, samplesPerBlock);

    const int wetCh = juce::jmax (1, juce::jmin (2, getTotalNumInputChannels()));
    preparedNumChannels = wetCh;

    wetBuffer.setSize (wetCh, maxBlockSizePrepared, false, false, true);
    wetOld   .setSize (wetCh, maxBlockSizePrepared, false, false, true);
    wetNew   .setSize (wetCh, maxBlockSizePrepared, false, false, true);

    // destruir estados existentes (A y B) de forma segura
    auto destructBank = [&] (PresetStateBank& bank,
                             std::array<bool, 2>& flags,
                             int presetIndex,
                             int channels)
    {
        if (presetIndex < 0 || presetIndex >= (int) PresetRegistry::items.size())
            return;

        const auto* pr = &PresetRegistry::items[(size_t) presetIndex];
        if (pr == nullptr || pr->destruct == nullptr)
            return;

        for (int ch = 0; ch < channels; ++ch)
            if (flags[(size_t) ch])
                pr->destruct ((void*) &bank[(size_t) ch]);
    };

    destructBank (presetStateA, presetStateConstructedA, activePresetIndex, 2);
    destructBank (presetStateB, presetStateConstructedB, pendingPresetIndex, 2);

    presetStateConstructedA = {{ false, false }};
    presetStateConstructedB = {{ false, false }};
    for (auto& st : presetStateA) std::memset (&st, 0, sizeof (st));
    for (auto& st : presetStateB) std::memset (&st, 0, sizeof (st));

    transitioning     = false;
    xfadeTotalSamples = 0;
    xfadePosSamples   = 0;

    activeState  = &presetStateA;
    pendingState = &presetStateB;
    activeConstructed  = &presetStateConstructedA;
    pendingConstructed = &presetStateConstructedB;

    stereoA.prepare ((float) sr);
    stereoB.prepare ((float) sr);
    stereoA.reset();
    stereoB.reset();

    // seleccionar preset inicial
    activePresetIndex  = -1;
    pendingPresetIndex = -1;
    activePreset       = nullptr;

    if (!PresetRegistry::items.empty())
    {
        const int maxIdx = (int) PresetRegistry::items.size() - 1;
        const int desiredPreset = juce::jlimit (0, maxIdx, (int) std::lround (loadOr (pPreamp, 0.0f)));

        activePresetIndex  = desiredPreset;
        pendingPresetIndex = desiredPreset;
        activePreset       = &PresetRegistry::items[(size_t) desiredPreset];

        for (int ch = 0; ch < wetCh; ++ch)
        {
            void* st = (void*) &getActiveStateStorage (ch);

            if (activePreset->construct != nullptr)
            {
                activePreset->construct (st);
                getActiveConstructed (ch) = true;
            }

            if (activePreset->prepare) activePreset->prepare (st, (float) sr);
            if (activePreset->reset)   activePreset->reset (st);
        }
    }
}

//==============================================================================
// Chain renderers
void YourPluginAudioProcessor::renderChainA (juce::AudioBuffer<float>& io, int wetCh, int numSamples, const plugin::Knobs& knobs)
{
    if (activePreset == nullptr || activePreset->process == nullptr)
        return;

    float* wetL = io.getWritePointer (0);
    float* wetR = (wetCh > 1) ? io.getWritePointer (1) : nullptr;

    if (wetCh >= 2 && wetR != nullptr)
    {
        void* stL = (void*) &getActiveStateStorage (0);
        void* stR = (void*) &getActiveStateStorage (1);

        for (int i = 0; i < numSamples; ++i)
        {
            wetL[i] = activePreset->process (stL, wetL[i], knobs);
            wetR[i] = activePreset->process (stR, wetR[i], knobs);
            stereoA.processSample (wetL[i], wetR[i]);
        }
    }
    else
    {
        void* st = (void*) &getActiveStateStorage (0);
        for (int i = 0; i < numSamples; ++i)
            wetL[i] = activePreset->process (st, wetL[i], knobs);
    }
}

void YourPluginAudioProcessor::renderChainB (juce::AudioBuffer<float>& io, int wetCh, int numSamples, const plugin::Knobs& knobs)
{
    if (pendingPresetIndex < 0 || pendingPresetIndex >= (int) PresetRegistry::items.size())
        return;

    const auto* pendingPreset = &PresetRegistry::items[(size_t) pendingPresetIndex];
    if (pendingPreset == nullptr || pendingPreset->process == nullptr)
        return;

    float* wetL = io.getWritePointer (0);
    float* wetR = (wetCh > 1) ? io.getWritePointer (1) : nullptr;

    if (wetCh >= 2 && wetR != nullptr)
    {
        void* stL = (void*) &getPendingStateStorage (0);
        void* stR = (void*) &getPendingStateStorage (1);

        for (int i = 0; i < numSamples; ++i)
        {
            wetL[i] = pendingPreset->process (stL, wetL[i], knobs);
            wetR[i] = pendingPreset->process (stR, wetR[i], knobs);
            stereoB.processSample (wetL[i], wetR[i]);
        }
    }
    else
    {
        void* st = (void*) &getPendingStateStorage (0);
        for (int i = 0; i < numSamples; ++i)
            wetL[i] = pendingPreset->process (st, wetL[i], knobs);
    }
}

//==============================================================================
// Transition
void YourPluginAudioProcessor::beginTransition (int newPreset, int wetCh, int /*numSamples*/)
{
    if (transitioning)
        return;

    if (newPreset < 0 || newPreset >= (int) PresetRegistry::items.size())
        return;

    const int minS = juce::jmax (8, (int) std::lround (sr * 0.005));
    const int maxS = juce::jmax (minS + 1, (int) std::lround (sr * 0.020));
    const int defS = (int) std::lround (sr * 0.010);

    xfadeTotalSamples = juce::jlimit (minS, maxS, defS);
    xfadePosSamples   = 0;

    const int oldInactivePreset = pendingPresetIndex;
    if (oldInactivePreset >= 0 && oldInactivePreset < (int) PresetRegistry::items.size())
    {
        const auto* oldPr = &PresetRegistry::items[(size_t) oldInactivePreset];
        if (oldPr != nullptr && oldPr->destruct != nullptr)
        {
            for (int ch = 0; ch < wetCh; ++ch)
                if (getPendingConstructed (ch))
                    oldPr->destruct ((void*) &getPendingStateStorage (ch));
        }
    }

    for (int ch = 0; ch < wetCh; ++ch)
    {
        getPendingConstructed (ch) = false;
        std::memset (&getPendingStateStorage (ch), 0, sizeof (PresetStateStorage));
    }

    pendingPresetIndex = newPreset;

    const auto* pr = &PresetRegistry::items[(size_t) pendingPresetIndex];
    const float pendingSr = (float) sr;

    stereoB.prepare (pendingSr);
    stereoB.reset();

    for (int ch = 0; ch < wetCh; ++ch)
    {
        void* st = (void*) &getPendingStateStorage (ch);

        if (pr->construct != nullptr)
        {
            pr->construct (st);
            getPendingConstructed (ch) = true;
        }

        if (pr->prepare) pr->prepare (st, pendingSr);
        if (pr->reset)   pr->reset (st);
    }

    transitioning = true;
}

void YourPluginAudioProcessor::commitTransition (int wetCh)
{
    juce::ignoreUnused (wetCh);

    if (!transitioning)
        return;

    const int oldActivePreset = activePresetIndex;

    std::swap (activeState, pendingState);
    std::swap (activeConstructed, pendingConstructed);
    std::swap (stereoA, stereoB);

    activePresetIndex = pendingPresetIndex;
    activePreset = (activePresetIndex >= 0 && activePresetIndex < (int) PresetRegistry::items.size())
                 ? &PresetRegistry::items[(size_t) activePresetIndex]
                 : nullptr;

    pendingPresetIndex = oldActivePreset;

    transitioning = false;
    xfadePosSamples = 0;
}

//==============================================================================
// Process
void YourPluginAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh      = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    const int wetCh      = juce::jmax (1, juce::jmin (2, numCh));

    for (int ch = 2; ch < numCh; ++ch)
        buffer.clear (ch, 0, numSamples);

    // knobs (por bloque)
    plugin::Knobs knobs;
    knobs.grasa01 = loadOr (pGrasa, 0.5f);

    const float mixWet = loadOr (pMix, 1.0f);

    int desiredPreset = 0;
    if (!PresetRegistry::items.empty())
    {
        const int maxIdx = (int) PresetRegistry::items.size() - 1;
        desiredPreset = juce::jlimit (0, maxIdx, (int) std::lround (loadOr (pPreamp, 0.0f)));
    }

    if (!transitioning && !PresetRegistry::items.empty())
    {
        const bool needPresetChange = (activePreset == nullptr || desiredPreset != activePresetIndex);
        if (needPresetChange)
            beginTransition (desiredPreset, wetCh, numSamples);
    }

    // input -> wet
    wetBuffer.setSize (wetCh, numSamples, false, false, true);

    auto* inL = buffer.getReadPointer (0);
    auto* inR = (numCh > 1) ? buffer.getReadPointer (1) : nullptr;

    float* wetL = wetBuffer.getWritePointer (0);
    float* wetR = (wetCh > 1) ? wetBuffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        wetL[i] = inL[i];
        if (wetR != nullptr)
            wetR[i] = (inR != nullptr) ? inR[i] : inL[i];
    }

    // procesar + crossfade
    if (!transitioning)
    {
        renderChainA (wetBuffer, wetCh, numSamples, knobs);
    }
    else
    {
        wetOld.makeCopyOf (wetBuffer, true);
        wetNew.makeCopyOf (wetBuffer, true);

        renderChainA (wetOld, wetCh, numSamples, knobs);
        renderChainB (wetNew, wetCh, numSamples, knobs);

        float* oL   = wetOld.getWritePointer (0);
        float* nL   = wetNew.getWritePointer (0);
        float* outL = wetBuffer.getWritePointer (0);

        float* oR   = (wetCh > 1) ? wetOld.getWritePointer (1) : nullptr;
        float* nR   = (wetCh > 1) ? wetNew.getWritePointer (1) : nullptr;
        float* outR = (wetCh > 1) ? wetBuffer.getWritePointer (1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const float t = (xfadeTotalSamples > 0)
                          ? (juce::jlimit (0.0f, 1.0f, (float) (xfadePosSamples + i) / (float) xfadeTotalSamples))
                          : 1.0f;

            const float gA = xfadeGainA (t);
            const float gB = xfadeGainB (t);

            outL[i] = gA * oL[i] + gB * nL[i];
            if (wetCh > 1 && outR != nullptr && oR != nullptr && nR != nullptr)
                outR[i] = gA * oR[i] + gB * nR[i] + 0.0f;
        }

        xfadePosSamples += numSamples;
        if (xfadePosSamples >= xfadeTotalSamples)
            commitTransition (wetCh);
    }

    // Output: dry/wet usando MIX
    auto* outL = buffer.getWritePointer (0);
    auto* outR = (numCh > 1) ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = inL[i];
        const float wetOutL = wetL[i];
        outL[i] = plugin::equalPowerMix (dryL, wetOutL, mixWet);

        if (outR != nullptr)
        {
            const float dryR = (inR != nullptr) ? inR[i] : inL[i];
            const float wetOutR = (wetR != nullptr) ? wetR[i] : wetL[i];
            outR[i] = plugin::equalPowerMix (dryR, wetOutR, mixWet);
        }
    }
}

//==============================================================================
// Factory
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new YourPluginAudioProcessor();
}




