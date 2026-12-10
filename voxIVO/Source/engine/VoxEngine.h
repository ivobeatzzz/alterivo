// voxIVO — MOTOR. Voz → tono → nota de la tonalidad → acorde → sintetizador → la voz le da la forma.
//
//  Entrada ─┬─ detector de tono (YIN, ventana de ~30 ms) ─ nota ─ acorde ─ sintetizador (carrier L/R)
//           └─ retardo (alinea la voz con el tono detectado) ─ filtro de graves ─┐
//                                                                                ├─ STFT (N, salto N/4)
//    · TALKBOX: envolvente LPC de la voz (la «boca»: formantes continuos, instantánea)
//    · VOCODER: 28 bandas con seguidores de envolvente (ataque rápido, caída de 60 ms: el sonido clásico)
//    · El mando TALKBOX↔VOCODER mezcla las dos envolventes en escala logarítmica.
//    · El carrier se «blanquea» por bandas: lo que se oye tiene el equilibrio de la voz, no del sintetizador.
//    · Consonantes («s», «t», «f»): pasan de la voz original en los agudos, así se entiende la letra.
//    · Puerta de ruido, inclinación de TONE y nivel igualado al de la voz (OUTPUT 0 dB = mismo volumen).
//  La latencia es fija y se informa al DAW: el seco del MIX va alineado muestra a muestra.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include "Harmony.h"
#include "Pitch.h"
#include "Synth.h"

namespace voxivo
{
struct EngineParams
{
    float morph = 0.35f;     // 0 talkbox … 1 vocoder
    Voices voices = Voices::triad;
    float glide = 0.2f;      // 0..1
    float tone = 0.0f;       // −1 oscuro … +1 brillante
    float width = 0.5f;      // 0..1
    float mix = 1.0f;        // 0..1
    int octave = 0;          // −1, 0, +1
    float outDb = 0.0f;
    bool autoKey = true;
    Key manualKey { 5, true };
};

// Lo que dibuja la interfaz. Lo escribe el hilo de audio, lo lee la interfaz (sin bloqueos).
struct Display
{
    static constexpr int kBands = 28, kCurve = 96, kMaxNotes = 8;
    std::array<std::atomic<float>, kBands> bandDb;      // envolvente de cada banda (dB, 0 = máximo)
    std::array<std::atomic<float>, kCurve> curveDb;     // envolvente LPC (dB)
    std::array<std::atomic<int>, kMaxNotes> notes;
    std::atomic<int> numNotes { 0 }, root { 0 }, quality { 3 }, flags { 0 }, melody { -1 };
    std::atomic<int> keyRoot { 5 }, keyMinor { 1 }, keyState { 0 };   // 0 escuchando (DETECT), 1 detectada, 2 elegida a mano
    std::atomic<float> learn { 0.0f }, inputDb { -120.0f }, activity { 0.0f };
    std::atomic<int> serial { 0 };
    Display()
    {
        for (auto& b : bandDb) b.store (-90.0f);
        for (auto& c : curveDb) c.store (-90.0f);
        for (auto& n : notes) n.store (0);
    }
};

class VoxEngine
{
public:
    VoxEngine();
    void prepare (double sampleRate, int maxBlock);
    void reset();
    int latency() const { return pitchDelay + N - 1; }

    void setParams (const EngineParams& p) { params = p; }
    // DETECT: volver a escuchar la tonalidad (desde el hilo de la interfaz: se aplica en el de audio)
    void relearnKey() { learnedValid.store (false); relearnRequest.store (true); }
    // tonalidad aprendida (para guardarla con el proyecto) y su restauración
    bool hasLearnedKey() const { return learnedValid.load(); }
    Key learnedKey() const { return { learnedRoot.load(), learnedMinor.load() }; }
    void restoreLearnedKey (Key k) { pendingRestore.store (k.root + (k.minor ? 12 : 0)); }

    // in: punteros de entrada (1 o 2 canales), out: salida (1 o 2 canales). Puede ser el mismo buffer.
    void process (const float* const* in, int numIn, float* const* out, int numOut, int n) noexcept;

    Display display;

private:
    void processFrame() noexcept;
    void analysePitch() noexcept;
    void updateKey (double hopSec, double midi, bool stable) noexcept;
    void publishChord() noexcept;
    Key currentKey (bool& known) const noexcept;

    EngineParams params;
    double sr = 48000.0;
    int N = 1024, H = 256, order = 10, lpcOrder = 44, pitchDelay = 710;

    // FFT y ventanas
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, fftV, fftL, fftR, fftTmp;
    // anillos de entrada (voz retrasada, carrier L/R) y de salida (solapamiento)
    std::vector<float> ringV, ringL, ringR, olaL, olaR, dryRing;
    int ringPos = 0, olaPos = 0, hopCount = 0, dryPos = 0, dryLen = 0;
    std::vector<float> delayLine; int delayPos = 0;

    // bandas
    static constexpr int kBands = Display::kBands;
    std::array<int, kBands + 1> bandEdge {};
    std::array<float, kBands> bandCentreBin {}, vocEnv {};
    std::vector<float> binBand;          // posición fraccionaria de banda de cada bin
    std::vector<float> preEmph, hfWeight, airWeight, binHz;
    std::vector<double> autoc, lpc, lpcTmp;
    std::vector<float> powV, powC, envT;
    float attackCoef = 0.8f, releaseCoef = 0.1f;

    // tono → nota → acorde
    PitchDetector pitch;
    CarrierSynth synth;
    Biquad hp1, hp2;
    std::array<float, 3> recentMidi { 0, 0, 0 };
    int recentCount = 0;
    int target = -1, pending = -1, pendingHops = 0;
    float unvoiced = 1.0f, aperiodic = 1.0f, framePitchLevelDb = -120.0f, noisy = 1.0f;
    std::array<float, 8> noisyHist {}; int noisyPos = 0;
    Chord chord;
    int lastOctave = 0; Voices lastVoices = Voices::triad; bool lastKnown = false; Key lastKey {};

    // tonalidad automática
    std::array<float, 12> hist {};
    double voicedSeconds = 0, lastEval = 0;
    int sameCount = 0; Key lastGuess {};
    bool locked = false; Key lockedKey {};
    std::atomic<bool> relearnRequest { false }, learnedValid { false };
    std::atomic<int> learnedRoot { 5 }, pendingRestore { -1 };
    std::atomic<bool> learnedMinor { true };

    // nivel
    double inPow = 0, wetPow = 0, levelCoef = 0, levelCoefFast = 0;
    int fastLeft = 0;
    uint32_t levelTick = 0;
    float levelGain = 1.0f, levelTarget = 1.0f, gate = 0.0f;
    float mixWet = 1.0f, mixDry = 0.0f, outSm = 1.0f;
    float displayPeak = 1e-6f;
    int displayCountdown = 0;
};
} // namespace voxivo
