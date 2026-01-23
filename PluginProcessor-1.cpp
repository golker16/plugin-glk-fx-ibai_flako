// PluginProcessor-1.cpp
#include "PluginProcessor.h"
#include <cstring>
#include <mutex>
#include <limits>
#include <cmath>

//------------------------------------------------------------------------------
// Si CMake no define PLUGIN_HAS_ASSETS por alguna razón, no rompas el build:
#ifndef PLUGIN_HAS_ASSETS
 #define PLUGIN_HAS_ASSETS 0
#endif

#if PLUGIN_HAS_ASSETS
 #include "BinaryData.h"
#endif

//------------------------------------------------------------------------------
// Fuente embebida en assets/ (TTF/OTF) -> Typeface global
#ifndef PLUGIN_HAS_FONT
 #define PLUGIN_HAS_FONT 0
#endif

#if PLUGIN_HAS_ASSETS && PLUGIN_HAS_FONT
 #ifndef PLUGIN_PRIMARY_FONT_FILENAME
  #define PLUGIN_PRIMARY_FONT_FILENAME ""
 # endif
#endif

namespace plugin { namespace ui {

//------------------------------------------------------------------------------
// Helper común para "sanitizar" nombres al estilo BinaryData
static juce::String sanitizeBinaryDataName (juce::String s)
{
    s = s.trim();
    s = s.replaceCharacter ('.', '_')
         .replaceCharacter ('-', '_')
         .replaceCharacter (' ', '_');

    juce::String out;
    out.preallocateBytes ((size_t) s.getNumBytesAsUTF8());

    for (auto c : s)
    {
        if (juce::CharacterFunctions::isLetterOrDigit (c) || c == '_')
            out += juce::String::charToString ((juce::juce_wchar) c);
        else
            out += "_";
    }

    if (out.isNotEmpty() && ! (juce::CharacterFunctions::isLetter (out[0]) || out[0] == '_'))
        out = "_" + out;

    return out;
}

static juce::StringArray makeBinaryDataNameCandidates (juce::String fileName)
{
    fileName = fileName.trim();

    juce::StringArray cands;
    const auto base = sanitizeBinaryDataName (fileName);

    cands.addIfNotAlreadyThere (base);
    cands.addIfNotAlreadyThere (base.toLowerCase());
    cands.addIfNotAlreadyThere (base.toUpperCase());

    cands.addIfNotAlreadyThere ("_" + base);
    cands.addIfNotAlreadyThere ("_" + base.toLowerCase());

    cands.addIfNotAlreadyThere ("f_" + base);
    cands.addIfNotAlreadyThere ("f_" + base.toLowerCase());

    const auto assetsSlash = sanitizeBinaryDataName ("assets/" + fileName);
    const auto assetsUnd   = sanitizeBinaryDataName ("assets_" + fileName);

    cands.addIfNotAlreadyThere (assetsSlash);
    cands.addIfNotAlreadyThere (assetsSlash.toLowerCase());
    cands.addIfNotAlreadyThere ("_" + assetsSlash);

    cands.addIfNotAlreadyThere (assetsUnd);
    cands.addIfNotAlreadyThere (assetsUnd.toLowerCase());
    cands.addIfNotAlreadyThere ("_" + assetsUnd);

    return cands;
}

// ✅ En este archivo debe quedar SIN static (link externo)
juce::Typeface::Ptr getEmbeddedPluginTypeface()
{
    static juce::Typeface::Ptr tf;
    static bool tried = false;

    if (tried)
        return tf;

    tried = true;

   #if PLUGIN_HAS_ASSETS && PLUGIN_HAS_FONT
    const juce::String fontFile (PLUGIN_PRIMARY_FONT_FILENAME);

    if (fontFile.isNotEmpty())
    {
        const auto candidates = makeBinaryDataNameCandidates (fontFile);

        for (auto name : candidates)
        {
            int dataSize = 0;
            if (auto* data = BinaryData::getNamedResource (name.toRawUTF8(), dataSize))
            {
                tf = juce::Typeface::createSystemTypefaceFor (data, (size_t) dataSize);
                break;
            }
        }

        if (tf == nullptr)
        {
            const auto base = sanitizeBinaryDataName (fontFile);

            for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            {
                const juce::String resName (BinaryData::namedResourceList[i]);

                if (resName.containsIgnoreCase (base)
                    && (resName.endsWithIgnoreCase ("_ttf") || resName.endsWithIgnoreCase ("_otf")))
                {
                    int dataSize = 0;
                    if (auto* data = BinaryData::getNamedResource (resName.toRawUTF8(), dataSize))
                    {
                        tf = juce::Typeface::createSystemTypefaceFor (data, (size_t) dataSize);
                        break;
                    }
                }
            }
        }
    }
   #endif

    return tf;
}

#if PLUGIN_HAS_ASSETS
// ✅ Mejorado: carga por filename con candidatos + fallback genérico por "base name"
static bool loadImageFromBinaryDataByFilename (const juce::String& wantedFile, juce::Image& outImage)
{
    outImage = {};

    const void* data = nullptr;
    int dataSize = 0;

    {
        const auto candidates = makeBinaryDataNameCandidates (wantedFile);
        for (auto name : candidates)
        {
            if ((data = BinaryData::getNamedResource (name.toRawUTF8(), dataSize)) != nullptr)
                break;
        }
    }

    if (data == nullptr || dataSize <= 0)
    {
        const auto base = sanitizeBinaryDataName (wantedFile);
        const bool wantPng = wantedFile.endsWithIgnoreCase (".png");

        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            const juce::String resName (BinaryData::namedResourceList[i]);

            const bool extOk =
                (wantPng && resName.endsWithIgnoreCase ("_png")) ||
                (!wantPng);

            if (extOk && resName.containsIgnoreCase (base))
            {
                int sz = 0;
                if (auto* d = BinaryData::getNamedResource (resName.toRawUTF8(), sz))
                {
                    data = d;
                    dataSize = sz;
                    break;
                }
            }
        }
    }

    if (data != nullptr && dataSize > 0)
    {
        outImage = juce::ImageCache::getFromMemory (data, dataSize);
        return outImage.isValid();
    }

   #if JUCE_DEBUG
    JUCE_DBG ("[ASSETS] No se encontró recurso para '" + wantedFile + "'");
   #endif
    return false;
}
#endif // PLUGIN_HAS_ASSETS

}} // namespace plugin::ui

//==============================================================================
// TODO: makeLayout() vive en PluginProcessor-2.cpp

namespace
{
//------------------------------------------------------------------------------
// Per-knob LookAndFeel
struct KnobLNF : public juce::LookAndFeel_V4
{
public:
    KnobLNF()
    {
        typeface = plugin::ui::getEmbeddedPluginTypeface();

        setColour (juce::ComboBox::backgroundColourId, juce::Colours::black);
        setColour (juce::ComboBox::textColourId,       juce::Colours::white);
        setColour (juce::ComboBox::arrowColourId,      juce::Colours::white);
        setColour (juce::ComboBox::outlineColourId,    juce::Colours::black);

        setColour (juce::PopupMenu::backgroundColourId, juce::Colours::black);
        setColour (juce::PopupMenu::textColourId,       juce::Colours::white);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour::fromRGB (20, 20, 20));
        setColour (juce::PopupMenu::highlightedTextColourId,       juce::Colours::white);
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        if (typeface != nullptr)
            return typeface;

        return juce::LookAndFeel_V4::getTypefaceForFont (f);
    }

    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        auto f = juce::LookAndFeel_V4::getComboBoxFont (box);
        f.setHeight (juce::jmax (6.0f, f.getHeight() * 0.75f));
        return f;
    }

    juce::Font getPopupMenuFont() override
    {
        auto f = juce::LookAndFeel_V4::getPopupMenuFont();
        f.setHeight (juce::jmax (6.0f, f.getHeight() * 0.75f));
        return f;
    }

    void drawComboBox (juce::Graphics& g, int width, int height,
                       bool /*isButtonDown*/,
                       int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                       juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
        const float corner = 4.0f;

        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, corner);

        g.setColour (box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);

        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        auto arrowArea = r.removeFromRight (22.0f).reduced (6.0f, 6.0f);

        juce::Path p;
        p.addTriangle (arrowArea.getCentreX() - 4.0f, arrowArea.getCentreY() - 2.0f,
                       arrowArea.getCentreX() + 4.0f, arrowArea.getCentreY() - 2.0f,
                       arrowArea.getCentreX(),        arrowArea.getCentreY() + 4.0f);
        g.fillPath (p);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int /*width*/, int /*height*/) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        auto outer = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height)
                       .reduced (6.0f);

        const float baseRadius = juce::jmin (outer.getWidth(), outer.getHeight()) * 0.5f;

        auto bounds = outer.withSizeKeepingCentre (outer.getWidth() * 0.5f,
                                                   outer.getHeight() * 0.5f);

        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto  centre = bounds.getCentre();

        const float angle = rotaryStartAngle
                          + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        const auto emptyCol = slider.findColour (juce::Slider::rotarySliderOutlineColourId);
        const auto fillCol  = slider.findColour (juce::Slider::rotarySliderFillColourId);

        const float thickness = juce::jmax (2.0f, baseRadius * 0.12f);

        juce::Path bgArc;
        bgArc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                             rotaryStartAngle, rotaryEndAngle, true);

        g.setColour (emptyCol);
        g.strokePath (bgArc, juce::PathStrokeType (thickness,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        const bool bipolar = (bool) slider.getProperties().getWithDefault ("bipolar", false);
        const float midAngle = rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle);

        juce::Colour useFill = fillCol;
        float a0 = rotaryStartAngle;
        float a1 = angle;

        if (bipolar)
        {
            if (sliderPosProportional >= 0.5f)
            {
                const int c = (int) slider.getProperties().getWithDefault ("bipolarFillRight", (int) fillCol.getARGB());
                useFill = juce::Colour ((juce::uint32) c);
                a0 = midAngle;
                a1 = angle;
            }
            else
            {
                const int c = (int) slider.getProperties().getWithDefault ("bipolarFillLeft", (int) fillCol.getARGB());
                useFill = juce::Colour ((juce::uint32) c);
                a0 = angle;
                a1 = midAngle;
            }
        }

        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, a0, a1, true);

        g.setColour (useFill);
        g.strokePath (valueArc, juce::PathStrokeType (thickness,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

private:
    juce::Typeface::Ptr typeface;
};

//------------------------------------------------------------------------------
// Animated header from sprite sheet / single frame (assets/header.png)
class AnimatedHeader final : public juce::Component,
                             private juce::Timer
{
public:
    void setSpriteSheet (juce::Image sheetImage, int totalFrames, int fps, int columns = 0, int rows = 0)
    {
        sheet = sheetImage;
        numFrames  = juce::jmax (1, totalFrames);
        frameIndex = 0;

        frameWf = 0.0f;
        frameHf = 0.0f;
        frameAspect = 1.0f;

        if (! sheet.isValid() || sheet.getWidth() <= 0 || sheet.getHeight() <= 0)
        {
            stopTimer();
            repaint();
            return;
        }

        cols = (columns > 0 ? columns : numFrames);
        cols = juce::jmax (1, cols);

        if (rows > 0)
            rowsCount = rows;
        else
            rowsCount = (numFrames + cols - 1) / cols;

        rowsCount = juce::jmax (1, rowsCount);

        frameWf = (float) sheet.getWidth()  / (float) cols;
        frameHf = (float) sheet.getHeight() / (float) rowsCount;

        frameWf = juce::jmax (1.0f, frameWf);
        frameHf = juce::jmax (1.0f, frameHf);

        frameAspect = frameWf / frameHf;

        if (numFrames > 1)
            startTimerHz (juce::jmax (1, fps));
        else
            stopTimer();

        repaint();
    }

    void stop() { stopTimer(); }
    float getFrameAspect() const noexcept { return frameAspect; }

    void paint (juce::Graphics& g) override
    {
        if (! sheet.isValid() || numFrames <= 0 || frameWf <= 0.0f || frameHf <= 0.0f || cols <= 0 || rowsCount <= 0)
            return;

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        const int col = frameIndex % cols;
        const int row = frameIndex / cols;
        if (row >= rowsCount)
            return;

        const float sx = (float) col * frameWf;
        const float sy = (float) row * frameHf;

        auto b = getLocalBounds().toFloat();
        const float ar = (frameAspect > 0.0001f ? frameAspect : 1.0f);

        float dw = b.getWidth();
        float dh = dw / ar;

        if (dh > b.getHeight())
        {
            dh = b.getHeight();
            dw = dh * ar;
        }

        const float dx = b.getX() + (b.getWidth()  - dw) * 0.5f;
        const float dy = b.getY() + (b.getHeight() - dh) * 0.5f;

        const float bleed = juce::jmin (bleedFixPx, 0.25f * juce::jmin (frameWf, frameHf));
        const float sw    = juce::jmax (1.0f, frameWf - 2.0f * bleed);
        const float sh    = juce::jmax (1.0f, frameHf - 2.0f * bleed);

        const int dxI = juce::roundToInt (dx);
        const int dyI = juce::roundToInt (dy);
        const int dwI = juce::jmax (1, juce::roundToInt (dw));
        const int dhI = juce::jmax (1, juce::roundToInt (dh));

        const int sxI = juce::roundToInt (sx + bleed);
        const int syI = juce::roundToInt (sy + bleed);
        const int swI = juce::jmax (1, juce::roundToInt (sw));
        const int shI = juce::jmax (1, juce::roundToInt (sh));

        g.drawImage (sheet,
                     dxI, dyI, dwI, dhI,
                     sxI, syI, swI, shI,
                     false);
    }

private:
    void timerCallback() override
    {
        if (! sheet.isValid() || numFrames <= 1)
            return;

        frameIndex = (frameIndex + 1) % numFrames;
        repaint();
    }

    juce::Image sheet;

    int numFrames  = 1;
    int frameIndex = 0;

    int cols      = 1;
    int rowsCount = 1;

    float frameWf      = 0.0f;
    float frameHf      = 0.0f;
    float frameAspect  = 1.0f;

    float bleedFixPx   = 0.5f;
};

//------------------------------------------------------------------------------
// SpriteSlicer: muestra 1 frame del sheet según value01 (0..1)
class SpriteSlicer final : public juce::Component
{
public:
    void setSpriteSheet (juce::Image sheetImage, int totalFrames, int columns = 1, int rows = 0)
    {
        sheet = sheetImage;
        numFrames = juce::jmax (1, totalFrames);

        cols = juce::jmax (1, columns);
        rowsCount = (rows > 0 ? juce::jmax (1, rows) : juce::jmax (1, (numFrames + cols - 1) / cols));

        if (! sheet.isValid() || sheet.getWidth() <= 0 || sheet.getHeight() <= 0)
        {
            frameWf = frameHf = 0.0f;
            frameAspect = 1.0f;
            repaint();
            return;
        }

        frameWf = (float) sheet.getWidth()  / (float) cols;
        frameHf = (float) sheet.getHeight() / (float) rowsCount;

        frameWf = juce::jmax (1.0f, frameWf);
        frameHf = juce::jmax (1.0f, frameHf);

        frameAspect = frameWf / frameHf;

        setValue01 (1.0f);
    }

    void setValue01 (float v)
    {
        value01 = juce::jlimit (0.0f, 1.0f, v);

        const int last = juce::jmax (0, numFrames - 1);
        frameIndex = juce::jlimit (0, last,
                                   (int) std::round ((1.0f - value01) * (float) last));

        repaint();
    }

    float getFrameAspect() const noexcept { return frameAspect; }

    void paint (juce::Graphics& g) override
    {
        if (! sheet.isValid() || numFrames <= 0 || frameWf <= 0.0f || frameHf <= 0.0f || cols <= 0 || rowsCount <= 0)
            return;

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        const int col = frameIndex % cols;
        const int row = frameIndex / cols;
        if (row >= rowsCount)
            return;

        const float sx = (float) col * frameWf;
        const float sy = (float) row * frameHf;

        auto b = getLocalBounds().toFloat();
        const float ar = (frameAspect > 0.0001f ? frameAspect : 1.0f);

        float dw = b.getWidth();
        float dh = dw / ar;

        if (dh > b.getHeight())
        {
            dh = b.getHeight();
            dw = dh * ar;
        }

        const float dx = b.getX() + (b.getWidth()  - dw) * 0.5f;
        const float dy = b.getY() + (b.getHeight() - dh) * 0.5f;

        const float bleed = juce::jmin (bleedFixPx, 0.25f * juce::jmin (frameWf, frameHf));
        const float sw    = juce::jmax (1.0f, frameWf - 2.0f * bleed);
        const float sh    = juce::jmax (1.0f, frameHf - 2.0f * bleed);

        const int dxI = juce::roundToInt (dx);
        const int dyI = juce::roundToInt (dy);
        const int dwI = juce::jmax (1, juce::roundToInt (dw));
        const int dhI = juce::jmax (1, juce::roundToInt (dh));

        const int sxI = juce::roundToInt (sx + bleed);
        const int syI = juce::roundToInt (sy + bleed);
        const int swI = juce::jmax (1, juce::roundToInt (sw));
        const int shI = juce::jmax (1, juce::roundToInt (sh));

        g.drawImage (sheet,
                     dxI, dyI, dwI, dhI,
                     sxI, syI, swI, shI,
                     false);
    }

private:
    juce::Image sheet;

    int numFrames  = 1;
    int frameIndex = 0;

    int cols      = 1;
    int rowsCount = 1;

    float value01 = 1.0f;

    float frameWf     = 0.0f;
    float frameHf     = 0.0f;
    float frameAspect = 1.0f;

    float bleedFixPx  = 0.5f;
};

//------------------------------------------------------------------------------
// ✅ REEMPLAZO PEDIDO: 2 knobs (GRASA + MIX) + 2 sheets + 2 botones + fix preamp
class MinimalEditor final : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    explicit MinimalEditor (YourPluginAudioProcessor& proc)
        : juce::AudioProcessorEditor (&proc)
        , processor (proc)
        , grasaKnob ("GRASA")
        , mixKnob   ("MIX")
    {
        // Forzar tipografía global (si hay font embebida)
        if (auto* current = &juce::LookAndFeel::getDefaultLookAndFeel();
            current != &globalFontLnf)
        {
            previousDefaultLnf = current;
            juce::LookAndFeel::setDefaultLookAndFeel (&globalFontLnf);
        }

        setLookAndFeel (&knobLNF);

        // --- GRASA (control del preset, bipolar)
        grasaKnob.slider.setLookAndFeel (&knobLNF);
        grasaKnob.slider.getProperties().set ("bipolar", true);
        grasaKnob.slider.getProperties().set ("bipolarFillLeft",  (int) juce::Colour::fromString ("FF6763FD").getARGB());
        grasaKnob.slider.getProperties().set ("bipolarFillRight", (int) juce::Colour::fromString ("FF62D384").getARGB());
        grasaKnob.slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour::fromString ("FF555555"));
        grasaKnob.slider.setColour (juce::Slider::rotarySliderFillColourId,    juce::Colour::fromString ("FFFFFFFF"));
        grasaKnob.label.setFont (juce::Font (juce::FontOptions (11.0f)));
        grasaKnob.label.setLookAndFeel (&knobLNF);
        grasaKnob.slider.setDoubleClickReturnValue (true, 0.5);

        // --- MIX (dry/wet, NO bipolar)
        mixKnob.slider.setLookAndFeel (&knobLNF);
        mixKnob.slider.getProperties().remove ("bipolar");
        mixKnob.slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour::fromString ("FF555555"));
        mixKnob.slider.setColour (juce::Slider::rotarySliderFillColourId,    juce::Colour::fromString ("FFFFFFFF"));
        mixKnob.label.setFont (juce::Font (juce::FontOptions (11.0f)));
        mixKnob.label.setLookAndFeel (&knobLNF);
        mixKnob.slider.setDoubleClickReturnValue (true, 1.0);

        addAndMakeVisible (header);
        addAndMakeVisible (grasaSprite);
        addAndMakeVisible (mixSprite);
        addAndMakeVisible (grasaKnob);
        addAndMakeVisible (mixKnob);

       #if PLUGIN_HAS_ASSETS
        {
            juce::Image img;
            if (plugin::ui::loadImageFromBinaryDataByFilename ("header.png", img))
                header.setSpriteSheet (img, 1, 1, 1, 1);
        }
       #endif

        // --- Botones preset
        vaqueroBtn.setButtonText ("Vaquero");
        magoBtn.setButtonText ("Mago");

        vaqueroBtn.setClickingTogglesState (true);
        magoBtn.setClickingTogglesState (true);

        vaqueroBtn.setRadioGroupId (777);
        magoBtn.setRadioGroupId (777);

        addAndMakeVisible (vaqueroBtn);
        addAndMakeVisible (magoBtn);

        // Pointers a params
        preampParam = processor.apvts.getParameter ("preamp");
        pGrasaAtom  = processor.apvts.getRawParameterValue ("grasa");
        pMixAtom    = processor.apvts.getRawParameterValue ("mix");

        vaqueroBtn.onClick = [this]
        {
            if (vaqueroBtn.getToggleState())
                setPreampIndex (0);
        };

        magoBtn.onClick = [this]
        {
            if (magoBtn.getToggleState())
                setPreampIndex (1);
        };

        grasaAtt = std::make_unique<SliderAttachment> (processor.apvts, "grasa", grasaKnob.slider);
        mixAtt   = std::make_unique<SliderAttachment> (processor.apvts, "mix",   mixKnob.slider);

        // Cargar sheets según preset actual
        lastPresetIdx = getPreampIndex();
        loadSheetsForPreset (lastPresetIdx);

        syncButtonsFromParam();
        syncSheetsFromParams();

        startTimerHz (30);
        setSize (520, 340);
    }

    ~MinimalEditor() override
    {
        stopTimer();
        header.stop();

        if (previousDefaultLnf != nullptr)
            juce::LookAndFeel::setDefaultLookAndFeel (previousDefaultLnf);

        setLookAndFeel (nullptr);

        grasaKnob.label.setLookAndFeel (nullptr);
        grasaKnob.slider.setLookAndFeel (nullptr);
        mixKnob.label.setLookAndFeel (nullptr);
        mixKnob.slider.setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (16);

        // Header
        int headerH = 56;
        const float har = header.getFrameAspect();
        if (har > 0.01f)
        {
            headerH = juce::roundToInt ((float) area.getWidth() / har);
            headerH = juce::jlimit (40, 80, headerH);
        }

        header.setBounds (area.removeFromTop (headerH).reduced (6, 6));
        area.removeFromTop (10);

        // 2 columnas: GRASA y MIX
        auto row = area.removeFromTop (area.getHeight() - 44); // deja sitio para botones
        auto left  = row.removeFromLeft (row.getWidth() / 2).reduced (6, 0);
        auto right = row.reduced (6, 0);

        layoutColumn (left,  grasaSprite, grasaKnob);
        layoutColumn (right, mixSprite,   mixKnob);

        area.removeFromTop (10);

        // Botones
        const int btnH = 34;
        auto btnRow = area.removeFromTop (btnH);

        auto bL = btnRow.removeFromLeft (btnRow.getWidth() / 2).reduced (4, 0);
        auto bR = btnRow.reduced (4, 0);

        vaqueroBtn.setBounds (bL);
        magoBtn.setBounds (bR);
    }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    void timerCallback() override
    {
        syncButtonsFromParam();

        const int idx = getPreampIndex();
        if (idx != lastPresetIdx)
        {
            lastPresetIdx = idx;
            loadSheetsForPreset (idx);
        }

        syncSheetsFromParams();
    }

    // --- preset selector
    int getPreampIndex() const
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (preampParam))
            return choice->getIndex();

        if (preampParam == nullptr)
            return 0;

        // fallback
        const float v = preampParam->getValue();
        return juce::jlimit (0, 1, (int) std::lround (v));
    }

    // ✅ FIX PEDIDO (no usa AudioParameterChoice::getNumSteps privado)
    void setPreampIndex (int idx)
    {
        if (preampParam == nullptr)
            return;

        const int steps  = preampParam->getNumSteps();  // >= 1
        const int maxIdx = juce::jmax (1, steps - 1);

        idx = juce::jlimit (0, maxIdx, idx);

        const float norm = preampParam->convertTo0to1 ((float) idx);

        preampParam->beginChangeGesture();
        preampParam->setValueNotifyingHost (norm);
        preampParam->endChangeGesture();
    }

    void syncButtonsFromParam()
    {
        const int idx = getPreampIndex();

        const bool wantVaquero = (idx == 0);
        const bool wantMago    = (idx == 1);

        if (vaqueroBtn.getToggleState() != wantVaquero)
            vaqueroBtn.setToggleState (wantVaquero, juce::dontSendNotification);

        if (magoBtn.getToggleState() != wantMago)
            magoBtn.setToggleState (wantMago, juce::dontSendNotification);
    }

    // --- Sheets
    static int inferVerticalFrames (const juce::Image& img) noexcept
    {
        const int w = img.getWidth();
        const int h = img.getHeight();
        if (w > 0 && h > 0 && (h % w) == 0)
            return juce::jmax (1, h / w);

        return 1;
    }

    static bool tryLoadSheet (const juce::StringArray& candidates, juce::Image& out)
    {
       #if PLUGIN_HAS_ASSETS
        for (auto c : candidates)
            if (plugin::ui::loadImageFromBinaryDataByFilename (c, out))
                return true;
       #endif
        return false;
    }

    void loadSheetsForPreset (int presetIdx)
    {
       #if PLUGIN_HAS_ASSETS
        juce::Image gImg, mImg;

        // GRASA sheet (por preset)
        juce::StringArray grasaCands;
        if (presetIdx == 0) // Vaquero
        {
            grasaCands.add ("ibai.png");
            grasaCands.add ("vaquero.png");
            grasaCands.add ("vaquero_sheet.png");
        }
        else // Mago
        {
            grasaCands.add ("mago.png");
            grasaCands.add ("mago_sheet.png");
            grasaCands.add ("ibai_mago.png");
            grasaCands.add ("ibai.png");
        }

        if (! tryLoadSheet (grasaCands, gImg))
            plugin::ui::loadImageFromBinaryDataByFilename ("ibai.png", gImg);

        // MIX sheet (si existe). Si no, reutiliza el de GRASA.
        juce::StringArray mixCands;
        mixCands.add ("mix.png");
        mixCands.add ("mix_sheet.png");

        if (! tryLoadSheet (mixCands, mImg))
            mImg = gImg;

        if (gImg.isValid())
        {
            const int frames = inferVerticalFrames (gImg);
            grasaSprite.setSpriteSheet (gImg, frames, 1, frames);
        }

        if (mImg.isValid())
        {
            const int frames = inferVerticalFrames (mImg);
            mixSprite.setSpriteSheet (mImg, frames, 1, frames);
        }
       #else
        juce::ignoreUnused (presetIdx);
       #endif
    }

    void syncSheetsFromParams()
    {
        if (pGrasaAtom != nullptr)
            grasaSprite.setValue01 (pGrasaAtom->load());

        if (pMixAtom != nullptr)
            mixSprite.setValue01 (pMixAtom->load());
    }

    static void layoutColumn (juce::Rectangle<int> col, SpriteSlicer& sprite, plugin::ui::LabeledKnob& knob)
    {
        const int spriteH = juce::jmin (col.getWidth(), 200);
        auto top = col.removeFromTop (spriteH);
        sprite.setBounds (top);

        col.removeFromTop (8);

        const int knobH = juce::jmin (col.getHeight(), 160);
        knob.setBounds (col.removeFromTop (knobH));
    }

private:
    YourPluginAudioProcessor& processor;

    KnobLNF knobLNF;

    plugin::ui::GlobalFontLookAndFeel globalFontLnf;
    juce::LookAndFeel* previousDefaultLnf = nullptr;

    AnimatedHeader header;

    // Sheets
    SpriteSlicer grasaSprite;
    SpriteSlicer mixSprite;

    // Knobs
    plugin::ui::LabeledKnob grasaKnob;
    plugin::ui::LabeledKnob mixKnob;

    // Buttons
    juce::TextButton vaqueroBtn;
    juce::TextButton magoBtn;

    // Params
    juce::RangedAudioParameter* preampParam = nullptr;
    const std::atomic<float>* pGrasaAtom = nullptr;
    const std::atomic<float>* pMixAtom   = nullptr;

    int lastPresetIdx = -1;

    std::unique_ptr<SliderAttachment> grasaAtt;
    std::unique_ptr<SliderAttachment> mixAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MinimalEditor)
};

} // namespace

//==============================================================================
// Editor factory
juce::AudioProcessorEditor* YourPluginAudioProcessor::createEditor()
{
    return new MinimalEditor (*this);
}




