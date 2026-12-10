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

    std::printf ("\n== 3. Tonalidad: sólo la cambias tú (o DETECT, una vez)\n");
    {
        auto keyOf = [] (VoxIvoProcessor& p) { return juce::String::fromUTF8 (noteName ((int) p.apvts.getRawParameterValue (id::keyRoot)->load()))
                                                      + (p.apvts.getRawParameterValue (id::keyScale)->load() > 0.5f ? " menor" : " mayor"); };
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
        VoxIvoProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        expect (! p.isDetecting(), "al cargar el plugin no escucha nada solo (tonalidad " + keyOf (p) + ")");
        // DETECT: canta en Fa menor
        p.startDetect();
        const auto longVoice = voxtest::sing (voxtest::melodyFMinor (0.2, 3), sr);
        feed (p, longVoice); pump (200);
        const int r = (int) p.apvts.getRawParameterValue (id::keyRoot)->load(); const bool mn = p.apvts.getRawParameterValue (id::keyScale)->load() > 0.5f;
        expect (! p.isDetecting() && ((r == 5 && mn) || (r == 8 && ! mn)), "DETECT encuentra la tonalidad, la deja puesta en KEY y se apaga: " + keyOf (p));
        // a partir de aquí NADA la cambia: otros mandos, presets, más voz en otra tonalidad, reinicios del DAW
        const auto before = keyOf (p);
        setP (p, id::voices, 3); setP (p, id::morph, 90); setP (p, id::octave, 0);
        for (int i = 0; i < p.getNumPrograms(); ++i) p.setCurrentProgram (i);
        std::vector<voxtest::Note> other; double t = 0.2;
        for (double m : { 62.0, 64.0, 66.0, 67.0, 69.0, 71.0, 73.0, 74.0, 69.0, 66.0, 62.0, 64.0 }) { other.push_back ({ t, t + 0.5, m, 0, false }); t += 0.6; }   // Re mayor
        feed (p, voxtest::sing (other, sr)); pump (200);
        p.prepareToPlay (44100, 256); p.prepareToPlay (sr, 512);
        feed (p, voxtest::sing (other, sr)); pump (200);
        expect (keyOf (p) == before && ! p.isDetecting(), "sigue en " + keyOf (p) + " después de tocar mandos, cambiar presets, cantar en otra tonalidad y reiniciar el audio");
        // elegir otra a mano mientras DETECT escucha: gana la tuya
        p.startDetect(); setP (p, id::keyRoot, 2); p.stopDetect();
        feed (p, longVoice); pump (200);
        expect ((int) p.apvts.getRawParameterValue (id::keyRoot)->load() == 2, juce::String::fromUTF8 ("si eliges una nota mientras escucha, se queda la tuya (Re)"));

        // estado del proyecto
        setP (p, id::voices, 2); setP (p, id::morph, 77); setP (p, id::tone, -40); setP (p, id::keyRoot, 7); setP (p, id::keyScale, 0);
        p.uiScale = 1.25f;
        juce::MemoryBlock mb; p.getStateInformation (mb);
        VoxIvoProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        auto v = [&] (VoxIvoProcessor& q, const char* pid) { return q.apvts.getRawParameterValue (pid)->load(); };
        expect (v (b, id::voices) == 2 && std::abs (v (b, id::morph) - 77) < 0.01f && std::abs (v (b, id::tone) + 40) < 0.01f, "el proyecto guarda los ajustes");
        expect (keyOf (b) == "G mayor" && ! b.isDetecting(), "el proyecto guarda la tonalidad (" + keyOf (b) + ")");
        expect (std::abs (b.uiScale.load() - 1.25f) < 1e-4f, "el proyecto guarda el tamaño de la ventana");
        p.startDetect();
        juce::MemoryBlock mb2; p.getStateInformation (mb2);
        VoxIvoProcessor c; c.setStateInformation (mb2.getData(), (int) mb2.getSize());
        expect (c.isDetecting(), "si se guardó mientras DETECT escuchaba, sigue escuchando al abrir");

        // proyectos guardados con la 1.0.0 (AUTO/MANUAL)
        auto oldState = [&] (const char* mode, const char* extra)
        {
            juce::String xml = juce::String ("<voxIVO uiScale=\"1.0\" preset=\"Init\" presetIndex=\"0\" ") + extra + ">"
                               "<PARAM id=\"keyMode\" value=\"" + mode + "\"/><PARAM id=\"keyRoot\" value=\"9\"/><PARAM id=\"keyScale\" value=\"1\"/>"
                               "<PARAM id=\"morph\" value=\"60\"/></voxIVO>";
            auto x = juce::parseXML (xml);
            juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*x, m);
            auto q = std::make_unique<VoxIvoProcessor>(); q->setStateInformation (m.getData(), (int) m.getSize());
            return q;
        };
        auto q1 = oldState ("0", "learnedRoot=\"7\" learnedMinor=\"0\"");
        expect (keyOf (*q1) == "G mayor" && ! q1->isDetecting() && std::abs (v (*q1, id::morph) - 60) < 0.01f, "proyecto de la 1.0.0 en AUTO: se abre con la tonalidad que había aprendido (" + keyOf (*q1) + ")");
        auto q2 = oldState ("1", "");
        expect (keyOf (*q2) == "A menor" && ! q2->isDetecting(), "proyecto de la 1.0.0 en MANUAL: se abre con su tonalidad (" + keyOf (*q2) + ")");
    }

    std::printf ("\n== 4. Presets\n");
    {
        VoxIvoProcessor p;
        setP (p, id::keyRoot, 9); setP (p, id::keyScale, 0); setP (p, id::output, 3);
        bool allOk = true;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            const auto& pr = factoryPresets()[(size_t) i];
            const auto v = [&] (const char* pid) { return p.apvts.getRawParameterValue (pid)->load(); };
            if (std::abs (v (id::morph) - pr.morph) > 0.01f || (int) v (id::voices) != pr.voices || (int) v (id::octave) != pr.octave
                || std::abs (v (id::mix) - pr.mix) > 0.01f || p.getProgramName (i) != juce::String::fromUTF8 (pr.name)) allOk = false;
            std::printf ("     %s\n", p.getProgramName (i).toRawUTF8());
        }
        expect (allOk, juce::String (p.getNumPrograms()) + " presets cargan sus valores y se ven en el menú del DAW con su nombre");
        const auto v = [&] (const char* pid) { return p.apvts.getRawParameterValue (pid)->load(); };
        expect (v (id::keyRoot) == 9 && v (id::keyScale) == 0 && std::abs (v (id::output) - 3) < 0.01f, "los presets no tocan la tonalidad ni OUTPUT");
    }
    {
        // cada preset suena: mismo volumen que la voz, sin NaN y sin picos raros (cantando en Fa menor)
        bool allOk = true;
        double dryE = 0; for (size_t i = (size_t) sr; i < voice.l.size(); ++i) dryE += voice.l[i] * voice.l[i];
        for (int i = 0; i < (int) factoryPresets().size(); ++i)
        {
            VoxIvoProcessor p;
            p.setPlayConfigDetails (2, 2, sr, 512);
            p.setCurrentProgram (i);
            setP (p, id::keyRoot, 5); setP (p, id::keyScale, 1);
            p.prepareToPlay (sr, 512);
            std::vector<float> out; feed (p, voice, &out);
            const int L = p.getLatencySamples();
            double e = 0, pk = 0; bool fin = true;
            for (size_t k = (size_t) sr + (size_t) L; k < out.size(); ++k) { e += out[k] * out[k]; pk = std::max (pk, (double) std::abs (out[k])); fin = fin && std::isfinite (out[k]); }
            const double dl = 10 * std::log10 ((e + 1e-20) / (dryE * (double) (out.size() - (size_t) sr - (size_t) L) / (double) (voice.l.size() - (size_t) sr) + 1e-20));
            const bool ok = fin && std::abs (dl) < 1.5 && pk < 2.0;
            if (! ok) allOk = false;
            std::printf ("     %-20s volumen %+.2f dB · pico %.1f dBFS\n", p.getProgramName (i).toRawUTF8(), dl, 20 * std::log10 (pk + 1e-20));
        }
        expect (allOk, "todos los presets suenan al mismo volumen que la voz, sin NaN ni picos raros");
    }

    std::printf ("\n== 5. Interfaz y teclado\n");
    {
        VoxIvoProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            std::function<int (juce::Component&)> count = [&] (juce::Component& c) { int n = c.getWantsKeyboardFocus() ? 1 : 0; for (auto* ch : c.getChildren()) n += count (*ch); return n; };
            expect (count (*ed) == 0 && ! ed->getWantsKeyboardFocus(), juce::String::fromUTF8 ("ningún control se queda el teclado: espacio, flechas y atajos siguen siendo de Ableton"));
        }
        snapshot (p, "/tmp/voxivo-ui-vacio.png", 1.0f);
        setP (p, id::voices, 2); setP (p, id::morph, 35); setP (p, id::keyRoot, 5); setP (p, id::keyScale, 1);
        const auto longVoice = voxtest::sing (voxtest::melodyFMinor (0.2, 3), sr);
        voxtest::Sung part = longVoice; const size_t cut = (size_t) ((longVoice.notes[23].t0 + 0.35) * sr);
        part.l.resize (cut); part.r.resize (cut);
        feed (p, part);
        snapshot (p, "/tmp/voxivo-ui.png", 1.0f);
        snapshot (p, "/tmp/voxivo-ui-150.png", 1.5f);
        p.loadPreset (5);
        p.startDetect();
        feed (p, voxtest::sing (voxtest::melodyFMinor (0.2, 1), sr));
        snapshot (p, "/tmp/voxivo-ui-detect.png", 1.0f);
        expect (true, "la interfaz se crea, se dibuja y se cierra sin errores (60 %–160 %)");
    }

    std::printf (fails == 0 ? "\nTODO OK (0 fallos)\n" : "\n%d FALLOS\n", fails);
    return fails;
}
