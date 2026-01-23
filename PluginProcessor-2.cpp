#include "PluginProcessor.h"
#include "PluginProcessorEditor.h"

Saturador1AudioProcessor::Saturador1AudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
#endif
    , apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout Saturador1AudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // MIX 0..1 con default 1.0 (100%)
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "mix", 1 },
        "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0f),
        1.0f
    ));

    return { params.begin(), params.end() };
}

//==============================================================================
const juce::String Saturador1AudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool Saturador1AudioProcessor::acceptsMidi() const { return false; }
bool Saturador1AudioProcessor::producesMidi() const { return false; }
bool Saturador1AudioProcessor::isMidiEffect() const { return false; }
double Saturador1AudioProcessor::getTailLengthSeconds() const { return 0.0; }

int Saturador1AudioProcessor::getNumPrograms() { return 1; }
int Saturador1AudioProcessor::getCurrentProgram() { return 0; }
void Saturador1AudioProcessor::setCurrentProgram (int) {}
const juce::String Saturador1AudioProcessor::getProgramName (int) { return {}; }
void Saturador1AudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void Saturador1AudioProcessor::prepareToPlay (double, int) {}
void Saturador1AudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool Saturador1AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    const auto& mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainOut != mainIn)
        return false;

    return true;
}
#endif

void Saturador1AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Este ejemplo deja el audio tal cual.
    // (Aquí va tu saturación / lógica real)
    (void) buffer;
}

//==============================================================================
bool Saturador1AudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* Saturador1AudioProcessor::createEditor()
{
    return new Saturador1AudioProcessorEditor (*this);
}

//==============================================================================
void Saturador1AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void Saturador1AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Saturador1AudioProcessor();
}
