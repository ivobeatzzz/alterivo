#include "Params.h"

namespace voxivo
{
using namespace juce;

static String pct (float v, int) { return String (juce::roundToInt (v)) + " %"; }

AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto fl = [&] (const char* pid, const char* name, float lo, float hi, float def, std::function<String (float, int)> txt, const char* label = "")
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { pid, 1 }, name, NormalisableRange<float> (lo, hi, 0.01f), def,
                                                            AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (std::move (txt))));
    };
    fl (id::morph, "Talkbox / Vocoder", 0.0f, 100.0f, 35.0f, pct, "%");
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id::voices, 1 }, "Voices", StringArray { "SOLO", "TRIAD", "7TH", "RICH" }, 1));
    fl (id::glide, "Glide", 0.0f, 100.0f, 20.0f, pct, "%");
    fl (id::tone, "Tone", -100.0f, 100.0f, 0.0f, [] (float v, int) { const int i = juce::roundToInt (v); return i > 0 ? "+" + String (i) : String (i); });
    fl (id::width, "Width", 0.0f, 100.0f, 50.0f, pct, "%");
    fl (id::mix, "Mix", 0.0f, 100.0f, 100.0f, pct, "%");
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id::octave, 1 }, "Octave", StringArray { String::fromUTF8 ("\xe2\x88\x92" "1"), "0", "+1" }, 1));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id::output, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
                                                        { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id::keyMode, 1 }, "Key Mode", StringArray { "AUTO", "MANUAL" }, 0));
    StringArray roots; for (int i = 0; i < 12; ++i) roots.add (String::fromUTF8 (noteName (i)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id::keyRoot, 1 }, "Key", roots, 5));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id::keyScale, 1 }, "Scale", StringArray { "MAJ", "MIN" }, 1));
    return { p.begin(), p.end() };
}

EngineParams readParams (const AudioProcessorValueTreeState& s)
{
    auto v = [&] (const char* pid) { return s.getRawParameterValue (pid)->load(); };
    EngineParams e;
    e.morph = v (id::morph) / 100.0f;
    e.voices = (Voices) std::clamp ((int) std::lround (v (id::voices)), 0, 3);
    e.glide = v (id::glide) / 100.0f;
    e.tone = v (id::tone) / 100.0f;
    e.width = v (id::width) / 100.0f;
    e.mix = v (id::mix) / 100.0f;
    e.octave = std::clamp ((int) std::lround (v (id::octave)), 0, 2) - 1;
    e.outDb = v (id::output);
    e.autoKey = v (id::keyMode) < 0.5f;
    e.manualKey = { std::clamp ((int) std::lround (v (id::keyRoot)), 0, 11), v (id::keyScale) > 0.5f };
    return e;
}

String helpFor (const String& pid)
{
    auto u = [] (const char* t) { return String::fromUTF8 (t); };
    if (pid == id::morph)    return u ("De TALKBOX (cálido, hablado, la boca da forma al sintetizador) a VOCODER (robot con bandas, más ancho). Doble clic: valor por defecto.");
    if (pid == id::voices)   return u ("Cuántas voces toca el sintetizador. La melodía que cantas va siempre arriba; las demás, por debajo y dentro de la tonalidad.");
    if (pid == id::glide)    return u ("0 = saltos secos de robot entre notas. Más = las notas se deslizan.");
    if (pid == id::tone)     return u ("Más oscuro (−) o más brillante (+). El volumen no cambia.");
    if (pid == id::width)    return u ("Estéreo: abre las voces a los lados y el unísono de la melodía.");
    if (pid == id::mix)      return u ("Cuánto efecto. Al 100 % sólo suena el efecto (recomendado en una pista duplicada).");
    if (pid == id::octave)   return u ("El sintetizador una octava más grave (robot grave) o más aguda.");
    if (pid == id::output)   return u ("Nivel de salida. A 0 dB el efecto suena igual de fuerte que tu voz.");
    if (pid == id::keyMode)  return u ("AUTO: escucha unos segundos de voz y fija la tonalidad sola (se guarda con el proyecto). Pulsa AUTO otra vez para volver a escuchar. MANUAL: la eliges tú.");
    if (pid == id::keyRoot || pid == id::keyScale) return u ("Tonalidad del tema (en MANUAL).");
    return {};
}
} // namespace voxivo
