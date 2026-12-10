// voxIVO — PRESETS DE FÁBRICA. Cambian el sonido; la tonalidad y OUTPUT no se tocan (son del tema).
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace voxivo
{
struct Preset
{
    const char* name;
    float morph; int voices; float glide, tone, width, mix; int octave;   // voices 0..3, octave 0..2 (−1, 0, +1)
};

const std::vector<Preset>& factoryPresets();
void applyPreset (juce::AudioProcessorValueTreeState&, const Preset&);
} // namespace voxivo
