#include "VoxEngine.h"

namespace voxivo
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
inline float smoothstep (float a, float b, float x) { const float t = std::clamp ((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1e-9f)); }
constexpr double kLearnSeconds = 6.0;   // segundos de notas cantadas para fijar la tonalidad con DETECT
} // namespace

VoxEngine::VoxEngine() { prepare (48000.0, 512); }

void VoxEngine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    N = sr <= 50000.0 ? 1024 : (sr <= 100000.0 ? 2048 : 4096);
    order = (int) std::lround (std::log2 ((double) N));
    H = N / 4;
    fft = std::make_unique<juce::dsp::FFT> (order);
    window.resize ((size_t) N);
    for (int i = 0; i < N; ++i) window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));   // Hann periódica
    for (auto* v : { &fftV, &fftL, &fftR, &fftTmp }) v->assign ((size_t) N * 2, 0.0f);
    for (auto* v : { &ringV, &ringL, &ringR, &olaL, &olaR }) v->assign ((size_t) N, 0.0f);

    pitch.prepare (sr);
    pitchDelay = pitch.centreDelay();
    delayLine.assign ((size_t) pitchDelay, 0.0f);
    dryLen = latency();
    dryRing.assign ((size_t) dryLen * 2, 0.0f);
    hp1.highpass (70.0, 0.5412, sr); hp2.highpass (70.0, 1.3066, sr);
    synth.prepare (sr);

    // ---- bandas del vocoder: 28 bandas logarítmicas de 80 Hz a 15 kHz
    const int K = N / 2 + 1;
    const double fmin = 80.0, fmax = std::min (15000.0, 0.46 * sr);
    bandEdge[0] = 1;
    for (int b = 1; b < kBands; ++b)
    {
        const double f = fmin * std::pow (fmax / fmin, (double) b / kBands);
        bandEdge[(size_t) b] = std::max (bandEdge[(size_t) b - 1] + 1, (int) std::lround (f * N / sr));
    }
    bandEdge[kBands] = K;
    for (int b = 0; b < kBands; ++b)
        bandCentreBin[(size_t) b] = (float) std::sqrt ((double) bandEdge[(size_t) b] * (double) std::max (bandEdge[(size_t) b] + 1, bandEdge[(size_t) b + 1]));
    binBand.assign ((size_t) K, 0.0f);
    for (int k = 0; k < K; ++k)
    {
        float pos = 0.0f;
        if (k <= bandCentreBin[0]) pos = 0.0f;
        else if (k >= bandCentreBin[kBands - 1]) pos = (float) (kBands - 1);
        else
            for (int b = 0; b < kBands - 1; ++b)
                if (k < bandCentreBin[(size_t) b + 1])
                {
                    const float a = std::log (bandCentreBin[(size_t) b]), c = std::log (bandCentreBin[(size_t) b + 1]);
                    pos = (float) b + (std::log ((float) k) - a) / (c - a);
                    break;
                }
        binBand[(size_t) k] = pos;
    }
    preEmph.assign ((size_t) K, 1.0f); hfWeight.assign ((size_t) K, 0.0f); airWeight.assign ((size_t) K, 0.0f); binHz.assign ((size_t) K, 0.0f);
    for (int k = 0; k < K; ++k)
    {
        const double w = 2.0 * kPi * k / N;
        preEmph[(size_t) k] = (float) (1.0 - 1.8 * std::cos (w) + 0.81);   // |1 − 0,9·z⁻¹|²
        const float hz = (float) (k * sr / N);
        binHz[(size_t) k] = hz;
        hfWeight[(size_t) k] = smoothstep (2500.0f, 5000.0f, hz);
        airWeight[(size_t) k] = smoothstep (6500.0f, 11000.0f, hz);
    }
    lpcOrder = std::clamp ((int) std::lround (sr / 1100.0), 24, 56);
    autoc.assign ((size_t) lpcOrder + 1, 0.0); lpc.assign ((size_t) lpcOrder + 1, 0.0); lpcTmp.assign ((size_t) lpcOrder + 1, 0.0);
    powV.assign ((size_t) K, 0.0f); powC.assign ((size_t) K, 0.0f); envT.assign ((size_t) K, 0.0f);

    const double hopSec = (double) H / sr;
    attackCoef = (float) (1.0 - std::exp (-hopSec / 0.003));
    releaseCoef = (float) (1.0 - std::exp (-hopSec / 0.035));   // 35 ms: el vocoder suelta rápido (sin colas)
    levelCoef = 1.0 - std::exp (-1.0 / (0.4 * sr));
    levelCoefFast = 1.0 - std::exp (-1.0 / (0.06 * sr));
    reset();
}

void VoxEngine::reset()
{
    for (auto* v : { &ringV, &ringL, &ringR, &olaL, &olaR, &delayLine, &dryRing }) std::fill (v->begin(), v->end(), 0.0f);
    ringPos = olaPos = hopCount = delayPos = dryPos = 0;
    pitch.reset();
    hp1.reset(); hp2.reset();
    synth.prepare (sr);
    vocEnv.fill (0.0f);
    recentCount = 0; target = -1; pending = -1; pendingHops = 0;
    unvoiced = 0.0f; aperiodic = 1.0f; gate = 0.0f; noisy = 1.0f; noisyHist.fill (1.0f); noisyPos = 0;
    chord = Chord {};
    inPow = wetPow = 0.0; levelGain = levelTarget = 1.0f; fastLeft = (int) (0.3 * sr); levelTick = 0;
    displayPeak = 1e-6f;
    // la tonalidad aprendida NO se borra: el DAW llama a reset() al reproducir, y la tonalidad es del proyecto
}

Key VoxEngine::currentKey (bool& known) const noexcept
{
    if (! params.autoKey) { known = true; return params.manualKey; }
    known = locked;
    return locked ? lockedKey : lastGuess;
}

// --------------------------------------------------------------------------------------------- audio
void VoxEngine::process (const float* const* in, int numIn, float* const* out, int numOut, int n) noexcept
{
    const int restore = pendingRestore.exchange (-1);
    if (restore >= 0)
    {
        locked = true; lockedKey = { restore % 12, restore >= 12 };
        learnedRoot = lockedKey.root; learnedMinor = lockedKey.minor; learnedValid = true;
    }
    if (relearnRequest.exchange (false))
    {
        locked = false; hist.fill (0.0f); voicedSeconds = 0; lastEval = 0; sameCount = 0;
        learnedValid = false;
    }
    synth.setShape (params.glide, params.width, params.morph);
    const float mixAngle = params.mix * 0.5f * (float) kPi;
    const float wetTarget = std::sin (mixAngle), dryTarget = params.mix >= 0.9999f ? 0.0f : std::cos (mixAngle);
    const float outTarget = dbToGain (params.outDb);

    for (int i = 0; i < n; ++i)
    {
        const float xl = in[0][i], xr = numIn > 1 ? in[1][i] : xl;
        const float x = 0.5f * (xl + xr);
        pitch.push (x);

        // seco alineado con la salida (para MIX): se retrasa exactamente la latencia
        float* dry = dryRing.data() + (size_t) dryPos * 2;
        const float dl = dry[0], dr = dry[1];
        dry[0] = xl; dry[1] = xr;
        if (++dryPos >= dryLen) dryPos = 0;

        // voz retrasada lo que va por detrás el detector de tono, sin graves
        float vd = x;
        if (! delayLine.empty()) { vd = delayLine[(size_t) delayPos]; delayLine[(size_t) delayPos] = x; if (++delayPos >= (int) delayLine.size()) delayPos = 0; }
        const float v = hp2.process (hp1.process (vd));
        float cl, cr;
        synth.render (cl, cr);
        ringV[(size_t) ringPos] = v; ringL[(size_t) ringPos] = cl; ringR[(size_t) ringPos] = cr;
        if (++ringPos >= N) ringPos = 0;

        if (++hopCount >= H)
        {
            hopCount = 0;
            analysePitch();
            processFrame();
        }

        float wl = olaL[(size_t) olaPos], wr = olaR[(size_t) olaPos];
        olaL[(size_t) olaPos] = 0.0f; olaR[(size_t) olaPos] = 0.0f;
        if (++olaPos >= N) olaPos = 0;
        if (numOut == 1) wl = wr = 0.5f * (wl + wr);   // pista mono: se iguala el nivel de la suma, no del estéreo

        // nivel igualado: la salida suena tan fuerte como la voz que entra (medido sobre el seco alineado)
        const double di = numOut == 1 ? 0.25 * ((double) dl + dr) * ((double) dl + dr) : 0.5 * ((double) dl * dl + (double) dr * dr);
        const double dw = 0.5 * ((double) wl * wl + (double) wr * wr);
        if (di > 1e-8)
        {
            const double k = fastLeft > 0 ? levelCoefFast : levelCoef;
            if (fastLeft > 0) --fastLeft;
            inPow += k * (di - inPow);
            wetPow += k * (dw - wetPow);
            // (contador propio, no el índice del bloque: el resultado no depende del tamaño de bloque del DAW)
            if ((++levelTick & 31) == 0 && inPow > 1e-8 && wetPow > 1e-12)
                levelTarget = (float) std::clamp (std::sqrt (inPow / wetPow), 0.5, 2.0);   // sólo corrige el resto (±6 dB): sin sobresaltos
        }
        // suavizado sin escalones; muy cerca del objetivo se fija exacto (en coma flotante el paso se hace menor que
        // la precisión y se quedaría en 0,99998 para siempre: MIX 0 no sería la voz exacta). 2e-4 = 0,002 dB.
        auto glideTo = [] (float& v, float t, float k) { v += k * (t - v); if (std::abs (t - v) < 2e-4f * std::max (1.0f, std::abs (t))) v = t; };
        glideTo (levelGain, levelTarget, 0.0006f);
        glideTo (mixWet, wetTarget, 0.0015f);
        glideTo (mixDry, dryTarget, 0.0015f);
        glideTo (outSm, outTarget, 0.0015f);
        wl *= levelGain; wr *= levelGain;
        const float ol = (wl * mixWet + dl * mixDry) * outSm, orr = (wr * mixWet + dr * mixDry) * outSm;
        if (numOut > 1) { out[0][i] = ol; out[1][i] = orr; }
        else out[0][i] = 0.5f * (ol + orr);
    }
}

// --------------------------------------------------------------------------------------------- tono → nota → acorde
void VoxEngine::analysePitch() noexcept
{
    const auto pr = pitch.analyse();
    aperiodic = pr.aperiodicity;
    // ¿ruido sin tono? (respiraciones, «s», «f», «t», «j»…): se guarda por salto para usarlo alineado con el
    // centro del fragmento de la STFT, que va N/2 = 2 saltos por detrás de la ventana del detector
    noisyHist[(size_t) noisyPos] = (pr.hz <= 0.0f || pr.levelDb < -60.0f) ? 1.0f : smoothstep (0.30f, 0.50f, pr.aperiodicity);
    noisyPos = (noisyPos + 1) % (int) noisyHist.size();
    const double hopSec = (double) H / sr;
    const bool voiced = pr.hz > 0.0f && pr.aperiodicity < 0.25f && pr.levelDb > -60.0f;
    display.inputDb.store (pr.levelDb);
    if (voiced)
    {
        double m = 69.0 + 12.0 * std::log2 (pr.hz / 440.0);
        // mediana de las tres últimas (quita saltos sueltos de octava)
        recentMidi[2] = recentMidi[1]; recentMidi[1] = recentMidi[0]; recentMidi[0] = (float) m;
        recentCount = std::min (3, recentCount + 1);
        if (recentCount == 3)
        {
            float a = recentMidi[0], b = recentMidi[1], c = recentMidi[2];
            m = std::max (std::min (a, b), std::min (std::max (a, b), c));
        }
        bool known = false;
        const Key k = currentKey (known);
        const int cand = known ? nearestScaleNote (m, k) : (int) std::lround (m);
        if (target < 0) target = cand;
        else if (cand != target)
        {
            // histéresis: el vibrato y las notas de paso no hacen saltar el acorde
            if (std::abs (m - target) > 0.72)
            {
                if (cand == pending) ++pendingHops; else { pending = cand; pendingHops = 1; }
                // un salto de casi una octava casi siempre es un error del detector al cambiar de nota (sale la
                // octava de abajo unos milisegundos): se confirma durante ~27 ms antes de creérselo
                const int needHops = std::abs (cand - target) >= 10 ? 5 : 2;
                if (pendingHops >= needHops) { target = cand; pending = -1; pendingHops = 0; }
            }
            else { pending = -1; pendingHops = 0; }
        }
        else { pending = -1; pendingHops = 0; }
        updateKey (hopSec, m, std::abs (m - std::round (m)) < 0.35);
    }
    else { recentCount = 0; pending = -1; pendingHops = 0; }

    // acorde (sólo se recalcula si algo cambia)
    if (target >= 0)
    {
        bool known = false;
        const Key k = currentKey (known);
        if (target != chord.melody - lastOctave * 12 || params.octave != lastOctave || params.voices != lastVoices || known != lastKnown || ! (k == lastKey))
        {
            // el acorde se mantiene mientras la melodía siga dentro de él (si cambia la tonalidad, se empieza de cero)
            const int keep = (known && k == lastKey && known == lastKnown) ? chord.rootDegree : -1;
            Chord c = buildChord (target, k, known, params.voices, keep);
            for (auto& x : c.notes) x += params.octave * 12;
            c.melody = target + params.octave * 12;
            lastOctave = params.octave; lastVoices = params.voices; lastKnown = known; lastKey = k;
            if (c.notes != chord.notes || c.root != chord.root || c.quality != chord.quality || c.seventh != chord.seventh || c.add9 != chord.add9)
            {
                chord = c;
                synth.setNotes (chord.notes);
                publishChord();
            }
            chord.melody = c.melody;
        }
    }
    // tonalidad en pantalla
    bool known = false;
    const Key k = currentKey (known);
    display.keyRoot.store (k.root); display.keyMinor.store (k.minor ? 1 : 0);
    display.keyState.store (! params.autoKey ? 2 : (locked ? 1 : 0));
    display.learn.store (locked || ! params.autoKey ? 1.0f : (float) std::min (1.0, voicedSeconds / kLearnSeconds));
}

void VoxEngine::updateKey (double hopSec, double midi, bool stable) noexcept
{
    if (! params.autoKey || locked || ! stable) return;
    hist[(size_t) pc ((int) std::lround (midi))] += (float) hopSec;
    voicedSeconds += hopSec;
    if (voicedSeconds - lastEval < 0.75) return;
    lastEval = voicedSeconds;
    const auto g = guessKey (hist);
    const Key rel = g.key.minor ? Key { (g.key.root + 3) % 12, false } : Key { (g.key.root + 9) % 12, true };
    sameCount = (g.key == lastGuess || rel == lastGuess) ? sameCount + 1 : 1;
    lastGuess = g.key;
    if ((voicedSeconds >= kLearnSeconds && sameCount >= 3 && g.margin >= 0.03f) || (voicedSeconds >= kLearnSeconds * 2.5 && sameCount >= 2))
    {
        locked = true; lockedKey = g.key;
        learnedRoot = g.key.root; learnedMinor = g.key.minor; learnedValid = true;
    }
}

void VoxEngine::publishChord() noexcept
{
    const int n = std::min (chord.notes.size(), Display::kMaxNotes);
    for (int i = 0; i < n; ++i) display.notes[(size_t) i].store (chord.notes[i]);
    display.numNotes.store (n);
    display.root.store (chord.root);
    display.quality.store (chord.quality);
    display.flags.store ((chord.seventh ? 1 : 0) | (chord.maj7 ? 2 : 0) | (chord.add9 ? 4 : 0));
    display.melody.store (chord.melody);
    display.serial.fetch_add (1);
}

// --------------------------------------------------------------------------------------------- STFT
void VoxEngine::processFrame() noexcept
{
    const int K = N / 2 + 1;
    double eV = 0;
    for (int j = 0; j < N; ++j)
    {
        const int idx = (ringPos + j) & (N - 1);
        const float w = window[(size_t) j];
        const float vv = ringV[(size_t) idx];
        eV += (double) vv * vv;
        fftV[(size_t) j] = vv * w; fftL[(size_t) j] = ringL[(size_t) idx] * w; fftR[(size_t) j] = ringR[(size_t) idx] * w;
    }
    for (auto* v : { &fftV, &fftL, &fftR }) std::fill (v->begin() + N, v->end(), 0.0f);
    fft->performRealOnlyForwardTransform (fftV.data(), true);
    fft->performRealOnlyForwardTransform (fftL.data(), true);
    fft->performRealOnlyForwardTransform (fftR.data(), true);

    // ---- potencias por bin y por banda
    double totV = 0, hfV = 0;
    for (int k = 0; k < K; ++k)
    {
        const float a = fftV[(size_t) 2 * k], b = fftV[(size_t) 2 * k + 1];
        const float cl = fftL[(size_t) 2 * k], cli = fftL[(size_t) 2 * k + 1], cr = fftR[(size_t) 2 * k], cri = fftR[(size_t) 2 * k + 1];
        powV[(size_t) k] = a * a + b * b;
        powC[(size_t) k] = 0.5f * (cl * cl + cli * cli + cr * cr + cri * cri);
        if (k > 0) { totV += powV[(size_t) k]; if (binHz[(size_t) k] > 4000.0f) hfV += powV[(size_t) k]; }
    }
    std::array<float, kBands> bandV {}, bandC {}, gV {};
    float maxC = 0.0f;
    for (int b = 0; b < kBands; ++b)
    {
        double sv = 0, sc = 0;
        for (int k = bandEdge[(size_t) b]; k < bandEdge[(size_t) b + 1]; ++k) { sv += powV[(size_t) k]; sc += powC[(size_t) k]; }
        bandV[(size_t) b] = (float) sv; bandC[(size_t) b] = (float) sc;
        maxC = std::max (maxC, (float) sc);
    }
    const float floorC = maxC * 1e-5f + 1e-12f;

    // ---- sonidos sin tono. Dos detectores:
    //  · consonantes con mucho agudo («s», «z», «ch»): sólo en los agudos (por encima de ~3 kHz)
    //  · ruido sin tono en todo el fragmento (respiraciones, «f», «j», «t», «k»): en todo el espectro
    // Esa parte pasa tal cual desde la voz original (se entiende la letra y la respiración no suena a robot)
    // y el sintetizador se aparta ahí. El vocoder tampoco la memoriza: así no deja colas de «sss» robótico.
    const float hfRatio = totV > 1e-12 ? (float) (hfV / totV) : 0.0f;
    const float uTarget = smoothstep (0.18f, 0.5f, hfRatio) * (aperiodic > 0.18f ? 1.0f : 0.35f);
    unvoiced += (uTarget > unvoiced ? 0.8f : 0.35f) * (uTarget - unvoiced);
    const float noisyTarget = noisyHist[(size_t) ((noisyPos - 3 + (int) noisyHist.size()) % (int) noisyHist.size())];
    noisy += (noisyTarget > noisy ? 0.6f : 0.5f) * (noisyTarget - noisy);
    auto passAt = [&] (int k) { return std::max (unvoiced * hfWeight[(size_t) k], noisy); };

    for (int b = 0; b < kBands; ++b)
    {
        const int centreK = std::clamp ((int) std::lround (bandCentreBin[(size_t) b]), 0, K - 1);
        const float amp = std::sqrt (bandV[(size_t) b]) * (1.0f - passAt (centreK));
        vocEnv[(size_t) b] += (amp > vocEnv[(size_t) b] ? attackCoef : releaseCoef) * (amp - vocEnv[(size_t) b]);
        gV[(size_t) b] = vocEnv[(size_t) b] / std::sqrt (bandC[(size_t) b] + floorC);
    }

    // ---- puerta de ruido (nivel de la voz en este fragmento)
    const float frameDb = (float) (10.0 * std::log10 (eV / N + 1e-20));
    const float gateTarget = smoothstep (-64.0f, -52.0f, frameDb);
    gate += (gateTarget > gate ? 0.7f : 0.25f) * (gateTarget - gate);

    // ---- TALKBOX: envolvente LPC de la voz (con pre-énfasis para modelar bien los formantes agudos)
    bool haveLpc = false;
    if (totV > 1e-9)
    {
        for (int k = 0; k < K; ++k) { fftTmp[(size_t) 2 * k] = powV[(size_t) k] * preEmph[(size_t) k]; fftTmp[(size_t) 2 * k + 1] = 0.0f; }
        std::fill (fftTmp.begin() + 2 * K, fftTmp.end(), 0.0f);
        fft->performRealOnlyInverseTransform (fftTmp.data());
        for (int i = 0; i <= lpcOrder; ++i)
        {
            const double lag = 2.0 * kPi * 45.0 * i / sr;     // ventana de retardo gaussiana (45 Hz): picos de formante suaves
            autoc[(size_t) i] = (double) fftTmp[(size_t) i] * std::exp (-0.5 * lag * lag);
        }
        autoc[0] *= 1.0 + 1e-4;                                 // −40 dB de ruido blanco: siempre estable
        if (autoc[0] > 1e-12)
        {
            // Levinson-Durbin
            std::fill (lpc.begin(), lpc.end(), 0.0);
            lpc[0] = 1.0;
            double err = autoc[0];
            for (int i = 1; i <= lpcOrder; ++i)
            {
                double acc = autoc[(size_t) i];
                for (int j = 1; j < i; ++j) acc += lpc[(size_t) j] * autoc[(size_t) (i - j)];
                const double kk = -acc / err;
                std::copy (lpc.begin(), lpc.end(), lpcTmp.begin());
                for (int j = 1; j < i; ++j) lpc[(size_t) j] = lpcTmp[(size_t) j] + kk * lpcTmp[(size_t) (i - j)];
                lpc[(size_t) i] = kk;
                err *= (1.0 - kk * kk);
                if (err <= 1e-15) break;
            }
            std::fill (fftTmp.begin(), fftTmp.end(), 0.0f);
            for (int i = 0; i <= lpcOrder; ++i) fftTmp[(size_t) i] = (float) lpc[(size_t) i];
            fft->performRealOnlyForwardTransform (fftTmp.data(), true);
            double sumEnv = 0;
            for (int k = 0; k < K; ++k)
            {
                const float re = fftTmp[(size_t) 2 * k], im = fftTmp[(size_t) 2 * k + 1];
                const float e = 1.0f / ((re * re + im * im + 1e-12f) * preEmph[(size_t) k]);
                envT[(size_t) k] = e;
                if (k > 0) sumEnv += e;
            }
            float norm = sumEnv > 0 ? (float) (totV / sumEnv) : 0.0f;
            // La LPC exagera los valles y, al quitar el pre-énfasis, los graves (donde la voz no tiene nada) salían
            // hasta 20 dB por encima: el talkbox habría inflado los bajos del sintetizador. Cada bin se limita a
            // +9 dB sobre la energía real de su banda (los formantes caben; el error en graves, no).
            sumEnv = 0;
            for (int k = 0; k < K; ++k)
            {
                const float pos = binBand[(size_t) k];
                const int b0 = std::min ((int) pos, kBands - 1), b1 = std::min (b0 + 1, kBands - 1);
                const float fr = pos - (float) b0;
                auto dens = [&] (int b) { return std::log (bandV[(size_t) b] / (float) std::max (1, bandEdge[(size_t) b + 1] - bandEdge[(size_t) b]) + 1e-20f); };
                const float cap = 8.0f * std::exp (dens (b0) + fr * (dens (b1) - dens (b0)));
                envT[(size_t) k] = std::min (envT[(size_t) k] * norm, cap);
                if (k > 0) sumEnv += envT[(size_t) k];
            }
            // misma energía que la voz: la envolvente sólo cambia la forma, no el nivel
            norm = sumEnv > 0 ? (float) (totV / sumEnv) : 0.0f;
            for (int k = 0; k < K; ++k) envT[(size_t) k] *= norm;
            haveLpc = true;
        }
    }


    // ---- espectro de salida
    const float m = std::clamp (params.morph, 0.0f, 1.0f);
    const float te = 0.42f * std::clamp (params.tone, -1.0f, 1.0f);
    const float gMax = 60.0f;
    std::array<float, kBands> lgV {}, lcDen {};
    for (int b = 0; b < kBands; ++b)
    {
        lgV[(size_t) b] = std::log (std::max (gV[(size_t) b], 1e-7f));
        const int nb = std::max (1, bandEdge[(size_t) b + 1] - bandEdge[(size_t) b]);
        lcDen[(size_t) b] = std::log ((bandC[(size_t) b] + floorC) / (float) nb);   // densidad de potencia del carrier
    }
    for (int k = 0; k < K; ++k)
    {
        const float pos = binBand[(size_t) k];
        const int b0 = std::min ((int) pos, kBands - 1), b1 = std::min (b0 + 1, kBands - 1);
        const float fr = pos - (float) b0;
        const float lv = lgV[(size_t) b0] + fr * (lgV[(size_t) b1] - lgV[(size_t) b0]);
        float lt = std::log (1e-7f);
        if (haveLpc)
        {
            const float ld = lcDen[(size_t) b0] + fr * (lcDen[(size_t) b1] - lcDen[(size_t) b0]);
            lt = 0.5f * (std::log (envT[(size_t) k] + 1e-20f) - ld);
        }
        float g = std::exp ((1.0f - m) * lt + m * lv);
        g = std::min (g, gMax);
        if (k > 0 && te != 0.0f) g *= std::pow (std::max (binHz[(size_t) k], 60.0f) / 1000.0f, te);
        const float uw = passAt (k);
        const float carrier = k == 0 ? 0.0f : g * (1.0f - uw) * gate;
        const float cons = k == 0 ? 0.0f : (uw + 0.14f * airWeight[(size_t) k] * (1.0f - uw)) * gate;
        const float vr = fftV[(size_t) 2 * k], vi = fftV[(size_t) 2 * k + 1];
        fftL[(size_t) 2 * k] = fftL[(size_t) 2 * k] * carrier + vr * cons;
        fftL[(size_t) 2 * k + 1] = fftL[(size_t) 2 * k + 1] * carrier + vi * cons;
        fftR[(size_t) 2 * k] = fftR[(size_t) 2 * k] * carrier + vr * cons;
        fftR[(size_t) 2 * k + 1] = fftR[(size_t) 2 * k + 1] * carrier + vi * cons;
    }
    fftL[(size_t) 2 * (K - 1) + 1] = 0.0f; fftR[(size_t) 2 * (K - 1) + 1] = 0.0f;
    fft->performRealOnlyInverseTransform (fftL.data());
    fft->performRealOnlyInverseTransform (fftR.data());
    // ventana de síntesis y solapamiento (Hann × Hann al 75 % suma 1,5)
    const float scale = 1.0f / 1.5f;
    for (int j = 0; j < N; ++j)
    {
        const int idx = (olaPos + j) & (N - 1);
        const float w = window[(size_t) j] * scale;
        olaL[(size_t) idx] += fftL[(size_t) j] * w;
        olaR[(size_t) idx] += fftR[(size_t) j] * w;
    }

    // ---- pantalla (unas 45 veces por segundo)
    if (--displayCountdown <= 0)
    {
        displayCountdown = std::max (1, (int) std::lround (sr / H / 45.0));
        float peak = 1e-12f;
        for (int b = 0; b < kBands; ++b)
        {
            const int nb = std::max (1, bandEdge[(size_t) b + 1] - bandEdge[(size_t) b]);
            peak = std::max (peak, vocEnv[(size_t) b] * vocEnv[(size_t) b] / (float) nb);
        }
        displayPeak = std::max (peak, displayPeak * 0.97f);
        for (int b = 0; b < kBands; ++b)
        {
            const int nb = std::max (1, bandEdge[(size_t) b + 1] - bandEdge[(size_t) b]);
            const float db = 10.0f * std::log10 (vocEnv[(size_t) b] * vocEnv[(size_t) b] / (float) nb / displayPeak + 1e-12f);
            display.bandDb[(size_t) b].store (gate < 0.05f ? -60.0f : std::max (-60.0f, db));
        }
        for (int c = 0; c < Display::kCurve; ++c)
        {
            const double hz = 80.0 * std::pow (15000.0 / 80.0, (double) c / (Display::kCurve - 1));   // mismo eje que las bandas
            const int k = std::clamp ((int) std::lround (hz * N / sr), 1, K - 1);
            float db = -60.0f;
            if (haveLpc && gate > 0.05f) db = 10.0f * std::log10 (envT[(size_t) k] / displayPeak + 1e-12f);
            display.curveDb[(size_t) c].store (std::clamp (db, -60.0f, 6.0f));
        }
        display.activity.store (gate);
    }
}
} // namespace voxivo
