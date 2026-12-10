#include "Presets.h"
#include "../core/Params.h"

namespace voxivo
{
const std::vector<Preset>& factoryPresets()
{
    // Pensados para temas reales (talkbox y vocoder de los discos), no para demostrar el plugin.
    // voices: 0 SOLO · 1 TRIAD · 2 7TH · 3 RICH      octave: 0 = −1 · 1 = 0 · 2 = +1
    //                                  morph voices glide tone  width mix  octave
    static const std::vector<Preset> p {
        { "Init",                            35,  1,  20,   0,   50,  100, 1 },
        // talkbox de toda la vida (funk, West Coast, «California Love»): una voz, el tubo, portamento y brillo
        { "Talkbox Cl\xc3\xa1sico",             0,  0,  22,  25,   15,  100, 1 },
        // talkbox tocando acordes detrás del estribillo (R&B, pop, reggaetón)
        { "Talkbox Armon\xc3\xad" "as",             12,  1,  18,  15,   55,  100, 1 },
        // talkbox una octava abajo doblando la voz (trap, reggaetón oscuro)
        { "Talkbox Grave",                    8,  0,  15,   5,   20,  100, 0 },
        // coros robóticos del hook en una pista duplicada (estilo Prismizer)
        { "Coros Robot",                     80,  2,   6,   5,   85,  100, 1 },
        // coro de vocoder amplio y suave (pop, baladas, intros)
        { "Vocoder Pop",                     95,  3,  30, -10,  100,  100, 1 },
        // robot francés: vocoder de una voz, seco y brillante, saltos de nota exactos
        { "Robot Daft",                      70,  0,   0,  35,   30,  100, 1 },
        // en la pista de la voz principal: tu voz + el efecto por debajo (pon voxIVO detrás de tu Auto-Tune)
        { "Capa sobre la Voz",               45,  1,  12,  10,   75,   40, 1 },
        // ad-libs robóticos una octava arriba
        { "Ad-libs Robot",                   30,  0,   8,  30,   40,  100, 2 },
    };
    return p;
}

void applyPreset (juce::AudioProcessorValueTreeState& s, const Preset& p)
{
    auto set = [&] (const char* pid, float v)
    {
        if (auto* prm = s.getParameter (pid))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };
    set (id::morph, p.morph); set (id::voices, (float) p.voices); set (id::glide, p.glide); set (id::tone, p.tone);
    set (id::width, p.width); set (id::mix, p.mix); set (id::octave, (float) p.octave);
}
} // namespace voxivo
