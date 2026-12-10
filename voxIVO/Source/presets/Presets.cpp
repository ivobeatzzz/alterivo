#include "Presets.h"
#include "../core/Params.h"

namespace voxivo
{
const std::vector<Preset>& factoryPresets()
{
    //                         morph voices glide tone  width mix  octave
    static const std::vector<Preset> p {
        { "Init",               35,  1,  20,   0,   50,  100, 1 },
        { "Talk Funk",          10,  0,  12,  25,   25,  100, 1 },   // talkbox clásico: una voz, brillante, saltos cortos
        { "Daft Lead",          30,  0,  35,  40,   45,  100, 1 },   // lead con deslizamiento
        { "Robot Chords",       85,  2,   0,  10,   60,  100, 1 },   // vocoder con séptimas, saltos secos
        { "Choir Machine",      70,  3,  45, -20,   90,  100, 1 },   // coro sintético ancho
        { "Deep Vox",           30,  1,  15, -35,   40,  100, 0 },   // una octava abajo, oscuro
        { "Soft Pad",          100,  3,  70, -45,  100,  100, 1 },   // colchón suave detrás de la voz
        { "Hard Tune Box",       0,  0,   0,  55,   20,  100, 1 },   // robot seco y brillante
        { "Air Harmony",        55,  1,  30,  30,   80,   45, 1 },   // armonía mezclada con la voz natural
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
