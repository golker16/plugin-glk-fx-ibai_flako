#pragma once

#include <JuceHeader.h>
#include "funciones.h"   // plugin::Knobs

#include <array>
#include <type_traits>
#include <cstring>
#include <cstddef>

// Presets (minimal)
#include "preset-vaquero.h"
#include "preset-mago.h"

//==============================================================================
// Preset DSP registry (API uniforme)
//==============================================================================

namespace plugin
{
    using ConstructFn = void (*)(void* state);
    using PrepareFn   = void (*)(void* state, float sampleRate);
    using ResetFn     = void (*)(void* state);
    using DestructFn  = void (*)(void* state);

    using ProcessFn = float (*)(void* state, float x, const Knobs& k);

    struct PresetItem
    {
        const char* displayName = "";
        ConstructFn construct = nullptr;
        PrepareFn   prepare   = nullptr;
        ResetFn     reset     = nullptr;
        DestructFn  destruct  = nullptr;
        ProcessFn   process   = nullptr;
    };

    struct PresetRegistry
    {
        static const std::array<PresetItem, 2> items;
    };
}

using PresetRegistry = plugin::PresetRegistry;

//==============================================================================
// Preset state storage
//==============================================================================

constexpr size_t kMaxPresetStateBytes =
    (sizeof(Preset_Vaquero::State) > sizeof(Preset_Mago::State))
        ? sizeof(Preset_Vaquero::State)
        : sizeof(Preset_Mago::State);

constexpr size_t kMaxPresetStateAlign =
    (alignof(Preset_Vaquero::State) > alignof(Preset_Mago::State))
        ? alignof(Preset_Vaquero::State)
        : alignof(Preset_Mago::State);

struct alignas(kMaxPresetStateAlign) PresetStateStorage
{
    std::array<std::byte, kMaxPresetStateBytes> bytes {};
};

using PresetStateBank = std::array<PresetStateStorage, 2>;

//==============================================================================
// Stereo linking helper (placeholder)
//==============================================================================

struct StereoLink
{
    void prepare (float /*sr*/) {}
    void reset() {}
    inline void processSample (float& /*l*/, float& /*r*/) {}
};

//==============================================================================
// Main processor
//==============================================================================

class YourPluginAudioProcessor : public juce::AudioProcessor
{
public:
    YourPluginAudioProcessor();
    ~YourPluginAudioProcessor() override = default;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;

    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    bool hasEditor() const override;
    juce::AudioProcessorEditor* createEditor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    inline PresetStateStorage& getActiveStateStorage (int ch) noexcept
    {
        return (*activeState)[(size_t) juce::jlimit (0, 1, ch)];
    }

    inline PresetStateStorage& getPendingStateStorage (int ch) noexcept
    {
        return (*pendingState)[(size_t) juce::jlimit (0, 1, ch)];
    }

    inline bool& getActiveConstructed (int ch) noexcept
    {
        return (*activeConstructed)[(size_t) juce::jlimit (0, 1, ch)];
    }

    inline bool& getPendingConstructed (int ch) noexcept
    {
        return (*pendingConstructed)[(size_t) juce::jlimit (0, 1, ch)];
    }

    inline float xfadeGainA (float t01) const noexcept
    {
        t01 = juce::jlimit (0.0f, 1.0f, t01);
        return std::cos (0.5f * juce::MathConstants<float>::pi * t01);
    }

    inline float xfadeGainB (float t01) const noexcept
    {
        t01 = juce::jlimit (0.0f, 1.0f, t01);
        return std::sin (0.5f * juce::MathConstants<float>::pi * t01);
    }

    void renderChainA (juce::AudioBuffer<float>& io, int wetCh, int numSamples, const plugin::Knobs& knobs);
    void renderChainB (juce::AudioBuffer<float>& io, int wetCh, int numSamples, const plugin::Knobs& knobs);

    void beginTransition (int newPreset, int wetCh, int numSamples);
    void commitTransition (int wetCh);

private:
    std::atomic<float>* pMix    = nullptr; // "mix"   (dry/wet)
    std::atomic<float>* pGrasa  = nullptr; // "grasa" (control preset)
    std::atomic<float>* pPreamp = nullptr; // "preamp" (selector preset)

    double sr = 48000.0;
    int maxBlockSizePrepared = 0;
    int preparedNumChannels = 0;

    juce::AudioBuffer<float> wetBuffer;
    juce::AudioBuffer<float> wetOld;
    juce::AudioBuffer<float> wetNew;

    PresetStateBank presetStateA {};
    PresetStateBank presetStateB {};
    std::array<bool, 2> presetStateConstructedA {{ false, false }};
    std::array<bool, 2> presetStateConstructedB {{ false, false }};

    PresetStateBank* activeState = &presetStateA;
    PresetStateBank* pendingState = &presetStateB;

    std::array<bool, 2>* activeConstructed = &presetStateConstructedA;
    std::array<bool, 2>* pendingConstructed = &presetStateConstructedB;

    const plugin::PresetItem* activePreset = nullptr;
    int activePresetIndex = -1;
    int pendingPresetIndex = -1;

    StereoLink stereoA;
    StereoLink stereoB;

    bool transitioning = false;
    int xfadeTotalSamples = 0;
    int xfadePosSamples = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YourPluginAudioProcessor)
};








