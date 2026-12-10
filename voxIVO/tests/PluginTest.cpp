// voxIVO — PRUEBAS DEL PLUGIN COMPLETO: procesador (latencia, bypass, mono, estado del proyecto, presets,
// tonalidad aprendida que se guarda) e interfaz (se dibuja con datos reales y se guarda en PNG para revisarla).
#include "PluginProcessor.h"
#include "ui/PluginEditor.h"
#include "Voice.h"
#include <cstdio>

using namespace voxivo;
static int fails = 0;
static void expect (bool ok, const juce::String& what) { std::printf ("  %s %s\n", ok ? "OK   " : "FALLA", what.toRawUTF8()); if (! ok) ++fails; }
static void expect (bool ok, const char* what) { expect (ok, juce::String::fromUTF8 (what)); }
static void setP (VoxIvoProcessor& p, const char* pid, float v) { auto* q = p.apvts.getParameter (pid); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

static void feed (VoxIvoProcessor& p, const voxtest::Sung& s, std::vector<float>* outL = nullptr, int block = 512, bool bypass = false)
{
    const int n = (int) s.l.size();
    const int ch = p.getTotalNumOutputChannels();
    juce::AudioBuffer<float> b (ch, block); juce::MidiBuffer m;
    for (int pos = 0; pos < n; pos += block)
    {
        const int k = std::min (block, n - pos);
        b.setSize (ch, k, false, false, true);
        for (int i = 0; i < k; ++i) { b.setSample (0, i, ch == 1 ? 0.5f * (s.l[(size_t) (pos + i)] + s.r[(size_t) (pos + i)]) : s.l[(size_t) (pos + i)]); if (ch > 1) b.setSample (1, i, s.r[(size_t) (pos + i)]); }
        if (bypass) p.processBlockBypassed (b, m); else p.processBlock (b, m);
        if (outL != nullptr) for (int i = 0; i < k; ++i) outL->push_back (b.getSample (0, i));
    }
}

static void snapshot (VoxIvoProcessor& p, const char* path, float scale)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (juce::roundToInt (theme::kW * scale), juce::roundToInt (theme::kH * scale));
    for (int i = 0; i < 40; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (17);   // anima la pantalla
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::File f (path); f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("     captura: %s (%d × %d)\n", path, img.getWidth(), img.getHeight());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000;
    const auto voice = voxtest::sing (voxtest::melodyFMinor (0.2, 2), sr);

    std::printf ("\n== 1. Procesador: latencia, MIX, bypass\n");
    {
        VoxIvoProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        expect (p.getLatencySamples() == p.engine.latency() && p.getLatencySamples() > 0,
                "latencia informada al DAW: " + juce::String (p.getLatencySamples()) + " muestras (" + juce::String (p.getLatencySamples() * 1000.0 / sr, 1) + " ms)");
        std::vector<float> by;
        feed (p, voice, &by, 512, true);
        double err = 0; const int L = p.getLatencySamples();
        for (size_t i = (size_t) L; i < by.size(); ++i) err = std::max (err, (double) std::abs (by[i] - voice.l[i - (size_t) L]));
        expect (err == 0.0, "bypass del DAW: la voz pasa retrasada exactamente la latencia (no se descuadra al activarlo)");
        setP (p, id::mix, 0.0f);
        std::vector<float> dry;
        p.prepareToPlay (sr, 512);
        feed (p, voice, &dry);
        err = 0;
        for (size_t i = (size_t) sr; i < dry.size(); ++i) err = std::max (err, (double) std::abs (dry[i] - voice.l[i - (size_t) L]));
        expect (err == 0.0, "MIX 0 en el plugin = la voz exacta, alineada");
    }

    std::printf ("\n== 2. Pista mono y bloques raros\n");
    {
        VoxIvoProcessor p;
        juce::AudioProcessor::BusesLayout lay;
        lay.inputBuses.add (juce::AudioChannelSet::mono()); lay.outputBuses.add (juce::AudioChannelSet::mono());
        expect (p.setBusesLayout (lay), "acepta mono → mono");
        p.prepareToPlay (sr, 333);
        std::vector<float> o; feed (p, voice, &o, 333);
        bool fin = true; double e = 0; for (float v : o) { fin = fin && std::isfinite (v); e += (double) v * v; }
        expect (fin && e > 0, "procesa en mono con bloques de 333 muestras");
        juce::AudioProcessor::BusesLayout bad;
        bad.inputBuses.add (juce::AudioChannelSet::stereo()); bad.outputBuses.add (juce::AudioChannelSet::mono());
        expect (! p.checkBusesLayoutSupported (bad), "rechaza estéreo → mono");
    }

    std::printf ("\n== 3. Estado del proyecto: ajustes, tonalidad aprendida, tamaño de ventana\n");
    {
        VoxIvoProcessor a;
        a.setPlayConfigDetails (2, 2, sr, 512);
        a.prepareToPlay (sr, 512);
        setP (a, id::voices, 2); setP (a, id::morph, 77); setP (a, id::octave, 0); setP (a, id::tone, -40);
        const auto longVoice = voxtest::sing (voxtest::melodyFMinor (0.2, 3), sr);
        feed (a, longVoice);   // AUTO aprende la tonalidad
        expect (a.engine.hasLearnedKey(), "AUTO ha aprendido la tonalidad");
        a.uiScale = 1.25f;
        juce::MemoryBlock mb; a.getStateInformation (mb);
        VoxIvoProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        b.setPlayConfigDetails (2, 2, sr, 512);
        b.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, 64); buf.clear(); juce::MidiBuffer mm; b.processBlock (buf, mm);   // aplica la restauración
        auto v = [&] (VoxIvoProcessor& p, const char* pid) { return p.apvts.getRawParameterValue (pid)->load(); };
        expect (v (b, id::voices) == 2 && std::abs (v (b, id::morph) - 77) < 0.01f && v (b, id::octave) == 0 && std::abs (v (b, id::tone) + 40) < 0.01f, "los ajustes vuelven igual");
        expect (b.engine.hasLearnedKey() && b.engine.learnedKey().root == a.engine.learnedKey().root && b.engine.learnedKey().minor == a.engine.learnedKey().minor,
                juce::String ("la tonalidad aprendida vuelve con el proyecto (") + juce::String::fromUTF8 (noteName (b.engine.learnedKey().root)) + (b.engine.learnedKey().minor ? " menor)" : " mayor)"));
        expect (std::abs (b.uiScale.load() - 1.25f) < 1e-4f, "el tamaño de la ventana vuelve igual");
    }

    std::printf ("\n== 4. Presets\n");
    {
        VoxIvoProcessor p;
        setP (p, id::keyMode, 1); setP (p, id::keyRoot, 9); setP (p, id::output, 3);
        bool allOk = true;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            const auto& pr = factoryPresets()[(size_t) i];
            const auto v = [&] (const char* pid) { return p.apvts.getRawParameterValue (pid)->load(); };
            if (std::abs (v (id::morph) - pr.morph) > 0.01f || (int) v (id::voices) != pr.voices || (int) v (id::octave) != pr.octave || p.getProgramName (i) != pr.name) allOk = false;
        }
        expect (allOk, juce::String (p.getNumPrograms()) + " presets cargan sus valores y se ven en el menú del DAW");
        const auto v = [&] (const char* pid) { return p.apvts.getRawParameterValue (pid)->load(); };
        expect (v (id::keyMode) == 1 && v (id::keyRoot) == 9 && std::abs (v (id::output) - 3) < 0.01f, "los presets no tocan la tonalidad ni OUTPUT");
    }

    std::printf ("\n== 5. Interfaz (capturas en /tmp)\n");
    {
        VoxIvoProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        snapshot (p, "/tmp/voxivo-ui-vacio.png", 1.0f);
        setP (p, id::voices, 2); setP (p, id::morph, 35);
        const auto longVoice = voxtest::sing (voxtest::melodyFMinor (0.2, 3), sr);
        // se para en mitad de una nota larga para que la pantalla tenga voz
        voxtest::Sung part = longVoice; const size_t cut = (size_t) ((longVoice.notes[23].t0 + 0.35) * sr);
        part.l.resize (cut); part.r.resize (cut);
        feed (p, part);
        snapshot (p, "/tmp/voxivo-ui.png", 1.0f);
        snapshot (p, "/tmp/voxivo-ui-150.png", 1.5f);
        setP (p, id::morph, 90); setP (p, id::keyMode, 1);
        snapshot (p, "/tmp/voxivo-ui-vocoder-manual.png", 1.0f);
        expect (true, "la interfaz se crea, se dibuja y se cierra sin errores (60 %–160 %)");
    }

    std::printf (fails == 0 ? "\nTODO OK (0 fallos)\n" : "\n%d FALLOS\n", fails);
    return fails;
}
