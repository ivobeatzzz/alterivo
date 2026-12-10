// voxIVO — DETECTOR DE TONO (YIN) sobre la voz filtrada y diezmada a ~12 kHz.
// Devuelve el tono de la ventana de los últimos ~30 ms (su centro va `centreDelay()` muestras por detrás de
// la entrada; el motor retrasa la voz eso mismo para que el sintetizador quede alineado con ella).
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace voxivo
{
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void lowpass (double fc, double q, double sr)
    {
        const double w = 2.0 * 3.14159265358979323846 * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (1.0 - c) * 0.5 / a0; b1 = (1.0 - c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    void highpass (double fc, double q, double sr)
    {
        const double w = 2.0 * 3.14159265358979323846 * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (1.0 + c) * 0.5 / a0; b1 = -(1.0 + c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    float process (float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
};

struct PitchResult
{
    float hz = 0.0f;          // 0 = sin tono
    float aperiodicity = 1.0f;   // valor YIN en el mínimo (0 = periódico perfecto)
    float levelDb = -120.0f;  // nivel de la ventana
};

class PitchDetector
{
public:
    static constexpr double kMinHz = 65.0, kMaxHz = 1100.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::lround (sr / 12000.0));
        fsd = sr / decim;
        tauMax = (int) std::ceil (fsd / kMinHz);
        tauMin = std::max (2, (int) std::floor (fsd / kMaxHz));
        win = (int) std::lround (fsd * 0.014);
        total = tauMax + win + 2;
        buf.assign ((size_t) total * 2, 0.0f);
        d.assign ((size_t) tauMax + 2, 0.0f);
        lp1.lowpass (1200.0, 0.5412, sr); lp2.lowpass (1200.0, 1.3066, sr);   // Butterworth de 4º orden
        reset();
    }
    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        lp1.reset(); lp2.reset();
        phase = 0; pos = 0;
    }
    // retardo (en muestras de entrada) del centro de la ventana analizada respecto a la última muestra
    int centreDelay() const { return total * decim / 2; }

    void push (float x) noexcept
    {
        const float y = lp2.process (lp1.process (x));
        if (++phase >= decim)
        {
            phase = 0;
            buf[(size_t) pos] = y; buf[(size_t) (pos + total)] = y;   // doble copia: la ventana siempre es contigua
            if (++pos >= total) pos = 0;
        }
    }

    PitchResult analyse() noexcept
    {
        PitchResult r;
        const float* x = buf.data() + pos;   // las `total` muestras más recientes, de la más antigua a la última
        double e = 0;
        for (int i = 0; i < total; ++i) e += (double) x[i] * x[i];
        r.levelDb = (float) (10.0 * std::log10 (e / total + 1e-20));
        if (r.levelDb < -72.0f) return r;
        // función diferencia normalizada (CMNDF)
        double running = 0;
        d[0] = 1.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0;
            for (int j = 0; j < win; ++j) { const float df = x[j] - x[j + tau]; s += (double) df * df; }
            running += s;
            d[(size_t) tau] = running > 0 ? (float) (s * tau / running) : 1.0f;
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (d[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0)
        {
            float mn = 2.0f;
            for (int tau = tauMin; tau < tauMax; ++tau) if (d[(size_t) tau] < mn) { mn = d[(size_t) tau]; best = tau; }
            if (mn > 0.35f) { r.aperiodicity = mn; return r; }
        }
        // interpolación parabólica alrededor del mínimo
        double t = best;
        if (best > 1 && best < tauMax)
        {
            const double a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1e-12) t = best + 0.5 * (a - c) / den;
        }
        r.aperiodicity = d[(size_t) best];
        r.hz = (float) (fsd / t);
        if (r.hz < kMinHz * 0.97 || r.hz > kMaxHz * 1.03) r.hz = 0.0f;
        return r;
    }

private:
    double sr = 48000, fsd = 12000;
    int decim = 4, tauMax = 185, tauMin = 11, win = 168, total = 355, phase = 0, pos = 0;
    std::vector<float> buf, d;
    Biquad lp1, lp2;
};
} // namespace voxivo
