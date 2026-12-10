// voxIVO — SINTETIZADOR INTERNO (el «carrier»): toca el acorde que la voz va a moldear.
// Diente de sierra y pulso sin aliasing (PolyBLEP), dos osciladores por voz (unísono para la anchura),
// deslizamiento de tono (GLIDE) y entradas/salidas de voz con rampa (sin clics al cambiar de acorde).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Harmony.h"

namespace voxivo
{
class CarrierSynth
{
public:
    static constexpr int kMaxVoices = 8;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        ampStep = (float) (1.0 / (0.012 * sr));    // 12 ms de entrada/salida de cada voz
        for (auto& v : voices) v = Voice {};
        rng = 0x12345678u;
    }

    // notas midi (de grave a agudo, la última es la melodía). Se aplica al instante; el deslizamiento lo hace GLIDE.
    void setNotes (const NoteList& notes)
    {
        const int n = std::min ((int) notes.size(), kMaxVoices);
        // la melodía siempre en la última voz física; las de abajo se reparten desde la penúltima hacia abajo
        for (int i = 0; i < kMaxVoices; ++i)
        {
            auto& v = voices[(size_t) i];
            const int idx = i - (kMaxVoices - n);   // voz física i ↔ nota idx
            if (idx >= 0)
            {
                const double target = std::log2 (440.0) + (notes[idx] - 69) / 12.0;
                if (! v.active || v.amp <= 0.0f) v.logHz = target;   // una voz que entra empieza ya en su nota
                v.target = target; v.active = true;
                v.melody = idx == n - 1;
                v.bass = idx == 0 && n >= 5;
            }
            else v.active = false;
        }
        numActive = n;
    }

    // glide 0..1, width 0..1, morph 0..1 (talkbox → vocoder)
    void setShape (float glide, float width, float morph)
    {
        const double tau = 0.32 * (double) glide * glide;    // 0 .. 320 ms
        glideCoef = tau <= 1e-4 ? 1.0 : 1.0 - std::exp (-1.0 / (tau * sr));
        targetWidth = width; targetMorph = morph;
    }

    void render (float& outL, float& outR) noexcept
    {
        width += 0.0005f * (targetWidth - width);
        morph += 0.0005f * (targetMorph - morph);
        const double det = (0.0003 + 0.0075 * width) / 12.0;   // ± cents del unísono (en octavas): 0,4 .. 9,4 cents
        const float pulseAmt = 0.30f * morph, noiseAmt = 0.06f * morph;
        float l = 0.0f, r = 0.0f;
        int harmonyIdx = 0;
        for (auto& v : voices)
        {
            if (! v.active && v.amp <= 0.0f) continue;
            v.amp = v.active ? std::min (1.0f, v.amp + ampStep) : std::max (0.0f, v.amp - ampStep);
            v.logHz += glideCoef * (v.target - v.logHz);
            const double hz = std::exp2 (v.logHz);
            const double incA = std::min (0.45, hz * std::exp2 (-det) / sr), incB = std::min (0.45, hz * std::exp2 (det) / sr);
            const float a = osc (v.phA, incA, pulseAmt), b = osc (v.phB, incB, pulseAmt);
            // nivel: la melodía manda; el bajo, algo menos; las voces de dentro, por debajo de la melodía
            const float g = v.amp * (v.melody ? 1.0f : (v.bass ? 0.8f : 0.62f));
            // estéreo: la melodía en el centro (sus dos osciladores abiertos), el resto alterna a cada lado
            float pan = 0.0f;
            if (! v.melody && ! v.bass) pan = (harmonyIdx++ % 2 == 0 ? -0.55f : 0.55f) * width;
            const float spread = 0.7f * width;
            const float pa = std::clamp (pan - spread, -1.0f, 1.0f), pb = std::clamp (pan + spread, -1.0f, 1.0f);
            l += g * 0.5f * (a * panL (pa) + b * panL (pb));
            r += g * 0.5f * (a * panR (pa) + b * panR (pb));
        }
        // un poco de aire (ruido) en el lado vocoder: ayuda a las consonantes
        rng = rng * 1664525u + 1013904223u;
        const float nz = ((float) (rng >> 9) / 4194304.0f - 1.0f) * noiseAmt * (numActive > 0 ? 1.0f : 0.0f);
        outL = l + nz; outR = r + nz;
    }

private:
    struct Voice
    {
        double logHz = 8.0, target = 8.0, phA = 0.0, phB = 0.37;
        float amp = 0.0f;
        bool active = false, melody = false, bass = false;
    };
    static float panL (float p) { return std::cos ((p + 1.0f) * 0.25f * 3.14159265f) * 1.41421356f; }
    static float panR (float p) { return std::sin ((p + 1.0f) * 0.25f * 3.14159265f) * 1.41421356f; }
    static double blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    // diente de sierra + algo de pulso (lado vocoder), sin aliasing
    static float osc (double& ph, double inc, float pulseAmt) noexcept
    {
        ph += inc; if (ph >= 1.0) ph -= 1.0;
        double saw = 2.0 * ph - 1.0 - blep (ph, inc);
        double sq = ph < 0.5 ? 1.0 : -1.0;
        sq += blep (ph, inc);
        double p2 = ph + 0.5; if (p2 >= 1.0) p2 -= 1.0;
        sq -= blep (p2, inc);
        return (float) ((1.0 - pulseAmt) * saw + pulseAmt * sq);
    }

    double sr = 48000.0, glideCoef = 1.0;
    float ampStep = 0.001f, width = 0.5f, targetWidth = 0.5f, morph = 0.35f, targetMorph = 0.35f;
    std::array<Voice, kMaxVoices> voices {};
    int numActive = 0;
    uint32_t rng = 0x12345678u;
};
} // namespace voxivo
