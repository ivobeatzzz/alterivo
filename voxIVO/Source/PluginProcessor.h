// voxIVO — PROCESADOR. Pasa los parámetros al motor, informa la latencia al DAW y guarda con el proyecto
// los ajustes, la tonalidad que AUTO ha aprendido y el tamaño de la ventana.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "core/Params.h"
#include "engine/VoxEngine.h"
#include "presets/Presets.h"

namespace voxivo
{
class VoxIvoProcessor : public juce::AudioProcessor
{
public:
    VoxIvoProcessor();
    ~VoxIvoProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "voxIVO"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.25; }

    int getNumPrograms() override { return (int) factoryPresets().size(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    VoxEngine engine;
    std::atomic<float> uiScale { 1.0f };
    juce::String presetName { "Init" };
    int currentPreset = 0;

    void loadPreset (int index);
    void relearnKey() { engine.relearnKey(); }
    // la tonalidad que se ve ahora (aprendida o elegida) para pasar de AUTO a MANUAL sin perderla
    Key shownKey() const { return { engine.display.keyRoot.load(), engine.display.keyMinor.load() == 1 }; }

private:
    std::vector<float> bypassRing; int bypassPos = 0, bypassLen = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxIvoProcessor)
};
} // namespace voxivo
