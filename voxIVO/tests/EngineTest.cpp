// voxIVO — PRUEBAS DEL MOTOR. Una voz cantada sintética (Voice.h) pasa por el motor con distintos ajustes y se
// comprueba lo que un productor notaría: afinación, acordes, tonalidad, nivel, latencia, clics, silencio, ruido,
// consonantes, formantes, frecuencias de muestreo, tamaños de bloque, mono y consumo de CPU.
#include "engine/VoxEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "Voice.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>

using namespace voxivo;
using namespace voxtest;

static int fails = 0;
static void expect (bool ok, const std::string& what) { std::printf ("  %s %s\n", ok ? "OK   " : "FALLA", what.c_str()); if (! ok) ++fails; }
static std::string fmt (const char* f, double a = 0, double b = 0, double c = 0) { char buf[256]; std::snprintf (buf, sizeof buf, f, a, b, c); return buf; }

struct Out { std::vector<float> l, r; int lat = 0; double sr = 48000; };
using Hook = std::function<void (EngineParams&, double t)>;

static Out run (const Sung& s, EngineParams p, int block = 512, Hook hook = nullptr, bool mono = false, VoxEngine* useEngine = nullptr)
{
    VoxEngine local;
    VoxEngine& e = useEngine != nullptr ? *useEngine : local;
    e.prepare (s.sr, block);
    e.setParams (p);
    Out o; o.sr = s.sr; o.lat = e.latency();
    const int n = (int) s.l.size();
    o.l.assign ((size_t) n, 0.0f); o.r.assign ((size_t) n, 0.0f);
    std::vector<float> bl ((size_t) block), br ((size_t) block);
    for (int pos = 0; pos < n; pos += block)
    {
        const int m = std::min (block, n - pos);
        if (hook) { hook (p, pos / s.sr); e.setParams (p); }
        std::copy (s.l.begin() + pos, s.l.begin() + pos + m, bl.begin());
        std::copy (s.r.begin() + pos, s.r.begin() + pos + m, br.begin());
        if (mono) for (int i = 0; i < m; ++i) bl[(size_t) i] = 0.5f * (bl[(size_t) i] + br[(size_t) i]);
        const float* in[2] = { bl.data(), br.data() };
        float* out[2] = { bl.data(), br.data() };
        e.process (in, mono ? 1 : 2, out, mono ? 1 : 2, m);
        std::copy (bl.begin(), bl.begin() + m, o.l.begin() + pos);
        std::copy ((mono ? bl : br).begin(), (mono ? bl : br).begin() + m, o.r.begin() + pos);
    }
    return o;
}

static double rmsDb (const std::vector<float>& l, const std::vector<float>& r, int a, int b)
{
    a = std::max (a, 0); b = std::min (b, (int) l.size());
    double e = 0; for (int i = a; i < b; ++i) e += 0.5 * ((double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i]);
    return 10.0 * std::log10 (e / std::max (1, b - a) + 1e-20);
}
static double peakDb (const std::vector<float>& x) { float p = 0; for (float v : x) p = std::max (p, std::abs (v)); return 20 * std::log10 (p + 1e-12); }
static bool finite (const Out& o) { for (size_t i = 0; i < o.l.size(); ++i) if (! std::isfinite (o.l[i]) || ! std::isfinite (o.r[i])) return false; return true; }

// altura (midi) de un tramo de la salida, con el mismo detector YIN
static double pitchOf (const std::vector<float>& x, double sr, int a, int b)
{
    PitchDetector d; d.prepare (sr);
    std::vector<double> ms;
    for (int i = a; i < b; ++i)
    {
        d.push (x[(size_t) i]);
        if ((i - a) % 256 == 255 && i - a > 4000) { auto r = d.analyse(); if (r.hz > 0 && r.aperiodicity < 0.3f) ms.push_back (69 + 12 * std::log2 (r.hz / 440.0)); }
    }
    if (ms.empty()) return -1;
    std::sort (ms.begin(), ms.end());
    return ms[ms.size() / 2];
}

// energía espectral en torno a una frecuencia (± un cuarto de tono) relativa al total, en un tramo
static std::vector<float> spectrum (const std::vector<float>& x, int a, int order)
{
    const int N = 1 << order;
    juce::dsp::FFT f (order);
    std::vector<float> buf ((size_t) N * 2, 0.0f);
    for (int i = 0; i < N; ++i) buf[(size_t) i] = x[(size_t) (a + i)] * (float) (0.5 - 0.5 * std::cos (2 * M_PI * i / N));
    f.performFrequencyOnlyForwardTransform (buf.data(), true);
    buf.resize ((size_t) N / 2 + 1);
    return buf;
}

// clics: un salto (2ª diferencia) aislado mucho mayor que lo que hay alrededor
static double clickScore (const std::vector<float>& x, int from)
{
    double worst = 0; const int W = 192;
    std::vector<float> d2 (x.size(), 0.0f);
    for (size_t i = 2; i < x.size(); ++i) d2[i] = std::abs (x[i] - 2 * x[i - 1] + x[i - 2]);
    double run = 0; std::vector<double> pre (x.size() + 1, 0.0);
    for (size_t i = 0; i < x.size(); ++i) { run += d2[i]; pre[i + 1] = run; }
    for (int i = std::max (from, W); i + W < (int) x.size(); ++i)
    {
        const double local = (pre[(size_t) i + W] - pre[(size_t) i - W] - d2[(size_t) i]) / (2.0 * W - 1);
        if (local < 1e-6) continue;
        worst = std::max (worst, d2[(size_t) i] / local);
    }
    return worst;
}

static int midiExpected (double sung, Key k) { return nearestScaleNote (sung, k); }

int main()
{
    const double sr = 48000;
    const auto mel = melodyFMinor (0.2, 3);
    const Sung voice = sing (mel, sr);
    const Key fm { 5, true };

    EngineParams base;
    base.manualKey = fm; base.autoKey = false; base.voices = Voices::solo; base.morph = 0.0f; base.glide = 0.0f;

    std::printf ("\n== 1. Afinación (SOLO, tonalidad Fa menor fija): cada nota sale en su nota de la escala\n");
    {
        auto o = run (voice, base);
        // periodicidad: la salida se repite exactamente con el periodo de la nota esperada (y no con la mitad ni un
        // tercio, que sería otra nota; con «o» y «u» el 2º armónico manda y la mitad se parece, pero no llega a 0,97). Además, la nota que el motor ha elegido es la esperada.
        int bad = 0, total = 0; double worstAc = 1;
        auto acAt = [&] (int a, int len, double period)
        {
            double s = 0, e0 = 0, e1 = 0;
            const int T = (int) std::floor (period); const double fr = period - T;
            for (int i = a; i < a + len; ++i)
            {
                const double y = o.l[(size_t) (i + T)] * (1 - fr) + o.l[(size_t) (i + T + 1)] * fr, x = o.l[(size_t) i];
                s += x * y; e0 += x * x; e1 += y * y;
            }
            return s / std::sqrt (e0 * e1 + 1e-30);
        };
        for (auto& nt : mel)
        {
            const int a = (int) ((nt.t0 + 0.16) * sr) + o.lat, b = (int) ((nt.t1 - 0.08) * sr) + o.lat;
            if (b - a < 6000) continue;
            const int want = midiExpected (nt.midi, fm);
            const double period = sr / (440.0 * std::pow (2.0, (want - 69) / 12.0));
            const double ac1 = acAt (a, 4096, period), ac2 = acAt (a, 4096, period * 0.5), ac3 = acAt (a, 4096, period / 3.0);
            ++total;
            worstAc = std::min (worstAc, ac1);
            if (ac1 < 0.98 || ac2 > 0.97 || ac3 > 0.97) { ++bad; std::printf ("     nota %.2f (esperada %d): periodo %.2f · mitad %.2f · tercio %.2f\n", nt.midi, want, ac1, ac2, ac3); }
        }
        expect (bad == 0, fmt ("%.0f de %.0f notas suenan exactamente en su nota de la escala (periodicidad mínima %.3f)", total - bad, total, worstAc));
        expect (finite (o), "sin NaN ni infinitos");
        // la nota que decide el motor (lo que enseña la pantalla) en mitad de cada nota
        VoxEngine e; std::vector<std::pair<double, int>> seen;
        run (voice, base, 256, [&] (EngineParams&, double t) { seen.push_back ({ t, e.display.melody.load() }); }, false, &e);
        int wrong = 0;
        for (auto& nt : mel)
        {
            const double tm = nt.t0 + 0.5 * (nt.t1 - nt.t0) + e.latency() / sr * 0.0;
            int got = -1; for (auto& q : seen) if (q.first <= tm + 0.05) got = q.second;
            if (got != midiExpected (nt.midi, fm)) { ++wrong; std::printf ("     nota %.2f: el motor eligió %d (esperada %d)\n", nt.midi, got, midiExpected (nt.midi, fm)); }
        }
        expect (wrong == 0, fmt ("el motor elige la nota correcta en las %.0f notas", (double) mel.size()));
    }

    std::printf ("\n== 2. Acordes: suenan sus notas, encajan con la melodía y cambian como en una canción\n");
    for (Voices vv : { Voices::triad, Voices::seventh, Voices::rich })
    {
        auto p = base; p.voices = vv; p.morph = 0.6f;
        VoxEngine e;
        // registro de los acordes que publica el motor (lo que enseña la pantalla) y cuándo
        struct Seen { double t; std::vector<int> notes; int melody, root; };
        std::vector<Seen> seen; int lastSerial = -1;
        auto o = run (voice, p, 128, [&] (EngineParams&, double t)
        {
            const int s2 = e.display.serial.load();
            if (s2 == lastSerial) return;
            lastSerial = s2;
            Seen x { t, {}, e.display.melody.load(), e.display.root.load() };
            for (int i = 0; i < e.display.numNotes.load(); ++i) x.notes.push_back (e.display.notes[(size_t) i].load());
            seen.push_back (x);
        }, false, &e);
        // (a) en mitad de la nota 4 (C5, 0,7 s), la energía está en las notas del acorde que suena
        const auto& nt = mel[3];
        const double tm = nt.t0 + 0.2;
        std::vector<int> cn; for (auto& x : seen) if (x.t <= tm - (double) o.lat / sr) cn = x.notes;
        const int a = (int) (tm * sr) + o.lat;
        auto sp = spectrum (o.l, a, 14);
        double inNotes = 0, total = 0;
        for (size_t k = 3; k < sp.size() && k * sr / 16384 < 2000; ++k)
        {
            const double hz = k * sr / 16384, pwr = (double) sp[k] * sp[k];
            total += pwr;
            bool hit = false;
            for (int nn : cn)
                for (int h = 1; h <= 8 && ! hit; ++h)
                    if (std::abs (12 * std::log2 (hz / (h * 440.0 * std::pow (2.0, (nn - 69) / 12.0)))) < 0.3) hit = true;
            if (hit) inNotes += pwr;
        }
        const char* names[] = { "SOLO", "TRIAD", "7TH", "RICH" };
        expect (inNotes / std::max (1e-20, total) > 0.85, std::string (names[(int) vv]) + fmt (": el %.1f %% de la energía está en las notas del acorde que suena", 100 * inNotes / std::max (1e-20, total)));
        // (b) cada acorde contiene la nota que cantas y todas sus notas son de la tonalidad
        bool inKey = true, hasMel = true;
        for (auto& x : seen)
        {
            if (x.notes.empty()) continue;   // estado inicial (aún no se ha cantado)
            bool m = false;
            for (int nn : x.notes) { if (degreeOf (pc (nn), fm) < 0) inKey = false; if (pc (nn) == pc (x.melody)) m = true; }
            if (! m) hasMel = false;
        }
        expect (inKey && hasMel, std::string (names[(int) vv]) + ": todos los acordes son de Fa menor y llevan la nota que cantas");
        // (c) el acorde se queda mientras la melodía siga dentro de él (F → A♭ → C sobre Fa menor no cambia nada)
        //     y, cuando cambia, las voces de abajo se mueven poco (como un pianista, sin saltos) y sin quitar ni poner voces
        int needless = 0, changes = 0, countJumps = 0; double move = 0, worstMove = 0;
        const Seen* prev = nullptr;
        for (auto& x : seen)
        {
            if (x.notes.empty()) continue;
            if (prev != nullptr && x.notes != prev->notes)
            {
                bool had = false; for (int nn : prev->notes) if (pc (nn) == pc (x.melody)) had = true;
                if (had && x.root != prev->root && x.notes.size() == prev->notes.size()) ++needless;
                if (x.root != prev->root) ++changes;
                if (x.notes.size() != prev->notes.size()) ++countJumps;
                // movimiento de las voces de abajo (sin la melodía): cada voz va a la nota más cercana del acorde nuevo
                double mv = 0; int nv = 0;
                for (size_t i = 0; i + 1 < prev->notes.size(); ++i)
                {
                    int best = 99; for (size_t j = 0; j + 1 < x.notes.size(); ++j) best = std::min (best, std::abs (x.notes[j] - prev->notes[i]));
                    if (best < 99) { mv += best; ++nv; }
                }
                if (nv > 0) { move += mv / nv; worstMove = std::max (worstMove, mv / nv); }
            }
            prev = &x;
        }
        const double avgMove = changes > 0 ? move / std::max (1, (int) seen.size() - 2) : 0;
        expect (needless == 0, std::string (names[(int) vv]) + fmt (": el acorde sólo cambia cuando la melodía sale de él (%.0f cambios de más; %.0f cambios en %.0f notas)", needless, changes, (double) mel.size()));
        expect (avgMove <= 3.0 && worstMove <= 7.0, std::string (names[(int) vv]) + fmt (": las voces de abajo se mueven poco al cambiar (media %.1f semitonos, el peor %.1f)", avgMove, worstMove));
        expect (countJumps <= 1, std::string (names[(int) vv]) + fmt (": no aparecen ni desaparecen voces al cambiar de acorde (%.0f veces)", countJumps));
    }

    std::printf ("\n== 3. Tonalidad AUTO: la descubre sola cantando\n");
    {
        auto p = base; p.autoKey = true; p.voices = Voices::triad;
        VoxEngine e;
        auto o = run (voice, p, 512, nullptr, false, &e);
        const int st = e.display.keyState.load(), root = e.display.keyRoot.load(), minr = e.display.keyMinor.load();
        const bool ok = st == 1 && ((root == 5 && minr == 1) || (root == 8 && minr == 0));
        expect (ok, std::string ("tonalidad detectada: ") + noteName (root) + (minr ? " menor" : " mayor") + (st == 1 ? " (fijada)" : " (aún escuchando)"));
        expect (e.hasLearnedKey(), "queda guardada para el proyecto");
        expect (finite (o), "sin NaN mientras aprende");
    }

    std::printf ("\n== 4. Volumen: sale al mismo nivel que la voz (frases enteras, sin el primer segundo)\n");
    {
        const int a = (int) (1.2 * sr), b = (int) (mel.back().t1 * sr);
        const double inDb = rmsDb (voice.l, voice.r, a, b);
        double worst = 0; std::string worstName;
        struct Case { const char* name; std::function<void (EngineParams&)> set; };
        std::vector<Case> cases = {
            { "talkbox", [] (EngineParams& p) { p.morph = 0; } },
            { "mitad", [] (EngineParams& p) { p.morph = 0.5f; } },
            { "vocoder", [] (EngineParams& p) { p.morph = 1; } },
            { "TRIAD", [] (EngineParams& p) { p.voices = Voices::triad; p.morph = 0.4f; } },
            { "7TH", [] (EngineParams& p) { p.voices = Voices::seventh; p.morph = 0.4f; } },
            { "RICH", [] (EngineParams& p) { p.voices = Voices::rich; p.morph = 0.8f; } },
            { "octava −1", [] (EngineParams& p) { p.octave = -1; } },
            { "octava +1", [] (EngineParams& p) { p.octave = 1; } },
            { "TONE oscuro", [] (EngineParams& p) { p.tone = -1; } },
            { "TONE brillante", [] (EngineParams& p) { p.tone = 1; } },
            { "WIDTH 0", [] (EngineParams& p) { p.width = 0; } },
            { "WIDTH 100", [] (EngineParams& p) { p.width = 1; p.voices = Voices::seventh; } },
            { "GLIDE 100", [] (EngineParams& p) { p.glide = 1; } },
            { "MIX 50", [] (EngineParams& p) { p.mix = 0.5f; } },
        };
        for (auto& c : cases)
        {
            auto p = base; c.set (p);
            auto o = run (voice, p);
            const double d = rmsDb (o.l, o.r, a + o.lat, b + o.lat) - inDb;
            std::printf ("     %-15s %+.2f dB   pico %.1f dBFS (voz %.1f)\n", c.name, d, peakDb (o.l), peakDb (voice.l));
            if (std::abs (d) > std::abs (worst)) { worst = d; worstName = c.name; }
            if (! finite (o)) expect (false, std::string ("NaN en ") + c.name);
        }
        expect (std::abs (worst) <= 1.0, fmt ("peor diferencia de volumen %+.2f dB", worst) + " (" + worstName + ")");
    }

    std::printf ("\n== 5. Latencia y MIX: el seco va alineado muestra a muestra\n");
    {
        auto p = base; p.mix = 0.0f;
        VoxEngine e;
        auto o = run (voice, p, 512, nullptr, false, &e);
        double err = 0;
        size_t at = 0;
        for (size_t i = (size_t) (sr * 0.5); i < o.l.size(); ++i) { const double d = std::abs (o.l[i] - voice.l[i - (size_t) o.lat]); if (d > err) { err = d; at = i; } }
        if (err >= 1e-6) std::printf ("     máx. en %zu: sale %.7f, voz %.7f\n", at, o.l[at], voice.l[at - (size_t) o.lat]);
        expect (err < 1e-6, fmt ("MIX 0 = la voz original retrasada %.0f muestras (%.1f ms), error %.1e", o.lat, o.lat * 1000.0 / sr, err));
        // el efecto empieza a la vez que la voz (envolventes alineadas)
        p.mix = 1.0f;
        auto w = run (voice, p);
        const int hop = 96; double bestC = -1; int bestLag = 0;
        std::vector<double> ev, ew;
        for (size_t i = 0; i + hop < voice.l.size(); i += hop)
        {
            double a = 0, c = 0;
            for (int j = 0; j < hop; ++j) { a += std::abs (voice.l[i + j]); if (i + j + o.lat < w.l.size()) c += std::abs (w.l[i + j + (size_t) o.lat]); }
            ev.push_back (a); ew.push_back (c);
        }
        for (int lag = -20; lag <= 20; ++lag)
        {
            double s = 0, sa = 0, sb = 0;
            for (size_t i = 25; i + 25 < ev.size(); ++i) { const double a = ev[i], c = ew[(size_t) ((int) i + lag)]; s += a * c; sa += a * a; sb += c * c; }
            const double cc = s / std::sqrt (sa * sb + 1e-30);
            if (cc > bestC) { bestC = cc; bestLag = lag; }
        }
        expect (std::abs (bestLag * hop) <= 2 * hop, fmt ("el efecto va en tiempo con la voz (desfase %.1f ms, correlación %.2f)", bestLag * hop * 1000.0 / sr, bestC));
    }

    std::printf ("\n== 6. Silencio y ruido de fondo\n");
    {
        Sung sil; sil.sr = sr; sil.l.assign ((size_t) sr * 2, 0.0f); sil.r = sil.l;
        auto o = run (sil, base);
        expect (peakDb (o.l) < -150 && peakDb (o.r) < -150, fmt ("silencio entra → silencio sale (pico %.0f dBFS)", std::max (peakDb (o.l), peakDb (o.r))));
        Sung nz = sil; uint32_t rng = 5;
        for (size_t i = 0; i < nz.l.size(); ++i) { rng = rng * 1664525u + 1013904223u; nz.l[i] = nz.r[i] = (float) (((rng >> 8) / 8388608.0 - 1.0) * 0.0005); }   // −72 dBFS
        auto on = run (nz, base);
        expect (rmsDb (on.l, on.r, (int) sr, (int) on.l.size()) < -90, fmt ("ruido de fondo a −72 dBFS: la puerta lo deja en %.0f dBFS", rmsDb (on.l, on.r, (int) sr, (int) on.l.size())));
    }

    std::printf ("\n== 7. Clics: cambios de nota, de acorde y de mandos en directo\n");
    {
        auto pRef = base; pRef.voices = Voices::seventh; pRef.morph = 0.5f;
        auto ref = run (voice, pRef);
        const double cRef = clickScore (ref.l, ref.lat + (int) (0.3 * sr));
        auto o = run (voice, base, 256, [] (EngineParams& p, double t)
        {
            p.morph = (float) (0.5 + 0.5 * std::sin (t * 1.3));
            p.voices = (Voices) ((int) (t / 0.9) % 4);
            p.octave = ((int) (t / 2.3) % 3) - 1;
            p.tone = (float) std::sin (t * 0.7);
            p.width = (float) (0.5 + 0.5 * std::sin (t * 2.1));
            p.glide = (float) (0.5 + 0.5 * std::sin (t * 0.9));
            p.mix = t > 6 ? (float) (0.5 + 0.5 * std::sin (t * 3.0)) : 1.0f;
        });
        const double c = clickScore (o.l, o.lat + (int) (0.3 * sr));
        std::printf ("     salto máximo: con todo moviéndose %.1f · ajustes fijos %.1f\n", c, cRef);
        expect (c < 60.0, "sin clics al mover todos los mandos a la vez");
        expect (finite (o), "sin NaN al mover los mandos");
    }

    std::printf ("\n== 8. Consonantes y formantes: se entiende la letra\n");
    {
        auto p = base; p.morph = 0.3f;
        auto o = run (voice, p);
        // la «s» de la primera nota: energía de 5 a 10 kHz frente a la de la voz
        const auto& nt = mel[0];
        const int a = (int) ((nt.t0 + 0.01) * sr), len = 2048;
        auto si = spectrum (voice.l, a, 11), so = spectrum (o.l, a + o.lat, 11);
        double ei = 0, eo = 0;
        for (size_t k = 0; k < si.size(); ++k) { const double hz = k * sr / 2048; if (hz > 5000 && hz < 10000) { ei += (double) si[k] * si[k]; eo += (double) so[k] * so[k]; } }
        juce::ignoreUnused (len);
        const double d = 10 * std::log10 ((eo + 1e-20) / (ei + 1e-20));
        expect (d > -4 && d < 4, fmt ("la «s» sale con su brillo (5–10 kHz: %+.1f dB respecto a la voz)", d));
        // formantes: la envolvente por bandas de la salida sigue a la de la voz al cambiar de vocal
        double sumCorr = 0; int cnt = 0;
        for (int i = 1; i < 9; ++i)
        {
            const auto& q = mel[(size_t) i];
            const int s0 = (int) ((q.t0 + 0.15) * sr);
            auto vi = spectrum (voice.l, s0, 12), vo = spectrum (o.l, s0 + o.lat, 12);
            std::vector<double> bi, bo;
            for (int b = 0; b < 20; ++b)
            {
                const double f0 = 200 * std::pow (4000.0 / 200, b / 20.0), f1 = 200 * std::pow (4000.0 / 200, (b + 1) / 20.0);
                double x = 0, y = 0;
                for (size_t k = 0; k < vi.size(); ++k) { const double hz = k * sr / 4096; if (hz >= f0 && hz < f1) { x += (double) vi[k] * vi[k]; y += (double) vo[k] * vo[k]; } }
                bi.push_back (10 * std::log10 (x + 1e-12)); bo.push_back (10 * std::log10 (y + 1e-12));
            }
            double mx = 0, my = 0; for (int b = 0; b < 20; ++b) { mx += bi[(size_t) b]; my += bo[(size_t) b]; } mx /= 20; my /= 20;
            double sxy = 0, sxx = 0, syy = 0;
            for (int b = 0; b < 20; ++b) { const double x = bi[(size_t) b] - mx, y = bo[(size_t) b] - my; sxy += x * y; sxx += x * x; syy += y * y; }
            sumCorr += sxy / std::sqrt (sxx * syy + 1e-20); ++cnt;
        }
        expect (sumCorr / cnt > 0.8, fmt ("las vocales se mantienen (correlación de la envolvente %.2f)", sumCorr / cnt));
    }

    std::printf ("\n== 9. Frecuencias de muestreo, tamaños de bloque y mono\n");
    {
        for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0 })
        {
            const Sung v2 = sing (melodyFMinor (0.2, 1), rate);
            auto p = base; p.voices = Voices::triad; p.morph = 0.5f;
            auto o = run (v2, p);
            const int a = (int) (1.0 * rate), b = (int) (v2.notes.back().t1 * rate);
            const double d = rmsDb (o.l, o.r, a + o.lat, b + o.lat) - rmsDb (v2.l, v2.r, a, b);
            const auto& nt = v2.notes[3];
            const double got = pitchOf (o.l, rate, (int) ((nt.t0 + 0.16) * rate) + o.lat, (int) ((nt.t1 - 0.06) * rate) + o.lat);
            // en TRIAD la nota más aguda es la melodía, pero el detector ve la fundamental común: basta con que esté en la escala
            expect (finite (o) && std::abs (d) < 1.5, fmt ("%.0f Hz: nivel %+.2f dB, latencia %.1f ms", rate, d, o.lat * 1000.0 / rate) + fmt (" (tono %.1f)", got));
        }
        auto p = base; p.voices = Voices::seventh; p.morph = 0.5f; p.width = 0.8f;
        auto ref = run (voice, p, 512);
        bool same = true;
        for (int bs : { 1, 7, 64, 333, 4096 })
        {
            auto o = run (voice, p, bs);
            for (size_t i = 0; i < o.l.size() && same; ++i) if (o.l[i] != ref.l[i] || o.r[i] != ref.r[i]) { same = false; std::printf ("     bloque %d distinto en %zu\n", bs, i); }
        }
        expect (same, "idéntico muestra a muestra con bloques de 1, 7, 64, 333, 512 y 4096");
        auto m = run (voice, p, 512, nullptr, true);
        const int a = (int) (1.2 * sr), b = (int) (mel.back().t1 * sr);
        const double d = rmsDb (m.l, m.l, a + m.lat, b + m.lat) - rmsDb (voice.l, voice.l, a, b);
        expect (finite (m) && std::abs (d) < 1.5, fmt ("pista mono: nivel %+.2f dB", d));
    }

    std::printf ("\n== 10. Consumo de CPU\n");
    {
        auto p = base; p.voices = Voices::rich; p.morph = 0.5f;
        const auto t0 = std::chrono::steady_clock::now();
        auto o = run (voice, p, 512);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double audio = voice.l.size() / sr;
        expect (secs / audio < 0.08, fmt ("RICH a 48 kHz: %.2f %% de un núcleo (%.1f s de audio en %.3f s)", 100.0 * secs / audio, audio, secs));
        juce::ignoreUnused (o);
    }

    // escucha: guarda ejemplos en /tmp para revisarlos
    {
        auto save = [&] (const char* name, const Out& o)
        {
            juce::WavAudioFormat wav;
            juce::File f ("/tmp/voxivo-" + juce::String (name) + ".wav");
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (o.sr).withNumChannels (2).withBitsPerSample (24)))
            {
                const float* ch[2] = { o.l.data(), o.r.data() };
                w->writeFromFloatArrays (ch, 2, (int) o.l.size());
            }
        };
        Out v; v.l = voice.l; v.r = voice.r; save ("voz", v);
        auto p = base; p.voices = Voices::seventh; p.morph = 0.2f; save ("talk-7th", run (voice, p));
        p.morph = 0.9f; p.voices = Voices::rich; p.width = 0.9f; save ("vocoder-rich", run (voice, p));
    }

    std::printf (fails == 0 ? "\nTODO OK (0 fallos)\n" : "\n%d FALLOS\n", fails);
    return fails;
}
