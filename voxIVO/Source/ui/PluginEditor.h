// voxIVO — VENTANA. Misma composición que la maqueta aprobada (900 × 690, escalable con la esquina):
// nombre arriba a la izquierda, presets arriba a la derecha, pantalla, tonalidad, voces y octava, los cinco
// mandos (el grande en el centro), OUTPUT abajo a la izquierda y el IVO de la web abajo a la derecha.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"
#include "Display.h"
#include "Widgets.h"

namespace voxivo
{
class VoxIvoEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VoxIvoEditor (VoxIvoProcessor&);
    ~VoxIvoEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Content : public juce::Component
    {
    public:
        explicit Content (VoxIvoEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintContent (g); }
        void paintOverChildren (juce::Graphics& g) override { ed.paintOver (g); }
    private:
        VoxIvoEditor& ed;
    };
    void paintContent (juce::Graphics&);
    void paintOver (juce::Graphics&);
    void timerCallback() override;
    void layoutContent();
    void showPresetMenu();
    void stepPreset (int step);
    void syncKeyRow();

    VoxIvoProcessor& proc;
    ui::LookAndFeel lnf;
    Content content { *this };
    juce::TooltipWindow tips { nullptr, 700 };
    ui::Display display;
    ui::PresetBar presets;
    ui::Segmented keyMode { { "AUTO", "MANUAL" } };
    ui::Segmented keyRoot;
    ui::Segmented keyScale { { "MAJ", "MIN" }, ui::Segmented::Style::key };
    ui::ChoiceSegmented voices, octave;
    ui::Knob tone, glide, morph, width, mix;
    ui::OutputSlider output;
    juce::ComponentBoundsConstrainer constrainer;
    juce::ParameterAttachment keyModeAtt, keyRootAtt, keyScaleAtt;
    juce::Rectangle<int> keyRowArea, voiceRowArea;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxIvoEditor)
};
} // namespace voxivo
