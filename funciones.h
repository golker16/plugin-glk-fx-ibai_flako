#pragma once
#include <JuceHeader.h>
#include <cmath>

// Si usas juce_add_binary_data en CMake, existirá BinaryData.h
// y definimos PLUGIN_HAS_ASSETS=1 desde CMake para habilitarlo.
#ifndef PLUGIN_HAS_ASSETS
 #define PLUGIN_HAS_ASSETS 0
#endif

#if PLUGIN_HAS_ASSETS
 #include "BinaryData.h"
#endif

namespace plugin::ui
{
    //==========================================================================
    // Slider tipo "slicer" que dibuja un frame de un filmstrip vertical.
    //
    // Requisito:
    // - default 100% (value = 1.0)
    // - 100% -> primer frame (frame 0)
    // - 0%   -> último frame (frame 43)  [44 frames]
    //
    // Filmstrip: 400 x 17600 => frameH = 17600 / 44 = 400
    class FilmstripSlicerSlider : public juce::Slider
    {
    public:
        FilmstripSlicerSlider()
        {
            setSliderStyle (juce::Slider::LinearVertical);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);

            // sensación tipo slicer
            setMouseDragSensitivity (180);
            setVelocityBasedMode (false);

            // default 100%
            setDoubleClickReturnValue (true, 1.0);
            setValue (1.0, juce::dontSendNotification);
        }

        void setFilmstrip (juce::Image filmstrip, int frames)
        {
            sheet = filmstrip;
            numFrames = juce::jmax (1, frames);

            if (sheet.isValid())
            {
                frameW = sheet.getWidth();
                frameH = sheet.getHeight() / numFrames;
                frameH = juce::jmax (1, frameH);
            }
            else
            {
                frameW = 0;
                frameH = 0;
            }

            repaint();
        }

        // Carga assets/ibai.png embebido vía BinaryData (CMake).
        void loadIbai (int frames = 44)
        {
           #if PLUGIN_HAS_ASSETS
            auto img = juce::ImageCache::getFromMemory (BinaryData::ibai_png,
                                                        BinaryData::ibai_pngSize);
            setFilmstrip (img, frames);
           #else
            juce::ignoreUnused (frames);
           #endif
        }

        void paint (juce::Graphics& g) override
        {
            if (!sheet.isValid() || numFrames <= 0 || frameW <= 0 || frameH <= 0)
            {
                paintFallback (g);
                return;
            }

            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            const int frameIndex = valueToFrameIndex();

            const int sx = 0;
            const int sy = frameIndex * frameH;

            // anti-bleed (evita que se cuele un pixel del frame vecino al escalar)
            const float bleed = 0.5f;
            const int sxI = (int) std::floor (sx + bleed);
            const int syI = (int) std::floor (sy + bleed);
            const int swI = (int) std::ceil  (frameW - 2.0f * bleed);
            const int shI = (int) std::ceil  (frameH - 2.0f * bleed);

            auto dst = getLocalBounds();

            g.drawImage (sheet,
                         dst.getX(), dst.getY(), dst.getWidth(), dst.getHeight(),
                         sxI, syI, swI, shI);
        }

    private:
        int valueToFrameIndex() const noexcept
        {
            const auto range = getRange();
            const double minV = range.getStart();
            const double maxV = range.getEnd();
            const double v    = getValue();

            const double denom = (maxV - minV);
            double norm = (denom != 0.0 ? (v - minV) / denom : 0.0);
            norm = juce::jlimit (0.0, 1.0, norm);

            // IMPORTANTE: 100% (norm=1) -> frame 0
            //             0%   (norm=0) -> frame last
            const double inv = 1.0 - norm;

            const int last = juce::jmax (0, numFrames - 1);
            const int idx  = juce::jlimit (0, last, (int) std::round (inv * (double) last));
            return idx;
        }

        void paintFallback (juce::Graphics& g)
        {
            // fallback simple si no hay BinaryData / no carga imagen
            auto r = getLocalBounds().toFloat().reduced (6.0f);

            g.setColour (juce::Colours::darkgrey);
            g.fillRoundedRectangle (r, 8.0f);

            const auto range = getRange();
            const double minV = range.getStart();
            const double maxV = range.getEnd();
            const double v    = getValue();
            const double denom = (maxV - minV);

            double norm = (denom != 0.0 ? (v - minV) / denom : 0.0);
            norm = juce::jlimit (0.0, 1.0, norm);

            const float thumbH = juce::jmax (12.0f, r.getHeight() * 0.12f);
            const float y = r.getY() + (1.0f - (float) norm) * (r.getHeight() - thumbH);

            auto thumb = juce::Rectangle<float> (r.getX() + 6.0f, y,
                                                 r.getWidth() - 12.0f, thumbH);

            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.fillRoundedRectangle (thumb, 6.0f);
        }

    private:
        juce::Image sheet;
        int numFrames = 0;
        int frameW = 0;
        int frameH = 0;
    };

    //==========================================================================
    // Wrapper con label arriba (estética tipo "knob labeled", pero para slicer)
    struct LabeledSlicer : public juce::Component
    {
        juce::Label label;
        FilmstripSlicerSlider slider;

        explicit LabeledSlicer (const juce::String& name)
        {
            label.setText (name, juce::dontSendNotification);
            label.setJustificationType (juce::Justification::centred);
            label.setInterceptsMouseClicks (false, false);
            label.setFont (juce::Font (juce::FontOptions (11.0f)));

            addAndMakeVisible (label);
            addAndMakeVisible (slider);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            label.setBounds (r.removeFromTop (18));
            r.removeFromTop (4);
            slider.setBounds (r.reduced (10, 8));
        }
    };
} // namespace plugin::ui


//==============================================================================
// "Header" mínimo del plugin (para que el proyecto funcione SIN PluginProcessor.h)
//
// Nota: Lo metemos aquí porque indicaste que no habrá más archivos.
// Si luego vuelves a tener PluginProcessor.h/PluginEditor.h, mueve esto allí.
class Saturador1AudioProcessor : public juce::AudioProcessor
{
public:
    Saturador1AudioProcessor();
    ~Saturador1AudioProcessor() override = default;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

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

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    bool hasEditor() const override;
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Saturador1AudioProcessor)
};

