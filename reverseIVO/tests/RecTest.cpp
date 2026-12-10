// reverseIVO — GRABAR VARIAS VECES SEGUIDAS, como en Ableton (1.0.8).
//  · Lo que entra antes de darle al play (con el transporte parado) no se queda en la toma.
//  · Lo que entra después de parar (hasta que la grabación se cierra sola) tampoco.
//  · Segunda toma empezando en mitad de la frase anterior: coge la palabra nueva, no la cola de la otra.
//  · Cada toma sustituye a la anterior entera (nada de la toma vieja en la nueva).
//  · El final del reverse baja en curva (sin escalón) y hay silencio antes de la letra.
#include "PluginProcessor.h"
#include "Voice.h"
#include <cstdio>

using namespace reverseivo;

struct PH : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 120.0; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setIsPlaying (playing); p.setPpqPosition (ppq); p.setBpm (bpm);
        juce::AudioPlayHead::TimeSignature ts; ts.numerator = 4; ts.denominator = 4; p.setTimeSignature (ts);
        return p;
    }
};
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static int fails = 0;
static void expect (bool ok, const char* what) { std::printf ("  %s %s\n", ok ? "OK   " : "FALLA", what); if (! ok) ++fails; }

static void feed (ReverseIvoProcessor& p, PH& ph, const std::vector<float>& l, const std::vector<float>& r, double ppq0, bool playing, int bs = 512)
{
    ph.playing = playing;
    const double sr = p.getSampleRate();
    for (int s = 0; s < (int) l.size(); s += bs)
    {
        const int m = std::min (bs, (int) l.size() - s);
        juce::AudioBuffer<float> b (2, m);
        for (int i = 0; i < m; ++i) { b.setSample (0, i, l[(size_t) (s + i)]); b.setSample (1, i, r[(size_t) (s + i)]); }
        ph.ppq = ppq0 + (double) s / sr * ph.bpm / 60.0;
        juce::MidiBuffer mm; p.processBlock (b, mm);
        if ((s / bs) % 8 == 0) pump (1);
    }
}
static ResultPtr waitNew (ReverseIvoProcessor& p, int prevGen)
{
    for (int t = 0; t < 20000; t += 20)
    {
        pump (20);
        auto r = p.getResult();
        if (r != nullptr && r->generation > prevGen && ! p.isGenerating() && ! p.hasPendingChanges()) return r;
    }
    return nullptr;
}
static double hitPpq (ReverseIvoProcessor& p)
{
    juce::MemoryBlock mb; p.getStateInformation (mb);
    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
    return xml != nullptr ? xml->getDoubleAttribute ("hitPpq") : -1.0;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000.0;
    const Source v = makeVoice (sr);            // palabras en 0,30 s y 0,95 s
    ReverseIvoProcessor p; PH ph;
    p.setPlayHead (&ph);
    p.setRateAndBufferSizeDetails (sr, 512);
    p.prepareToPlay (sr, 512);

    std::vector<float> junkL ((size_t) sr, 0.0f), junkR ((size_t) sr, 0.0f);   // 1 s de «otra cosa» fuerte
    for (size_t i = 0; i < junkL.size(); ++i) junkL[i] = junkR[i] = 0.4f * (float) std::sin (2 * dsp::pi * 90.0 * i / sr);
    const std::vector<float> silL ((size_t) (0.1 * sr), 0.0f);

    std::printf ("\n== Toma 1: REC con el DAW parado, luego play\n");
    p.toggleCapture(); pump (30);
    feed (p, ph, junkL, junkR, 0.0, false);                 // monitorización antes del play
    feed (p, ph, v.l, v.r, 16.0, true);                     // play en el compás 5
    feed (p, ph, junkL, junkR, 16.0 + 4.8, false);          // se para, y sigue entrando audio hasta que se cierra
    pump (600);
    auto r1 = waitNew (p, 0);
    auto s1 = p.getSource();
    expect (! p.isCapturing(), "la grabación se cierra sola al parar");
    expect (r1 != nullptr && s1 != nullptr, "genera el reverse");
    if (s1 == nullptr || r1 == nullptr) return 1;
    std::printf ("     toma: %.3f s (voz: %.3f s) · región %.3f s · golpe ppq %.3f (esperado %.3f)\n", s1->size() / sr, v.size() / sr, p.regionStart() / sr, hitPpq (p), 16.0 + 0.3 * 2);
    expect (std::abs (s1->size() - v.size()) <= 1024, "la toma es sólo lo que sonó con el play (ni lo de antes ni lo de después)");
    expect (std::abs (hitPpq (p) - (16.0 + p.regionStart() / sr * 2.0)) < 0.01 && std::abs (hitPpq (p) - 16.6) < 0.05, "el golpe cae en la primera palabra (compás 5, 0,30 s)");

    std::printf ("\n== Toma 2: play a mitad de la frase anterior\n");
    // empieza en mitad de la primera palabra (0,45 s), sigue el silencio y entra la segunda palabra (0,95 s)
    const int cut = (int) (0.45 * sr);
    std::vector<float> l2 (v.l.begin() + cut, v.l.end()), r2 (v.r.begin() + cut, v.r.end());
    p.toggleCapture(); pump (30);
    expect (p.getResult() == nullptr, "al darle a REC el reverse anterior se quita al momento");
    feed (p, ph, junkL, junkR, 0.0, false);
    const double ppq2 = 40.0;
    feed (p, ph, l2, r2, ppq2, true);
    feed (p, ph, silL, silL, ppq2 + 4.0, false);
    pump (600);
    auto rr2 = waitNew (p, r1->generation);
    auto s2 = p.getSource();
    expect (rr2 != nullptr && s2 != nullptr && s2 != s1, "genera un reverse nuevo con la toma nueva");
    if (s2 == nullptr || rr2 == nullptr) return 1;
    const double wordAt = 0.95 - 0.45;
    std::printf ("     toma: %.3f s (esperado %.3f s) · región empieza en %.3f s (palabra nueva en %.3f s) · golpe ppq %.3f (esperado %.3f)\n",
                 s2->size() / sr, l2.size() / sr, p.regionStart() / sr, wordAt, hitPpq (p), ppq2 + wordAt * 2);
    expect (std::abs (s2->size() - (int) l2.size()) <= 1024, "la toma nueva no lleva nada de la anterior ni de antes del play");
    expect (std::abs (p.regionStart() / sr - (wordAt - 0.012)) < 0.03, "salta la cola de la frase anterior y coge la palabra nueva");
    expect (std::abs (hitPpq (p) - (ppq2 + wordAt * 2)) < 0.06, "el golpe cae en la palabra nueva");

    std::printf ("\n== Toma 3: grabar otra vez al momento (cinco veces seguidas)\n");
    int gen = rr2->generation; bool allOk = true;
    for (int k = 0; k < 5; ++k)
    {
        p.toggleCapture(); pump (10);
        feed (p, ph, v.l, v.r, 80.0 + k * 16.0, true);
        feed (p, ph, silL, silL, 0.0, false);
        pump (500);
        auto rk = waitNew (p, gen);
        auto sk = p.getSource();
        if (rk == nullptr || sk == nullptr || std::abs (sk->size() - v.size()) > 1024 || std::abs (hitPpq (p) - (80.0 + k * 16.0 + 0.6)) > 0.05) allOk = false;
        if (rk != nullptr) gen = rk->generation;
    }
    expect (allOk, "cinco tomas seguidas: cada una limpia, con su golpe en su sitio");

    std::printf ("\n== Final del reverse\n");
    {
        auto r = p.getResult();
        const int H = r->hitIndex, hop = (int) (0.002 * sr);
        auto db = [&] (int a) { double e = 0; for (int i = a; i < a + hop; ++i) e += (double) r->l[(size_t) i] * r->l[(size_t) i]; return 10 * std::log10 (e / hop + 1e-20); };
        double peakDb = -200; int lastLoud = 0;
        for (int a = H - (int) (0.4 * sr); a + hop <= H; a += hop) { const double d = db (a); if (d > peakDb) peakDb = d; }
        for (int a = H - (int) (0.4 * sr); a + hop <= H; a += hop) if (db (a) > peakDb - 6) lastLoud = a;
        int quiet = lastLoud; while (quiet + hop <= H && db (quiet) > peakDb - 40) quiet += hop;
        const double fallMs = (quiet - lastLoud) * 1000.0 / sr;
        double worstStep = 0; for (int a = lastLoud; a + 2 * hop <= quiet && db (a + hop) > peakDb - 30; a += hop) worstStep = std::max (worstStep, db (a) - db (a + hop));
        std::printf ("     caída de −6 a −40 dB en %.1f ms · peor bajada en 2 ms: %.1f dB · silencio antes del golpe: %.1f ms\n", fallMs, worstStep, (H - quiet) * 1000.0 / sr);
        expect (fallMs >= 20.0, "baja en curva (no se para en seco)");
        expect (worstStep <= 6.0, "sin escalones en la caída");
        double after = 0; for (int i = quiet; i < H; ++i) after = std::max (after, (double) std::abs (r->l[(size_t) i]));
        expect (20 * std::log10 (after + 1e-12) < peakDb - 30, "silencio limpio antes de la letra (no se oye la primera letra dos veces)");
    }
    std::printf (fails == 0 ? "\nTODO OK (0 fallos)\n" : "\n%d FALLOS\n", fails);
    return fails;
}
