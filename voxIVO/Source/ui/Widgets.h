// voxIVO — piezas de la interfaz, vectoriales (nítidas a cualquier tamaño) y fieles a la maqueta aprobada.
// Mandos, conmutadores, barra de presets y deslizador de salida van unidos a sus parámetros con
// ParameterAttachment: el DAW ve cada gesto (automatización, deshacer) y la interfaz sigue a la automatización.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace voxivo::ui
{
struct Fonts
{
    Fonts();
    juce::Typeface::Ptr soraLight, soraSemi, soraBold, manBold, manX;
};
enum class F { soraLight, soraSemi, soraBold, man, manX };
juce::Font font (F face, float size, float tracking = 0.0f);
float textWidth (const juce::Font&, const juce::String&);
juce::String u8 (const char*);

void cachedShadow (juce::Graphics&, const juce::Path&, juce::Colour, int radius, juce::Point<int> offset);
void caps (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification, juce::Colour = theme::dim, float size = 9.5f, float tracking = 0.26f);
void led (juce::Graphics&, juce::Point<float> centre, float radius, float alpha = 1.0f);
void drawWordmark (juce::Graphics&, juce::Point<float> topLeft);       // «voxIVO» + línea «TALKBOX · VOCODER»
void drawIvoMark (juce::Graphics&, juce::Rectangle<float>, juce::Colour = theme::ink);   // el IVO de ivobeatz.com

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    juce::Font getPopupMenuFont() override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&,
                            const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
private:
    std::shared_ptr<void> holdFonts, holdShadows;   // fuentes y sombras viven mientras haya un editor abierto
};

// ------------------------------------------------------------------------------------- mando giratorio
class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob (juce::RangedAudioParameter&, juce::String label, bool big);
    static int boxFor (bool big) { return big ? 190 : 136; }   // lado del dibujo (mando + arco + margen de sombra)
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
    float getNormalised() const { return norm; }
    juce::String valueText() const;
    std::function<void()> onValue;   // el editor repinta lo que depende del mando (extremos del grande)
private:
    void setNorm (float v, bool notifyHost);
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment att;
    juce::String label;
    bool big;
    float norm = 0.0f, dragStart = 0.0f;
    bool dragging = false;
};

// ------------------------------------------------------------------------------------- conmutador
class Segmented : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Style { normal, key };
    Segmented (juce::StringArray names, Style = Style::normal);
    void setSelected (int i) { if (i != selected) { selected = i; repaint(); } }
    int getSelected() const { return selected; }
    int idealWidth() const;
    std::function<void (int)> onPick;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void enablementChanged() override { repaint(); }
private:
    juce::Rectangle<float> itemBounds (int i) const;
    int itemAt (juce::Point<float>) const;
    juce::Font itemFont() const;
    juce::StringArray names;
    Style style;
    int selected = -1, hover = -1;
};

// conmutador unido a un parámetro de opciones
class ChoiceSegmented : public Segmented
{
public:
    ChoiceSegmented (juce::RangedAudioParameter&, juce::StringArray names, Style = Style::normal);
private:
    juce::ParameterAttachment att;
};

// ------------------------------------------------------------------------------------- DETECT (tonalidad)
// Pastilla con LED: apagada = la tonalidad es la elegida; encendida (LED latiendo) = escuchando para fijarla.
class DetectButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    DetectButton();
    void setActive (bool a, float progress);
    int idealWidth() const;
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
private:
    bool active = false;
    float progress = 0.0f, phase = 0.0f;
};

// ------------------------------------------------------------------------------------- presets
class PresetBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    PresetBar();
    void setName (const juce::String& n) { if (n != name) { name = n; repaint(); } }
    std::function<void (int step)> onStep;
    std::function<void()> onMenu;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
private:
    int zoneAt (juce::Point<float>) const;   // 0 anterior, 1 nombre, 2 siguiente
    juce::String name;
    int hover = -1;
};

// ------------------------------------------------------------------------------------- salida
class OutputSlider : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputSlider (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    static constexpr float kTrackW = 150.0f;
private:
    void setFromX (float x);
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment att;
    float norm = 0.5f;
};
} // namespace voxivo::ui
