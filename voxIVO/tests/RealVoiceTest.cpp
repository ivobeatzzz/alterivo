// voxIVO — PRUEBA CON VOCES REALES (archivos de audio). Uso: VoxIvoRealVoiceTest voz1.wav [voz2.flac …]
// Para cada archivo y varios ajustes: sin NaN, volumen igual al de la voz, consonantes con su brillo, que el
// acorde no «tiemble» (cambios por segundo), que respiraciones y silencios queden limpios, y guarda el
// resultado en /tmp para escucharlo o mirar su espectrograma.
#include "engine/VoxEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

using namespace voxivo;
static int fails = 0;
static void expect (bool ok, const juce::String& what) { std::printf ("  %s %s\n", ok ? "OK   " : "FALLA", what.toRawUTF8()); if (! ok) ++fails; }
static void expect (bool ok, const char* what) { expect (ok, juce::String::fromUTF8 (what)); }
static void expect (bool ok, const std::string& what) { expect (ok, juce::String::fromUTF8 (what.c_str())); }

int main (int argc, char** argv)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (int a = 1; a < argc; ++a)
    {
        juce::File f (juce::String::fromUTF8 (argv[a]));
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) { expect (false, "no se puede leer " + f.getFileName()); continue; }
        const double sr = r->sampleRate;
        const int n = (int) r->lengthInSamples;
        juce::AudioBuffer<float> in (2, n);
        r->read (&in, 0, n, 0, true, true);
        if (r->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, n);
        // a nivel de voz grabada normal (pico −6 dBFS)
        const float pk = std::max (in.getMagnitude (0, 0, n), 1e-6f);
        in.applyGain (0.5f / pk);
        std::printf ("\n== %s  (%.1f s, %.0f Hz)\n", f.getFileName().toRawUTF8(), n / sr, sr);

        struct Case { const char* name; float morph; Voices v; int oct; };
        for (auto c : { Case { "talkbox SOLO", 0.1f, Voices::solo, 0 }, Case { "mitad 7TH", 0.5f, Voices::seventh, 0 }, Case { "vocoder RICH", 0.95f, Voices::rich, 0 },
                        Case { "talkbox TRIAD −1", 0.3f, Voices::triad, -1 } })
        {
            VoxEngine e;
            e.prepare (sr, 512);
            EngineParams p; p.morph = c.morph; p.voices = c.v; p.octave = c.oct; p.autoKey = false; p.manualKey = { 0, false };
            e.setParams (p);
            juce::AudioBuffer<float> out (2, n);
            int changes = 0, lastSerial = e.display.serial.load();
            for (int pos = 0; pos < n; pos += 512)
            {
                const int m = std::min (512, n - pos);
                const float* ip[2] = { in.getReadPointer (0, pos), in.getReadPointer (1, pos) };
                float* op[2] = { out.getWritePointer (0, pos), out.getWritePointer (1, pos) };
                e.process (ip, 2, op, 2, m);
                const int s = e.display.serial.load(); if (s != lastSerial) { ++changes; lastSerial = s; }
            }
            const int L = e.latency();
            bool fin = true; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) fin = fin && std::isfinite (out.getSample (ch, i));
            // volumen en los tramos con voz (ventanas de 50 ms por encima de −40 dBFS)
            double ei = 0, eo = 0; int win = (int) (0.05 * sr);
            for (int s0 = (int) sr; s0 + win + L < n; s0 += win)
            {
                const double ri = in.getRMSLevel (0, s0, win);
                if (ri < 0.01) continue;
                ei += ri * ri; eo += std::pow (out.getRMSLevel (0, s0 + L, win), 2.0);
            }
            const double dLevel = 10 * std::log10 ((eo + 1e-20) / (ei + 1e-20));
            // silencios/respiraciones: ventanas donde la voz está por debajo de −50 dBFS
            double quietOut = -200;
            for (int s0 = 0; s0 + win + L < n; s0 += win)
                if (in.getRMSLevel (0, s0, win) < 0.003) quietOut = std::max (quietOut, 20.0 * std::log10 (out.getRMSLevel (0, s0 + L, win) + 1e-12));
            // consonantes: energía por encima de 5 kHz en todo el archivo
            auto hf = [&] (const juce::AudioBuffer<float>& b, int off)
            {
                juce::dsp::FFT fft (11); std::vector<float> buf (4096); double e2 = 0;
                for (int s0 = off; s0 + 2048 < std::min (n, n - L + off); s0 += 1024)
                {
                    std::fill (buf.begin(), buf.end(), 0.0f);
                    for (int i = 0; i < 2048; ++i) buf[(size_t) i] = b.getSample (0, s0 + i) * (float) (0.5 - 0.5 * std::cos (2 * M_PI * i / 2048));
                    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                    for (int k = (int) (5000.0 * 2048 / sr); k < 1024; ++k) e2 += (double) buf[(size_t) k] * buf[(size_t) k];
                }
                return e2;
            };
            const double dHf = 10 * std::log10 ((hf (out, L) + 1e-20) / (hf (in, 0) + 1e-20));
            const double perSec = changes / (n / sr);
            // colas: fragmentos de 23 ms en los que la voz ha caído 20 dB o más respecto a lo que sonaba justo
            // antes (finales de palabra, después de una «s»): la salida no debe quedarse sonando por encima
            std::vector<double> tails; const int fw = 1024;
            double recent = -200;
            for (int s0 = 0; s0 + fw + L < n; s0 += fw)
            {
                const double vi = 20 * std::log10 (in.getRMSLevel (0, s0, fw) + 1e-12), vo = 20 * std::log10 (out.getRMSLevel (0, s0 + L, fw) + 1e-12);
                recent = std::max (vi, recent - 20.0 * fw / (0.3 * sr));   // máximo reciente (olvida en ~0,3 s)
                if (vi < recent - 20 && vi > -70) tails.push_back (vo - vi);
            }
            std::sort (tails.begin(), tails.end());
            const double tail90 = tails.empty() ? 0.0 : tails[(size_t) (tails.size() * 0.9)];
            std::printf ("     %-17s volumen %+.2f dB · agudos >5 kHz %+.1f dB · silencios %.0f dBFS · colas %+.1f dB · %.1f cambios de nota/s\n", c.name, dLevel, dHf, quietOut, tail90, perSec);
            expect (fin, juce::String::fromUTF8 (c.name) + ": sin NaN");
            expect (std::abs (dLevel) < 1.5, juce::String::fromUTF8 (c.name) + juce::String::fromUTF8 (": mismo volumen que la voz"));
            expect (dHf > -6.0 && dHf < 4.0, juce::String::fromUTF8 (c.name) + juce::String::fromUTF8 (": las consonantes conservan su brillo"));
            expect (quietOut < -45.0, juce::String::fromUTF8 (c.name) + juce::String::fromUTF8 (": respiraciones y silencios limpios"));
            expect (tail90 < 8.0, juce::String::fromUTF8 (c.name) + juce::String::fromUTF8 (": sin colas al acabar las palabras"));
            expect (perSec < 14.0, juce::String::fromUTF8 (c.name) + juce::String::fromUTF8 (": las notas no tiemblan (habla: muchas sílabas)"));
            juce::WavAudioFormat wav;
            juce::File o ("/tmp/voxivo-real-" + f.getFileNameWithoutExtension() + "-" + juce::String::fromUTF8 (c.name).replaceCharacters (juce::String::fromUTF8 (" −"), "_m") + ".wav");
            o.deleteFile();
            std::unique_ptr<juce::OutputStream> os (o.createOutputStream().release());
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
                w->writeFromAudioSampleBuffer (out, 0, n);
        }
    }
    std::printf (fails == 0 ? "\nTODO OK (0 fallos)\n" : "\n%d FALLOS\n", fails);
    return fails;
}
