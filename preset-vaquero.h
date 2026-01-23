#pragma once

// preset-vaquero.h
// ✅ Minimal (NO distorsión). El knob "mix" es bipolar:
//  - Centro (0.5): neutro
//  - Izquierda: más "cuerpo" (grave) y menos brillo
//  - Derecha: más "presencia/aire" y menos grave

#include <cmath>
#include "funciones.h"

struct Preset_Vaquero
{
    static constexpr const char* kDisplayName = "Vaquero";

    //--------------------------------------------------------------------------
    // Biquad (RBJ cookbook)
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f; // a0 normalizado a 1
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = z2 = 0.0f; }

        float process (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        static Biquad makeLowShelf (float sr, float freq, float q, float gainDb) noexcept
        {
            const float A  = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * (freq / sr);
            const float cs = std::cos (w0);
            const float sn = std::sin (w0);
            const float alpha = sn / (2.0f * juce::jmax (0.001f, q));
            const float beta  = 2.0f * std::sqrt (A) * alpha;

            const float b0 =    A * ((A + 1.0f) - (A - 1.0f) * cs + beta);
            const float b1 =  2*A * ((A - 1.0f) - (A + 1.0f) * cs);
            const float b2 =    A * ((A + 1.0f) - (A - 1.0f) * cs - beta);
            const float a0 =        (A + 1.0f) + (A - 1.0f) * cs + beta;
            const float a1 =   -2 * ((A - 1.0f) + (A + 1.0f) * cs);
            const float a2 =        (A + 1.0f) + (A - 1.0f) * cs - beta;

            Biquad f;
            f.b0 = b0 / a0; f.b1 = b1 / a0; f.b2 = b2 / a0;
            f.a1 = a1 / a0; f.a2 = a2 / a0;
            return f;
        }

        static Biquad makeHighShelf (float sr, float freq, float q, float gainDb) noexcept
        {
            const float A  = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * (freq / sr);
            const float cs = std::cos (w0);
            const float sn = std::sin (w0);
            const float alpha = sn / (2.0f * juce::jmax (0.001f, q));
            const float beta  = 2.0f * std::sqrt (A) * alpha;

            const float b0 =    A * ((A + 1.0f) + (A - 1.0f) * cs + beta);
            const float b1 = -2*A * ((A - 1.0f) + (A + 1.0f) * cs);
            const float b2 =    A * ((A + 1.0f) + (A - 1.0f) * cs - beta);
            const float a0 =        (A + 1.0f) - (A - 1.0f) * cs + beta;
            const float a1 =    2 * ((A - 1.0f) - (A + 1.0f) * cs);
            const float a2 =        (A + 1.0f) - (A - 1.0f) * cs - beta;

            Biquad f;
            f.b0 = b0 / a0; f.b1 = b1 / a0; f.b2 = b2 / a0;
            f.a1 = a1 / a0; f.a2 = a2 / a0;
            return f;
        }
    };

    struct State
    {
        float sr = 48000.0f;

        // Curva IZQUIERDA (cuerpo)
        Biquad l_low;
        Biquad l_high;

        // Curva DERECHA (presencia/aire)
        Biquad r_low;
        Biquad r_high;

        void reset() noexcept
        {
            l_low.reset();  l_high.reset();
            r_low.reset();  r_high.reset();
        }
    };

    static void prepare (State& st, float sampleRate)
    {
        st.sr = (sampleRate > 1000.0f ? sampleRate : 48000.0f);

        // Curvas fijas, suaves.
        // Izq: +cuerpo (low shelf) y un toque menos de brillo (high shelf)
        st.l_low  = Biquad::makeLowShelf  (st.sr, 140.0f, 0.707f, +2.5f);
        st.l_high = Biquad::makeHighShelf (st.sr, 6500.0f, 0.707f, -1.5f);

        // Der: -cuerpo y +presencia
        st.r_low  = Biquad::makeLowShelf  (st.sr, 140.0f, 0.707f, -1.5f);
        st.r_high = Biquad::makeHighShelf (st.sr, 6500.0f, 0.707f, +2.5f);

        reset (st);
    }

    static void reset (State& st)
    {
        st.reset();
    }

    static float process (State& st, float x, const plugin::Knobs& k) noexcept
    {
        const float grasa01 = plugin::clamp01 (k.grasa01);
        const float s = (grasa01 - 0.5f) * 2.0f; // -1..+1

        // procesamos ambas curvas (fijo) y mezclamos según s
        float left  = st.l_high.process (st.l_low.process (x));
        float right = st.r_high.process (st.r_low.process (x));

        float y = x;
        if (s < 0.0f)
        {
            const float a = -s; // 0..1
            y = x + a * (left - x);
        }
        else
        {
            const float a = s; // 0..1
            y = x + a * (right - x);
        }

        return plugin::softClipSafety (y);
    }
};

