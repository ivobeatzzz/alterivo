// voxIVO — PARÁMETROS. Cada uno hace algo real en el motor (engine/VoxEngine.cpp): nada decorativo.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../engine/VoxEngine.h"

namespace voxivo::id
{
inline constexpr const char* morph   = "morph";     // TALKBOX ↔ VOCODER
inline constexpr const char* voices  = "voices";    // SOLO · TRIAD · 7TH · RICH
inline constexpr const char* glide   = "glide";
inline constexpr const char* tone    = "tone";
inline constexpr const char* width   = "width";
inline constexpr const char* mix     = "mix";
inline constexpr const char* octave  = "octave";    // −1 · 0 · +1
inline constexpr const char* output  = "output";
inline constexpr const char* keyRoot = "keyRoot";   // C … B
inline constexpr const char* keyScale = "keyScale"; // MAJ · MIN
} // namespace voxivo::id

namespace voxivo
{
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
// detecting: el botón DETECT está escuchando la tonalidad (no es un parámetro: no se automatiza)
EngineParams readParams (const juce::AudioProcessorValueTreeState&, bool detecting);
juce::String helpFor (const juce::String& pid);   // texto de ayuda (tooltip) de cada control
} // namespace voxivo
