// voxIVO — voz cantada sintética para las pruebas (sin archivos externos).
// Pulsos glotales filtrados por tres formantes de vocal, vibrato, notas un poco desafinadas, consonantes («s»,
// «t»), respiración y silencios entre frases. Cada nota sabe qué altura canta de verdad.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace voxtest
{
struct Svf
{
    double ic1 = 0, ic2 = 0;
    double bp (double x, double f, double q, double sr)
    {
        const double g = std::tan (3.14159265358979 * std::min (f, sr * 0.45) / sr), k = 1.0 / q;
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return v1;
    }
};

struct Note { double t0, t1, midi; int vowel; bool sibilant; };

struct Sung
{
    std::vector<float> l, r;
    std::vector<Note> notes;
    double sr;
};

// vocales: a, e, i, o, u (F1, F2, F3)
inline const double* vowelFormants (int v)
{
    static const double f[5][3] = { { 800, 1200, 2600 }, { 500, 1900, 2600 }, { 300, 2300, 3000 }, { 500, 900, 2500 }, { 320, 800, 2500 } };
    return f[((v % 5) + 5) % 5];
}

// Canta una lista de notas (midi con decimales: la desafinación va incluida)
inline Sung sing (const std::vector<Note>& notes, double sr, double tail = 0.4, float level = 0.3f)
{
    Sung s; s.sr = sr; s.notes = notes;
    const double end = notes.empty() ? tail : notes.back().t1 + tail;
    const int n = (int) (end * sr);
    s.l.assign ((size_t) n, 0.0f); s.r.assign ((size_t) n, 0.0f);
    Svf f1, f2, f3, sib;
    double ph = 0;
    uint32_t rng = 777;
    auto noise = [&] { rng = rng * 1664525u + 1013904223u; return ((rng >> 8) / 8388608.0 - 1.0); };
    double prevF[3] = { 800, 1200, 2600 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const Note* cur = nullptr;
        for (auto& nt : notes) if (t >= nt.t0 && t < nt.t1) { cur = &nt; break; }
        double amp = 0, f0 = 200, cons = 0;
        double F[3] = { prevF[0], prevF[1], prevF[2] };
        if (cur != nullptr)
        {
            const double u = t - cur->t0, left = cur->t1 - t;
            const double att = cur->sibilant ? 0.07 : 0.0;          // la «s» va antes de la vocal
            amp = std::clamp ((u - att) / 0.025, 0.0, 1.0) * std::clamp (left / 0.05, 0.0, 1.0);
            const double vib = u > 0.25 ? 0.25 * std::sin (2 * 3.14159265 * 5.2 * t) : 0.0;   // vibrato de ±25 cents
            f0 = 440.0 * std::pow (2.0, (cur->midi + vib - 69.0) / 12.0);
            if (cur->sibilant && u < att + 0.01) cons = std::clamp (1.0 - std::abs (u - att * 0.5) / (att * 0.6), 0.0, 1.0);
            const double* v = vowelFormants (cur->vowel);
            for (int k = 0; k < 3; ++k) { prevF[k] += 0.004 * (v[k] - prevF[k]); F[k] = prevF[k]; }
        }
        ph += f0 / sr;
        double glott = 0;
        if (ph >= 1.0) { ph -= 1.0; glott = 1.0; }
        glott += 0.002 * noise();                                        // respiración
        double vtx = 1.6 * f1.bp (glott, F[0], 6, sr) + 1.0 * f2.bp (glott, F[1], 9, sr) + 0.45 * f3.bp (glott, F[2], 12, sr);
        double v = vtx * amp * 6.0;
        const double c = sib.bp (noise(), 6500, 1.2, sr) * cons * 0.35;   // «s»
        const double floorNoise = 0.00003 * noise();                      // ruido de fondo (−90 dB)
        s.l[(size_t) i] = (float) ((v + c) * level + floorNoise);
        s.r[(size_t) i] = (float) ((v * 0.97 + c * 1.03) * level + floorNoise);
    }
    return s;
}

// Melodía en Fa menor (desafinada a propósito unos cents, como un cantante real)
inline std::vector<Note> melodyFMinor (double start = 0.2, int repeats = 3)
{
    //                         F4    G4     Ab4    C5     Bb4    Ab4    G4     F4     Eb4    F4
    const double m[] = { 65.1, 66.9, 68.12, 72.05, 69.9, 68.0, 67.1, 64.92, 63.1, 65.0 };
    std::vector<Note> v;
    double t = start;
    for (int r = 0; r < repeats; ++r)
        for (int i = 0; i < 10; ++i)
        {
            const double d = (i == 3 || i == 9) ? 0.7 : 0.42;
            v.push_back ({ t, t + d, m[i], i % 5, i == 0 || i == 5 });
            t += d + (i == 4 ? 0.25 : 0.06);
        }
    return v;
}
} // namespace voxtest
