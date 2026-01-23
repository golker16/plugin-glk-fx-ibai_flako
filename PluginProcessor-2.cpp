// PluginProcessor-2.cpp
#include "PluginProcessor.h"
#include <cstring> // std::memset, std::memcpy
#include <mutex>   // std::once_flag, std::call_once
#include <limits>  // std::numeric_limits

//==============================================================================
// Parameters
static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // ✅ CAMBIO: ID "drive" se mantiene (no romper automatizaciones/estado)
    // UI/host: ahora es "Tone 1"
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        "drive", "Tone 1",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f),
        0.5f));

    // ✅ CAMBIO: ID "tone" se mantiene
    // UI/host: ahora es "Tone 2"
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        "tone", "Tone 2",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f),
        0.5f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        "mix", "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f),
        1.0f));

    juce::StringArray preampChoices;
    for (const auto& it : PresetRegistry::items)
        preampChoices.add (it.displayName);

    if (preampChoices.isEmpty())
        preampChoices.add ("(none)");

    params.push_back (std::make_unique<juce::AudioParameterChoice>(
        "preamp", "Preamp:",
        preampChoices,
        0));

    return { params.begin(), params.end() };
}

//==============================================================================
// Constructor
YourPluginAudioProcessor::YourPluginAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                            .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                            .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    , apvts (*this, nullptr, "PARAMS", makeLayout())
{
    // ✅ Te quedas con: drive, tone, mix, preamp
    pTone1  = apvts.getRawParameterValue ("drive"); // Tone 1
    pTone2  = apvts.getRawParameterValue ("tone");  // Tone 2
    pMix    = apvts.getRawParameterValue ("mix");
    pPreamp = apvts.getRawParameterValue ("preamp");

    // Nota: el setDefaultSansSerifTypeface() queda en PluginProcessor-1.cpp
    // porque ahí vive getEmbeddedPluginTypeface() (UI/assets/typeface).
}

//==============================================================================
// Required JUCE overrides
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

// ❌ createEditor() NO va aquí (vive en PluginProcessor-1.cpp)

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
// ✅ CAMBIO: Oversampling eliminado -> siempre x1.
// (Se mantienen los métodos por compatibilidad con el header, pero quedan “no-op”.)

int YourPluginAudioProcessor::getDesiredOversamplingIndex() const noexcept
{
    return 0; // siempre x1
}

void YourPluginAudioProcessor::ensureOversamplers (int numChannels)
{
    // No oversampling: solo mantenemos coherencia de canales
    oversamplerChannels = juce::jmax (1, juce::jmin (2, numChannels));
}

void YourPluginAudioProcessor::initOversamplers (int /*maxBlockSize*/)
{
    // no-op (sin oversamplers)
}

void YourPluginAudioProcessor::applyOversamplingIndex (int /*newIndex*/, bool /*force*/)
{
    // forzar x1, sin latencia
    currentOSIndex = 0;
    oversampling   = nullptr;
    osSr           = (float) sr;

    setLatencySamples (0);
    dryDelaySamples  = 0;
    dryDelayWritePos = 0;
}

void YourPluginAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = (sampleRate > 1000.0 ? sampleRate : 48000.0);

    // ✅ smoothers: Tone1 + Mix
    tone1Sm.reset (sr, 0.02);
    mixSm  .reset (sr, 0.02);

    tone1Sm.setCurrentAndTargetValue (pTone1 ? pTone1->load() : 0.5f);
    mixSm  .setCurrentAndTargetValue (pMix   ? pMix  ->load() : 1.0f);

    maxBlockSizePrepared = juce::jmax (1, samplesPerBlock);

    const int wetCh = juce::jmax (1, juce::jmin (2, getTotalNumInputChannels()));
    ensureOversamplers (wetCh);

    // Buffers
    wetBuffer.setSize (wetCh, maxBlockSizePrepared, false, false, true);
    wetOld.setSize    (wetCh, maxBlockSizePrepared, false, false, true);
    wetNew.setSize    (wetCh, maxBlockSizePrepared, false, false, true);

    // ---------------------------------------------------------------------
    // Destruir bancos A/B correctamente (usando el preset que “sabemos” que tienen):
    auto destructBank = [&] (std::array<PresetStateStorage, 2>& bank,
                             std::array<bool, 2>& flags,
                             int presetIndex)
    {
        if (presetIndex < 0 || presetIndex >= (int) PresetRegistry::items.size())
            return;

        const auto* pr = &PresetRegistry::items[(size_t) presetIndex];
        if (pr == nullptr || pr->destruct == nullptr)
            return;

        for (int ch = 0; ch < wetCh; ++ch)
        {
            if (flags[(size_t) ch])
                pr->destruct ((void*) &bank[(size_t) ch]);
        }
    };

    destructBank (presetStateA, presetStateConstructedA, activePresetIndex);
    destructBank (presetStateB, presetStateConstructedB, pendingPresetIndex);

    presetStateConstructedA = {{ false, false }};
    presetStateConstructedB = {{ false, false }};
    for (auto& st : presetStateA) std::memset (&st, 0, sizeof (st));
    for (auto& st : presetStateB) std::memset (&st, 0, sizeof (st));

    // Reset transición
    transitioning = false;
    xfadeTotalSamples = 0;
    xfadePosSamples = 0;

    // ---- PRESET inicial ----
    activePresetIndex = -1;
    activePreset = nullptr;

    // ✅ sin oversampling
    applyOversamplingIndex (0, true);

    // Selección de preset inicial
    int preampIndex = 0;
    if (pPreamp != nullptr && PresetRegistry::items.size() > 0)
        preampIndex = juce::jlimit (0, (int) PresetRegistry::items.size() - 1,
                                    (int) std::lround (pPreamp->load()));

    if (PresetRegistry::items.size() > 0)
    {
        activePresetIndex = preampIndex;
        activePreset = &PresetRegistry::items[(size_t) preampIndex];

        // (re)apuntar bancos por defecto
        activeState  = &presetStateA;
        pendingState = &presetStateB;
        activeConstructed  = &presetStateConstructedA;
        pendingConstructed = &presetStateConstructedB;

        // meta del banco inactivo (fuera de transición)
        pendingPresetIndex = activePresetIndex;
        pendingOSIndex     = 0;

        stereoA.prepare ((float) sr);
        stereoB.prepare ((float) sr);
        stereoA.reset();
        stereoB.reset();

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
// ✅ Crossfade helpers

// Render de cadena A (usa activePreset + active bank + stereoA) — SIEMPRE x1
void YourPluginAudioProcessor::renderChainA (juce::AudioBuffer<float>& io, int wetCh, int numSamples)
{
    if (activePreset == nullptr || activePreset->process == nullptr)
        return;

    plugin::Knobs knobs;
    knobs.tone1_01 = (pTone1 != nullptr ? pTone1->load() : 0.5f);
    knobs.tone2_01 = (pTone2 != nullptr ? pTone2->load() : 0.5f);
    knobs.mix01    = (pMix   != nullptr ? pMix->load()   : 1.0f);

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

// Render de cadena B (usa pendingPresetIndex + pending bank + stereoB) — SIEMPRE x1
void YourPluginAudioProcessor::renderChainB (juce::AudioBuffer<float>& io, int wetCh, int numSamples)
{
    if (pendingPresetIndex < 0 || pendingPresetIndex >= (int) PresetRegistry::items.size())
        return;

    const auto* pendingPreset = &PresetRegistry::items[(size_t) pendingPresetIndex];
    if (pendingPreset == nullptr || pendingPreset->process == nullptr)
        return;

    plugin::Knobs knobs;
    knobs.tone1_01 = (pTone1 != nullptr ? pTone1->load() : 0.5f);
    knobs.tone2_01 = (pTone2 != nullptr ? pTone2->load() : 0.5f);
    knobs.mix01    = (pMix   != nullptr ? pMix->load()   : 1.0f);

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

// Inicia transición: construye preset destino en el banco INACTIVO (pending*) — sin OS
void YourPluginAudioProcessor::beginTransition (int newPreset, int /*newOS*/, int wetCh, int /*numSamples*/)
{
    if (transitioning)
        return;

    if (newPreset < 0 || newPreset >= (int) PresetRegistry::items.size())
        return;

    // ------------- preparar fade (10ms clamp 5..20ms) -------------
    const int minS = juce::jmax (8, (int) std::lround (sr * 0.005));
    const int maxS = juce::jmax (minS + 1, (int) std::lround (sr * 0.020));
    const int defS = (int) std::lround (sr * 0.010);

    xfadeTotalSamples = juce::jlimit (minS, maxS, defS);
    xfadePosSamples   = 0;

    // ------------- limpiar/destruir el banco inactivo ANTES de reutilizarlo -------------
    const int oldInactivePreset = pendingPresetIndex;

    if (oldInactivePreset >= 0 && oldInactivePreset < (int) PresetRegistry::items.size())
    {
        const auto* oldPr = &PresetRegistry::items[(size_t) oldInactivePreset];
        if (oldPr != nullptr && oldPr->destruct != nullptr)
        {
            for (int ch = 0; ch < wetCh; ++ch)
            {
                if (getPendingConstructed (ch))
                    oldPr->destruct ((void*) &getPendingStateStorage (ch));
            }
        }
    }

    for (int ch = 0; ch < wetCh; ++ch)
    {
        getPendingConstructed (ch) = false;
        std::memset (&getPendingStateStorage (ch), 0, sizeof (PresetStateStorage));
    }

    // ------------- setear target -------------
    pendingPresetIndex = newPreset;
    pendingOSIndex     = 0;

    // ------------- construir el preset destino en el banco B -------------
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

    // buffers crossfade (asegura tamaño)
    if (wetOld.getNumChannels() != wetCh || wetOld.getNumSamples() < maxBlockSizePrepared)
        wetOld.setSize (wetCh, maxBlockSizePrepared, false, false, true);

    if (wetNew.getNumChannels() != wetCh || wetNew.getNumSamples() < maxBlockSizePrepared)
        wetNew.setSize (wetCh, maxBlockSizePrepared, false, false, true);

    transitioning = true;
}

// Commit: swap de bancos + stereo — sin OS
void YourPluginAudioProcessor::commitTransition (int /*wetCh*/)
{
    if (!transitioning)
        return;

    const int oldActivePreset = activePresetIndex;

    // swap bancos
    std::swap (activeState, pendingState);
    std::swap (activeConstructed, pendingConstructed);

    // swap stereo
    std::swap (stereoA, stereoB);

    // nuevo activo = target
    activePresetIndex = pendingPresetIndex;
    activePreset = (activePresetIndex >= 0 && activePresetIndex < (int) PresetRegistry::items.size())
                 ? &PresetRegistry::items[(size_t) activePresetIndex]
                 : nullptr;

    // ✅ sin oversampling
    currentOSIndex = 0;
    oversampling   = nullptr;
    osSr           = (float) sr;
    setLatencySamples (0);
    dryDelaySamples  = 0;
    dryDelayWritePos = 0;

    // fuera de transición, pendingPresetIndex describe el banco inactivo (el viejo activo)
    pendingPresetIndex = oldActivePreset;
    pendingOSIndex     = 0;

    transitioning = false;
    xfadePosSamples = 0;
}

//==============================================================================
// Process
void YourPluginAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    const int wetCh = juce::jmax (1, juce::jmin (2, numCh));

    // layout change (mono<->stereo)
    if (wetCh != oversamplerChannels)
    {
        ensureOversamplers (wetCh);
        wetBuffer.setSize (wetCh, juce::jmax (maxBlockSizePrepared, numSamples), false, false, true);
        wetOld.setSize    (wetCh, juce::jmax (maxBlockSizePrepared, numSamples), false, false, true);
        wetNew.setSize    (wetCh, juce::jmax (maxBlockSizePrepared, numSamples), false, false, true);
    }

    // block size variable
    if (numSamples > maxBlockSizePrepared)
    {
        maxBlockSizePrepared = numSamples;
        wetBuffer.setSize (wetCh, maxBlockSizePrepared, false, false, true);
        wetOld.setSize    (wetCh, maxBlockSizePrepared, false, false, true);
        wetNew.setSize    (wetCh, maxBlockSizePrepared, false, false, true);
    }

    for (int ch = 2; ch < numCh; ++ch)
        buffer.clear (ch, 0, numSamples);

    auto* ch0 = buffer.getWritePointer (0);
    auto* ch1 = (numCh > 1) ? buffer.getWritePointer (1) : nullptr;

    // targets de smoothers
    tone1Sm.setTargetValue (pTone1 ? pTone1->load() : 0.5f);
    mixSm  .setTargetValue (pMix   ? pMix  ->load() : 1.0f);

    // Selección de preset deseado
    int desiredPreset = 0;
    if (pPreamp != nullptr && PresetRegistry::items.size() > 0)
        desiredPreset = juce::jlimit (0, (int) PresetRegistry::items.size() - 1,
                                      (int) std::lround (pPreamp->load()));

    // ✅ Transición SOLO depende de preset (sin OS)
    if (!transitioning)
    {
        const bool needPresetChange = (activePreset == nullptr || desiredPreset != activePresetIndex);
        if (needPresetChange && PresetRegistry::items.size() > 0)
            beginTransition (desiredPreset, 0, wetCh, numSamples);
    }

    // -------------------------------------------------------------------------
    // 0) Construir wetBuffer (pre-wet)
    if (wetBuffer.getNumChannels() != wetCh || wetBuffer.getNumSamples() < numSamples)
        wetBuffer.setSize (wetCh, numSamples, false, false, true);

    auto* wetL = wetBuffer.getWritePointer (0);
    auto* wetR = (wetCh > 1) ? wetBuffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        wetL[i] = ch0[i];
        if (wetR != nullptr && ch1 != nullptr)
            wetR[i] = ch1[i];
    }

    // -------------------------------------------------------------------------
    // 1) PROCESO WET (con crossfade si corresponde)
    if (!transitioning)
    {
        renderChainA (wetBuffer, wetCh, numSamples);
    }
    else
    {
        wetOld.makeCopyOf (wetBuffer, true);
        wetNew.makeCopyOf (wetBuffer, true);

        renderChainA (wetOld, wetCh, numSamples);
        renderChainB (wetNew, wetCh, numSamples);

        float* oL = wetOld.getWritePointer (0);
        float* nL = wetNew.getWritePointer (0);
        float* outL = wetBuffer.getWritePointer (0);

        float* oR = (wetCh > 1) ? wetOld.getWritePointer (1) : nullptr;
        float* nR = (wetCh > 1) ? wetNew.getWritePointer (1) : nullptr;
        float* outR = (wetCh > 1) ? wetBuffer.getWritePointer (1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const float t = (xfadeTotalSamples > 0)
                          ? ((float) (xfadePosSamples + i) / (float) xfadeTotalSamples)
                          : 1.0f;

            const float gA = xfadeGainA (t);
            const float gB = xfadeGainB (t);

            outL[i] = gA * oL[i] + gB * nL[i];
            if (wetCh > 1 && outR != nullptr && oR != nullptr && nR != nullptr)
                outR[i] = gA * oR[i] + gB * nR[i];
        }

        xfadePosSamples += numSamples;
        if (xfadePosSamples >= xfadeTotalSamples)
            commitTransition (wetCh);
    }

    // -------------------------------------------------------------------------
    // 3) Mix (simple, sin autogain/output)
    for (int i = 0; i < numSamples; ++i)
    {
        const float mix01 = mixSm.getNextValue();

        const float inL = ch0[i];
        const float inR = (ch1 != nullptr) ? ch1[i] : inL;

        const float wetOutL = wetL[i];
        const float wetOutR = (wetR != nullptr) ? wetR[i] : wetOutL;

        if (mix01 <= 1.0e-4f)
        {
            ch0[i] = inL;
            if (ch1 != nullptr) ch1[i] = inR;
            continue;
        }

        const float outL = plugin::equalPowerMix (inL, wetOutL, mix01);
        const float outR = plugin::equalPowerMix (inR, wetOutR, mix01);

        ch0[i] = outL;
        if (ch1 != nullptr) ch1[i] = outR;
    }
}

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new YourPluginAudioProcessor();
}



