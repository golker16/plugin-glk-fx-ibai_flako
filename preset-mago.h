#pragma once

// preset-mago.h
// ✅ Minimal (NO distorsión). El knob "mix" es bipolar:
//  - Centro (0.5): neutro
//  - Izquierda: más "foco" (medios) y un toque menos de aire
//  - Derecha: más "aire" y un toque menos de medios

#include <cmath>
#include "funciones.h"

struct Preset_Mago
{
    static constexpr const char* kDisplayName = "Mago";

    //--------------------------------------------------------------------------
    // Biquad (RBJ cookbook)
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = z2 = 0.0f; }

        float process (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        static Biquad makePeak (float sr, float freq, float q, float gainDb) noexcept
        {
            const float A  = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = 2.0f * juce::MathConstants<float>::pi * (freq / sr);
            const float cs = std::cos (w0);
            const float sn = std::sin (w0);
            const float alpha = sn / (2.0f * juce::jmax (0.001f, q));

            const float b0 = 1.0f + alpha * A;
            const float b1 = -2.0f * cs;
            const float b2 = 1.0f - alpha * A;
            const float a0 = 1.0f + alpha / A;
            const float a1 = -2.0f * cs;
            const float a2 = 1.0f - alpha / A;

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

        // Curva IZQUIERDA (foco)
        Biquad l_mid;
        Biquad l_air;

        // Curva DERECHA (aire)
        Biquad r_mid;
        Biquad r_air;

        void reset() noexcept
        {
            l_mid.reset(); l_air.reset();
            r_mid.reset(); r_air.reset();
        }
    };

    static void prepare (State& st, float sampleRate)
    {
        st.sr = (sampleRate > 1000.0f ? sampleRate : 48000.0f);

        // Izq: +medios (foco) y -aire suave
        st.l_mid = Biquad::makePeak      (st.sr, 900.0f, 0.85f, +2.0f);
        st.l_air = Biquad::makeHighShelf (st.sr, 11000.0f, 0.707f, -1.2f);

        // Der: -medios suave y +aire
        st.r_mid = Biquad::makePeak      (st.sr, 900.0f, 0.85f, -1.6f);
        st.r_air = Biquad::makeHighShelf (st.sr, 11000.0f, 0.707f, +3.0f);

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

        float left  = st.l_air.process (st.l_mid.process (x));
        float right = st.r_air.process (st.r_mid.process (x));

        float y = x;
        if (s < 0.0f)
        {
            const float a = -s;
            y = x + a * (left - x);
        }
        else
        {
            const float a = s;
            y = x + a * (right - x);
        }

        return plugin::softClipSafety (y);
    }
};
