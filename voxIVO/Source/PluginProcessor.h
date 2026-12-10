// voxIVO — PROCESADOR. Pasa los parámetros al motor, informa la latencia al DAW y guarda con el proyecto
// los ajustes, la tonalidad (KEY + MAJ/MIN) y el tamaño de la ventana.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "core/Params.h"
#include "engine/VoxEngine.h"
#include "presets/Presets.h"

namespace voxivo
{
class VoxIvoProcessor : public juce::AudioProcessor, private juce::Timer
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

    // Tonalidad: siempre la eligen KEY y MAJ/MIN. DETECT escucha una vez, la escribe en esos dos parámetros y se
    // apaga solo; nada más la cambia (ni presets, ni el resto de mandos, ni el teclado).
    void startDetect();
    void stopDetect() { detecting = false; }
    bool isDetecting() const { return detecting.load(); }
    float detectProgress() const { return engine.display.learn.load(); }

private:
    void timerCallback() override;
    void setParamValue (const char* pid, float value);
    std::atomic<bool> detecting { false };
    std::vector<float> bypassRing; int bypassPos = 0, bypassLen = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxIvoProcessor)
};
} // namespace voxivo
