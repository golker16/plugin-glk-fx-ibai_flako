#include <JuceHeader.h>
#include "funciones.h" // UI + declaración de Saturador1AudioProcessor (sin PluginProcessor.h)

//==============================================================================
class Saturador1AudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit Saturador1AudioProcessorEditor (Saturador1AudioProcessor& p)
        : juce::AudioProcessorEditor (&p)
        , processor (p)
        , mix ("Mix")
        , mixAttachment (processor.apvts, "mix", mix.slider)
    {
        setSize (260, 360);

        addAndMakeVisible (mix);

        // default 100% ya viene del parámetro (1.0) y del slider constructor
       #if PLUGIN_HAS_ASSETS
        mix.slider.loadIbai (44);
       #endif
    }

    ~Saturador1AudioProcessorEditor() override = default;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        mix.setBounds (r);
    }

private:
    Saturador1AudioProcessor& processor;

    plugin::ui::LabeledSlicer mix;

    juce::AudioProcessorValueTreeState::SliderAttachment mixAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Saturador1AudioProcessorEditor)
};

//==============================================================================
juce::AudioProcessorEditor* Saturador1AudioProcessor::createEditor()
{
    return new Saturador1AudioProcessorEditor (*this);
}

