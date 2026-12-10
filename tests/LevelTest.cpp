// alterIVO — PRUEBA DE NIVEL Y TRANSPARENCIA (plugin completo, con JUCE).
// Neutro idéntico muestra a muestra; formante, pitch, modos, drive y mix sin cambiar el volumen; automatización sin clics.
// Usa la voz sintética de reverseIVO/tests/Voice.h. Compilar como app de consola de JUCE con Source/, reverseIVO/Source y reverseIVO/tests.
#include "PluginProcessor.h"
#include "Voice.h"
#include <cstdio>
#include <functional>
using namespace reverseivo;
static int fails = 0;
static float inGain = 1.0f;
static void expect (bool ok, const char* fmt, double a = 0, double b = 0) { std::printf ("  %s ", ok ? "OK   " : "FALLA"); std::printf (fmt, a, b); std::printf ("\n"); if (! ok) ++fails; }

struct Run { std::vector<float> inL, inR, outL, outR; int lat = 0; double sr; };
using Auto = std::function<void (AlterIvoProcessor&, double t)>;
static Run run (double sr, int block, Auto setup, Auto automate = nullptr, int reps = 4, bool mono = false)
{
    AlterIvoProcessor p;
    const int ch = mono ? 1 : 2;
    AlterIvoProcessor::BusesLayout lay; lay.inputBuses.add (mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo()); lay.outputBuses.add (lay.inputBuses[0]);
    p.setBusesLayout (lay);
    p.setRateAndBufferSizeDetails (sr, block);
    setup (p, 0);
    p.prepareToPlay (sr, block);
    Run r; r.sr = sr; r.lat = p.getLatencySamples();
    auto v = makeVoice (sr);
    for (auto& x : v.l) x *= inGain; for (auto& x : v.r) x *= inGain;
    for (int k = 0; k < reps; ++k) { r.inL.insert (r.inL.end(), v.l.begin(), v.l.end()); r.inR.insert (r.inR.end(), v.r.begin(), v.r.end()); }
    const int N = (int) r.inL.size();
    juce::AudioBuffer<float> b (ch, block); juce::MidiBuffer m;
    for (int pos = 0; pos < N; pos += block)
    {
        const int n = std::min (block, N - pos);
        b.setSize (ch, n, false, false, true);
        for (int i = 0; i < n; ++i) { b.setSample (0, i, r.inL[pos + i]); if (ch > 1) b.setSample (1, i, r.inR[pos + i]); }
        if (automate) automate (p, pos / sr);
        p.processBlock (b, m);
        for (int i = 0; i < n; ++i) { r.outL.push_back (b.getSample (0, i)); r.outR.push_back (ch > 1 ? b.getSample (1, i) : b.getSample (0, i)); }
    }
    if (mono) r.inR = r.inL;
    return r;
}
static void set (AlterIvoProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
// nivel (dB) de entrada alineada y salida en una ventana [a,b) segundos
static double lvl (const std::vector<float>& x, int a, int b) { double e = 0; for (int i = std::max (0, a); i < b && i < (int) x.size(); ++i) e += (double) x[i] * x[i]; return 10 * std::log10 (e / std::max (1, b - a) + 1e-20); }
static double diffDb (const Run& r, double t0, double t1)
{
    const int a = (int) (t0 * r.sr), b = (int) (t1 * r.sr);
    std::vector<float> inA (r.inL.size() + r.lat, 0.0f); for (size_t i = 0; i < r.inL.size(); ++i) inA[i + r.lat] = r.inL[i];
    std::vector<float> o, in; for (int i = a; i < b; ++i) { o.push_back (r.outL[i] + r.outR[i]); in.push_back (inA[i] + (r.inR[std::max (0, i - r.lat)])); }
    return lvl (o, 0, (int) o.size()) - lvl (in, 0, (int) in.size());
}
static bool finite (const Run& r) { for (size_t i = 0; i < r.outL.size(); ++i) if (! std::isfinite (r.outL[i]) || ! std::isfinite (r.outR[i])) return false; return true; }
static double peakDb (const Run& r) { float p = 0; for (size_t i = 0; i < r.outL.size(); ++i) p = std::max (p, std::max (std::abs (r.outL[i]), std::abs (r.outR[i]))); return 20 * std::log10 (p + 1e-12); }
// peor «escalón» de nivel: ventanas de 20 ms, salida vs entrada, en tramos con voz
static double worstStep (const Run& r, double from)
{
    const int w = (int) (0.02 * r.sr); double worst = 0;
    for (int a = (int) (from * r.sr); a + w < (int) r.outL.size(); a += w)
    {
        const int ai = a - r.lat; if (ai < 0) continue;
        const double li = lvl (r.inL, ai, ai + w); if (li < -30) continue;   // sólo con voz clara
        worst = std::max (worst, std::abs (lvl (r.outL, a, a + w) - li));
    }
    return worst;
}
// clics: salto de muestra mucho mayor que el de su entorno (comparado con lo que ya tiene la entrada)
static double clickAt = 0;
static double clickRatio (const std::vector<float>& x, int from)
{
    double worst = 0; clickAt = 0; const int W = 256;
    for (int i = from + W; i + W < (int) x.size(); i += 7)
    {
        const double d = std::abs (x[i] - 2 * x[i - 1] + x[i - 2]);
        double m = 1e-6; for (int k = i - W; k < i + W; k += 4) m += std::abs (x[k] - 2 * x[k - 1] + x[k - 2]);
        m /= (2 * W / 4);
        if (lvl (x, i - W, i + W) > -45 && d / m > worst) { worst = d / m; clickAt = i; }
    }
    return worst;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI g;
    const double T = 2.4 * 4;
    std::printf ("== 1. Neutro: con todo a 0 (o la macro de Ableton en reposo) la voz sale idéntica\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int bl : { 64, 333, 512, 2048 })
            for (float f : { 0.0f, -0.094f, 0.094f })
            {
                auto r = run (sr, bl, [&] (auto& p, double) { set (p, "formant", f); set (p, "pitch", -f); });
                double err = 0; for (size_t i = r.lat; i < r.outL.size(); ++i) err = std::max (err, (double) std::abs (r.outL[i] - r.inL[i - r.lat]) + std::abs (r.outR[i] - r.inR[i - r.lat]));
                if (err > 0) expect (false, "sr %.0f bloque %.0f no es idéntica", sr, bl);
            }
    expect (true, "idéntica muestra a muestra a 44,1/48/96 kHz, bloques 64/333/512/2048, macro en ±0,09");
    { auto r = run (48000, 512, [] (auto& p, double) { set (p, "formant", 0.05f); }, nullptr, 4, true);
      double err = 0; for (size_t i = r.lat; i < r.outL.size(); ++i) err = std::max (err, (double) std::abs (r.outL[i] - r.inL[i - r.lat])); expect (err == 0, "pista mono: idéntica (error %.1e)", err); }

    std::printf ("== 2. Formante: el volumen no cambia al moverlo (voz estable, 0,5 s ignorados al principio)\n");
    double worstF = 0, worstFat = 0;
    for (float f = -12; f <= 12.01f; f += 1.0f)
    {
        if (std::abs (f) < 0.1f) continue;
        auto r = run (48000, 512, [&] (auto& p, double) { set (p, "formant", f); });
        const double d = diffDb (r, 2.4, T);
        std::printf ("     formante %+5.1f → %+.2f dB  pico %.1f dBFS\n", f, d, peakDb (r));
        if (std::abs (d) > std::abs (worstF)) { worstF = d; worstFat = f; }
        if (! finite (r)) expect (false, "NaN con formante %.1f", f);
    }
    expect (std::abs (worstF) <= 1.0, "formante en todo el recorrido: peor diferencia %+.2f dB (en %+.0f)", worstF, worstFat);

    std::printf ("== 3. Automatización de la macro (como en Ableton)\n");
    {
        auto r = run (48000, 512, [] (auto& p, double) {}, [] (auto& p, double t) { set (p, "formant", t < 2.4 ? 0.0f : (float) std::max (-6.0, -(t - 2.4) * 2.0)); });
        expect (std::abs (diffDb (r, 0.2, 2.4)) < 0.01, "antes de mover la macro: mismo nivel (%+.2f dB)", diffDb (r, 0.2, 2.4));
        expect (std::abs (diffDb (r, 2.4, 5.4)) <= 1.0, "mientras sube de 0 a −6: %+.2f dB", diffDb (r, 2.4, 5.4));
        expect (std::abs (diffDb (r, 5.4, T)) <= 1.0, "ya en −6: %+.2f dB", diffDb (r, 5.4, T));
        auto st = run (48000, 512, [] (auto& p, double) { set (p, "formant", -6); });
        const double wsStatic = worstStep (st, 0.3);
        std::printf ("     (referencia: formante fijo en −6, sin mover nada: peor diferencia en 20 ms %.2f dB)\n", wsStatic);
        const double ws = worstStep (r, 0.3); expect (ws <= wsStatic + 0.5, "peor escalón de nivel en 20 ms frente a la voz original: %.2f dB", ws);
        const double ci = clickRatio (r.inL, 0), co = clickRatio (r.outL, r.lat);
        expect (co <= ci * 1.6 + 2, "sin clics al entrar el efecto (salto %.1f frente a %.1f en la voz original)", co, ci);
    }
    {
        // saltos bruscos de la macro (0 → −4 → 0 → +5 → 0) cada 0,6 s
        auto r = run (48000, 256, [] (auto& p, double) {}, [] (auto& p, double t) { const float v[] = { 0, -4, 0, 5, 0, -8, 0, 3 }; set (p, "formant", v[(int) (t / 0.6) % 8]); });
        const double ci = clickRatio (r.inL, 0), co = clickRatio (r.outL, r.lat);
        expect (co <= ci * 1.6 + 2, "macro a saltos encendiendo y apagando el efecto: sin clics (%.1f frente a %.1f)", co, ci);
        expect (std::abs (diffDb (r, 0.3, T)) <= 1.0, "macro a saltos: nivel medio %+.2f dB", diffDb (r, 0.3, T));
        expect (worstStep (r, 0.3) <= 4.5, "macro a saltos: peor escalón %.2f dB", worstStep (r, 0.3));
    }

    std::printf ("== 4. Pitch, Link, modos, Drive, Mix\n");
    for (float pt : { -12.0f, -5.0f, 3.0f, 7.0f, 12.0f })
    {
        auto r = run (48000, 512, [&] (auto& p, double) { set (p, "pitch", pt); });
        expect (std::abs (diffDb (r, 2.4, T)) <= 1.5 && finite (r), "pitch %+.0f: %+.2f dB", pt, diffDb (r, 2.4, T));
    }
    { auto r = run (48000, 512, [] (auto& p, double) { set (p, "pitch", 5); set (p, "link", 1); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.5, "Link (ardilla +5): %+.2f dB", diffDb (r, 2.4, T)); }
    for (int mode : { 1, 2 }) { auto r = run (48000, 512, [&] (auto& p, double) { set (p, "mode", (float) mode); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.5 && finite (r), mode == 1 ? "Quantize: %+.2f dB" : "Robot: %+.2f dB", diffDb (r, 2.4, T)); }
    for (float d : { 25.0f, 60.0f, 100.0f }) { auto r = run (48000, 512, [&] (auto& p, double) { set (p, "drive", d); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.5 && peakDb (r) < 0.0, "drive %.0f %%: %+.2f dB", d, diffDb (r, 2.4, T)); }
    inGain = 0.1f;
    for (float d : { 30.0f, 100.0f }) { auto r = run (48000, 512, [&] (auto& p, double) { set (p, "drive", d); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.5, "drive %.0f %% con voz 20 dB más baja: %+.2f dB", d, diffDb (r, 2.4, T)); }
    for (float f : { -6.0f, 6.0f }) { auto r = run (48000, 512, [&] (auto& p, double) { set (p, "formant", f); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.0, "formante %+.0f con voz 20 dB más baja: %+.2f dB", f, diffDb (r, 2.4, T)); }
    inGain = 3.0f;
    for (float f : { -6.0f, 6.0f }) { auto r = run (48000, 512, [&] (auto& p, double) { set (p, "formant", f); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.0, "formante %+.0f con voz +10 dB (por encima de 0 dBFS, coma flotante): %+.2f dB", f, diffDb (r, 2.4, T)); }
    inGain = 1.0f;
    { auto r = run (48000, 512, [] (auto& p, double) {}, [] (auto& p, double t) { set (p, "drive", t < 2.4 ? 0.0f : (float) std::min (100.0, (t - 2.4) * 40.0)); });
      const double ci = clickRatio (r.inL, 0), co = clickRatio (r.outL, r.lat);
      std::printf ("     clic en %.4f s\n", clickAt / 48000.0);
      auto st = run (48000, 512, [] (auto& p, double) { set (p, "drive", 100); }); const double cs = clickRatio (st.outL, st.lat);
      std::printf ("     (referencia: drive fijo en 100 %%, saturación propia: %.1f en %.4f s)\n", cs, clickAt / 48000.0);
      expect (co <= cs * 1.2 + 2, "subiendo el drive de 0 a 100 en directo: sin clics (%.1f frente a %.1f)", co, ci);
      expect (std::abs (diffDb (r, 2.4, T)) <= 1.5, "subiendo el drive: nivel %+.2f dB", diffDb (r, 2.4, T)); }
    { auto r = run (48000, 512, [] (auto& p, double) { set (p, "formant", -3); set (p, "drive", 50); set (p, "pitch", 2); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.5 && peakDb (r) < 0.5, "formante + drive + pitch a la vez: %+.2f dB (pico %.1f dBFS)", diffDb (r, 2.4, T), peakDb (r)); }
    for (float mx : { 25.0f, 50.0f, 75.0f }) { auto r = run (48000, 512, [&] (auto& p, double) { set (p, "formant", -4); set (p, "mix", mx); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.5, "formante −4 con mix %.0f %% (sin cancelaciones): %+.2f dB", mx, diffDb (r, 2.4, T)); }
    for (double sr : { 44100.0, 96000.0 }) { auto r = run (sr, 1024, [] (auto& p, double) { set (p, "formant", -5); }); expect (std::abs (diffDb (r, 2.4, T)) <= 1.0, "formante −5 a %.0f Hz: %+.2f dB", sr, diffDb (r, 2.4, T)); }

    std::printf (fails == 0 ? "\nTODO OK (0 fallos)\n" : "\n%d FALLOS\n", fails);
    return fails;
}
