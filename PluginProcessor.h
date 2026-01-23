#pragma once

#include <JuceHeader.h>
#include "funciones.h"   // <- acá ya vive plugin::Knobs

//==============================================================================
// Plugin processor
//==============================================================================
//
// Nota: Oversampling + dry-delay fueron eliminados. El procesamiento es SIEMPRE x1.
//

#include <array>
#include <type_traits>
#include <cstring>
#include <cstddef>   // std::byte, size_t

// 👇 Agrega estos includes (para conocer sizeof(State))
#include "preset-Neve1073.h"
#include "preset-API312512.h"

//==============================================================================
// Preset DSP registry
//==============================================================================

namespace plugin
{
    // ✅ NO redeclarar Knobs acá. Ya está en funciones.h

    using ConstructFn = void (*)(void* state);
    using PrepareFn   = void (*)(void* state, float sampleRate);
    using ResetFn     = void (*)(void* state);
    using DestructFn  = void (*)(void* state);

    using ProcessFn = float (*)(void* state, float x, const Knobs& k); // usa Knobs de funciones.h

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
// Preset state storage (FIX: tamaño + alineación correctos para placement-new)
//==============================================================================

// Calcula el máximo tamaño/alineación entre los State de los presets
constexpr size_t kMaxPresetStateBytes =
    (sizeof(Preset_Neve1073::State) > sizeof(Preset_API312512::State))
        ? sizeof(Preset_Neve1073::State)
        : sizeof(Preset_API312512::State);

constexpr size_t kMaxPresetStateAlign =
    (alignof(Preset_Neve1073::State) > alignof(Preset_API312512::State))
        ? alignof(Preset_Neve1073::State)
        : alignof(Preset_API312512::State);

// ✅ Storage con tamaño y alineación correctos para placement-new
struct alignas(kMaxPresetStateAlign) PresetStateStorage
{
    std::array<std::byte, kMaxPresetStateBytes> bytes {};
};

using PresetStateBank = std::array<PresetStateStorage, 2>;

//==============================================================================
// Stereo linking helper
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

    // JUCE overrides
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

    // Public access to APVTS
    juce::AudioProcessorValueTreeState apvts;

private:
    // Helpers: active/pending banks accessors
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

    // Crossfade helper curves (equal power)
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

    // Render paths
    void renderChainA (juce::AudioBuffer<float>& io, int wetCh, int numSamples);
    void renderChainB (juce::AudioBuffer<float>& io, int wetCh, int numSamples);

    // Transition
    void beginTransition (int newPreset, int wetCh, int numSamples);
    void commitTransition (int wetCh);

private:
    // Parameters (raw)
    std::atomic<float>* pTone1  = nullptr; // "drive" -> Tone 1
    std::atomic<float>* pTone2  = nullptr; // "tone"  -> Tone 2
    std::atomic<float>* pMix    = nullptr; // "mix"
    std::atomic<float>* pPreamp = nullptr; // "preamp" (choice index)

    // Smoothers
    juce::LinearSmoothedValue<float> tone1Sm;
    juce::LinearSmoothedValue<float> mixSm;

    // Sample rate / block size
    double sr = 48000.0;
    int maxBlockSizePrepared = 0;
    int preparedNumChannels = 0;

    // Buffers
    juce::AudioBuffer<float> wetBuffer;
    juce::AudioBuffer<float> wetOld;
    juce::AudioBuffer<float> wetNew;

    // Preset banks
    PresetStateBank presetStateA {};
    PresetStateBank presetStateB {};
    std::array<bool, 2> presetStateConstructedA {{ false, false }};
    std::array<bool, 2> presetStateConstructedB {{ false, false }};

    PresetStateBank* activeState = &presetStateA;
    PresetStateBank* pendingState = &presetStateB;

    std::array<bool, 2>* activeConstructed = &presetStateConstructedA;
    std::array<bool, 2>* pendingConstructed = &presetStateConstructedB;

    // Active preset
    const plugin::PresetItem* activePreset = nullptr;
    int activePresetIndex = -1;

    // Pending preset index stored in inactive bank
    int pendingPresetIndex = -1;

    // Stereo linkers per bank
    StereoLink stereoA;
    StereoLink stereoB;

    // Crossfade state
    bool transitioning = false;
    int xfadeTotalSamples = 0;
    int xfadePosSamples = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YourPluginAudioProcessor)
};








