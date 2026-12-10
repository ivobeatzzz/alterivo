// voxIVO — PANTALLA. A la izquierda la tonalidad, el acorde que suena y sus notas (la que cantas, en blanco);
// a la derecha la voz de verdad: la curva lima es la «boca» (envolvente LPC, lo que usa el TALKBOX) y las
// barras son las 28 bandas del VOCODER. El mando grande pasa de una a otra también aquí.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../engine/VoxEngine.h"

namespace voxivo::ui
{
class Display : public juce::Component
{
public:
    explicit Display (const voxivo::Display& source);
    void setMorph (float m) { morph = m; }
    // MANUAL: la pantalla enseña la tonalidad elegida al momento (sin esperar a que pase audio por el motor)
    void setManualKey (int root, bool minor) { manualRoot = root; manualMinor = minor; }
    void clearManualKey() { manualRoot = -1; }
    void tick();          // ~60 veces por segundo desde el editor: lee el motor y anima
    void paint (juce::Graphics&) override;
private:
    void paintChord (juce::Graphics&, juce::Rectangle<float>);
    void paintSpectrum (juce::Graphics&, juce::Rectangle<float>);
    const voxivo::Display& src;
    std::array<float, voxivo::Display::kBands> bands {};
    std::array<float, voxivo::Display::kCurve> curve {};
    float morph = 0.35f, blink = 0.0f;
    int lastSerial = -1;
    // lo que se enseña del acorde (copiado del motor al cambiar)
    juce::String chordBase, chordExt;
    juce::StringArray noteNames; int melodyIndex = -1;
    juce::String keyText; int keyState = 0; float learn = 0.0f;
    int manualRoot = -1; bool manualMinor = false;
};
} // namespace voxivo::ui
