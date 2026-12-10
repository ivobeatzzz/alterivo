#include "PluginEditor.h"

namespace voxivo
{
using namespace voxivo::theme;
using ui::F;

static juce::StringArray rootNames()
{
    juce::StringArray s;
    for (int i = 0; i < 12; ++i) s.add (juce::String::fromUTF8 (noteName (i)));
    return s;
}
static juce::RangedAudioParameter& P (VoxIvoProcessor& p, const char* pid) { return *p.apvts.getParameter (pid); }

VoxIvoEditor::VoxIvoEditor (VoxIvoProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      display (p.engine.display),
      keyRoot (rootNames(), ui::Segmented::Style::key),
      voices (P (p, id::voices), { "SOLO", "TRIAD", "7TH", "RICH" }),
      octave (P (p, id::octave), { juce::String::fromUTF8 ("\xe2\x88\x92" "1"), "0", "+1" }),
      tone (P (p, id::tone), "TONE", false),
      glide (P (p, id::glide), "GLIDE", false),
      morph (P (p, id::morph), "", true),
      width (P (p, id::width), "WIDTH", false),
      mix (P (p, id::mix), "MIX", false),
      output (P (p, id::output)),
      keyModeAtt (P (p, id::keyMode), [this] (float) { syncKeyRow(); }),
      keyRootAtt (P (p, id::keyRoot), [this] (float) { syncKeyRow(); }),
      keyScaleAtt (P (p, id::keyScale), [this] (float) { syncKeyRow(); })
{
    setLookAndFeel (&lnf);
    content.setLookAndFeel (&lnf);
    tips.setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &display, &presets, &keyMode, &keyRoot, &keyScale, &voices, &octave,
                                                                        &tone, &glide, &morph, &width, &mix, &output })
        content.addAndMakeVisible (c);

    // ayudas
    tone.setTooltip (helpFor (id::tone)); glide.setTooltip (helpFor (id::glide)); morph.setTooltip (helpFor (id::morph));
    width.setTooltip (helpFor (id::width)); mix.setTooltip (helpFor (id::mix)); output.setTooltip (helpFor (id::output));
    voices.setTooltip (helpFor (id::voices)); octave.setTooltip (helpFor (id::octave));
    keyMode.setTooltip (helpFor (id::keyMode)); keyRoot.setTooltip (helpFor (id::keyRoot)); keyScale.setTooltip (helpFor (id::keyScale));
    presets.setTooltip (juce::String::fromUTF8 ("Presets de fábrica. Flechas: anterior / siguiente. Nombre: lista completa. No tocan la tonalidad."));
    morph.onValue = [this] { display.setMorph (morph.getNormalised()); content.repaint (morph.getBounds().withHeight (260).expanded (60, 0)); };
    display.setMorph (morph.getNormalised());

    // tonalidad: AUTO otra vez = volver a escuchar; al pasar a MANUAL se parte de la tonalidad detectada
    keyMode.onPick = [this] (int i)
    {
        const bool isAuto = proc.apvts.getRawParameterValue (id::keyMode)->load() < 0.5f;
        if (i == 0)
        {
            if (isAuto) proc.relearnKey();
            else keyModeAtt.setValueAsCompleteGesture (0.0f);
        }
        else if (isAuto)
        {
            const auto k = proc.shownKey();
            if (proc.engine.display.keyState.load() == 1)
            {
                keyRootAtt.setValueAsCompleteGesture ((float) k.root);
                keyScaleAtt.setValueAsCompleteGesture (k.minor ? 1.0f : 0.0f);
            }
            keyModeAtt.setValueAsCompleteGesture (1.0f);
        }
    };
    keyRoot.onPick = [this] (int i) { keyRootAtt.setValueAsCompleteGesture ((float) i); };
    keyScale.onPick = [this] (int i) { keyScaleAtt.setValueAsCompleteGesture ((float) i); };

    presets.setName (proc.presetName);
    presets.onStep = [this] (int s) { stepPreset (s); };
    presets.onMenu = [this] { showPresetMenu(); };

    keyModeAtt.sendInitialUpdate(); keyRootAtt.sendInitialUpdate(); keyScaleAtt.sendInitialUpdate();
    layoutContent();

    // ventana escalable con la esquina, manteniendo la proporción (60 % … 160 %)
    constrainer.setFixedAspectRatio ((double) kW / kH);
    constrainer.setSizeLimits ((int) (kW * 0.6), (int) (kH * 0.6), (int) (kW * 1.6), (int) (kH * 1.6));
    setConstrainer (&constrainer);
    setResizable (true, true);
    const float s = juce::jlimit (0.6f, 1.6f, proc.uiScale.load());
    setSize (juce::roundToInt (kW * s), juce::roundToInt (kH * s));
    startTimerHz (60);
}

VoxIvoEditor::~VoxIvoEditor()
{
    stopTimer();
    tips.setLookAndFeel (nullptr);
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void VoxIvoEditor::paint (juce::Graphics& g) { g.fillAll (bg); }

void VoxIvoEditor::resized()
{
    const float s = (float) getWidth() / kW;
    content.setBounds (0, 0, kW, kH);
    content.setTransform (juce::AffineTransform::scale (s));
    proc.uiScale = s;
}

void VoxIvoEditor::layoutContent()
{
    display.setBounds (44, 106, 812, 196);
    presets.setBounds (kW - 44 - 300, 34, 300, 46);
    // fila de la tonalidad: «KEY» + AUTO/MANUAL + 12 notas + MAJ/MIN, centrada
    {
        const int capW = 26, h = 40;
        const int wMode = keyMode.idealWidth(), wRoot = keyRoot.idealWidth(), wScale = keyScale.idealWidth();
        const int total = capW + 14 + wMode + 12 + wRoot + 12 + wScale;
        int x = (kW - total) / 2;
        keyRowArea = { x, 318, capW, h };
        x += capW + 14;
        keyMode.setBounds (x, 318, wMode, h); x += wMode + 12;
        keyRoot.setBounds (x, 318, wRoot, h); x += wRoot + 12;
        keyScale.setBounds (x, 318, wScale, h);
    }
    // fila de voces y octava
    {
        const int capV = 50, capO = 50, h = 40;
        const int wV = voices.idealWidth(), wO = octave.idealWidth();
        const int total = capV + 14 + wV + 28 + capO + 14 + wO;
        int x = (kW - total) / 2;
        voiceRowArea = { x, 368, total, h };
        x += capV + 14;
        voices.setBounds (x, 368, wV, h); x += wV + 28 + capO + 14;
        octave.setBounds (x, 368, wO, h);
    }
    // mandos: todos con el centro a la misma altura (y = 513)
    auto placeKnob = [] (ui::Knob& k, int cx, bool big)
    {
        const int box = ui::Knob::boxFor (big);
        const int w = big ? box : box + 4;
        k.setBounds (cx - w / 2, 513 - box / 2, w, big ? box : box + 52);
    };
    placeKnob (tone, 132, false); placeKnob (glide, 272, false); placeKnob (morph, 450, true);
    placeKnob (width, 628, false); placeKnob (mix, 768, false);
    output.setBounds (44 + 62, kH - 22 - 26, (int) ui::OutputSlider::kTrackW + 14 + 90, 26);
}

void VoxIvoEditor::paintContent (juce::Graphics& g)
{
    const auto b = juce::Rectangle<float> (0, 0, (float) kW, (float) kH);
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bg, 0, (float) kH, false));
    g.fillRect (b);
    g.setColour (edge); g.drawRect (b, 1.0f);
    ui::drawWordmark (g, { 44.0f, 26.0f });
    // rótulos de las filas
    ui::caps (g, "KEY", keyRowArea.toFloat(), juce::Justification::centredLeft);
    ui::caps (g, "VOICES", juce::Rectangle<float> ((float) voiceRowArea.getX(), 368, 50, 40), juce::Justification::centredLeft);
    ui::caps (g, "OCTAVE", juce::Rectangle<float> ((float) octave.getX() - 64, 368, 50, 40), juce::Justification::centredLeft);
    // extremos del mando grande y su valor
    {
        const float y = 418.0f + 172.0f, cx = 450.0f;
        const bool vocoderSide = morph.getNormalised() >= 0.5f;
        ui::caps (g, "TALKBOX", { cx - 125, y, 110, 14 }, juce::Justification::centredLeft, vocoderSide ? dim : ink, 10.0f, 0.26f);
        ui::caps (g, "VOCODER", { cx + 15, y, 110, 14 }, juce::Justification::centredRight, vocoderSide ? ink : dim, 10.0f, 0.26f);
        g.setColour (theme::led);
        g.setFont (ui::font (F::soraBold, 13.0f));
        g.drawText (morph.valueText(), juce::Rectangle<float> (cx - 40, y - 2, 80, 16), juce::Justification::centred, false);
    }
    ui::caps (g, "OUTPUT", { 44.0f, (float) kH - 22 - 26, 60, 26 }, juce::Justification::centredLeft);
    ui::drawIvoMark (g, { (float) kW - 44 - 56, (float) kH - 22 - 23, 56, 20 });
}

void VoxIvoEditor::paintOver (juce::Graphics& g)
{
    // grano muy fino por encima de todo: material, no plano (la maqueta lo lleva al 3,5 %)
    static const juce::Image grain = []
    {
        juce::Image img (juce::Image::ARGB, 160, 160, true);
        juce::Random r (1234);
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 160; ++x)
            {
                const auto v = (juce::uint8) r.nextInt (256);
                img.setPixelAt (x, y, juce::Colour (v, v, v).withAlpha ((juce::uint8) 9));
            }
        return img;
    }();
    g.setTiledImageFill (grain, 0, 0, 1.0f);
    g.fillRect (0, 0, kW, kH);
}

void VoxIvoEditor::syncKeyRow()
{
    const bool isAuto = proc.apvts.getRawParameterValue (id::keyMode)->load() < 0.5f;
    keyMode.setSelected (isAuto ? 0 : 1);
    keyRoot.setEnabled (! isAuto);
    keyScale.setEnabled (! isAuto);
    if (! isAuto)
    {
        keyRoot.setSelected ((int) std::lround (proc.apvts.getRawParameterValue (id::keyRoot)->load()));
        keyScale.setSelected (proc.apvts.getRawParameterValue (id::keyScale)->load() > 0.5f ? 1 : 0);
    }
}

void VoxIvoEditor::timerCallback()
{
    if (proc.apvts.getRawParameterValue (id::keyMode)->load() > 0.5f)
        display.setManualKey ((int) std::lround (proc.apvts.getRawParameterValue (id::keyRoot)->load()), proc.apvts.getRawParameterValue (id::keyScale)->load() > 0.5f);
    else display.clearManualKey();
    display.tick();
    // en AUTO las notas muestran la tonalidad detectada (o nada mientras escucha)
    if (proc.apvts.getRawParameterValue (id::keyMode)->load() < 0.5f)
    {
        const bool locked = proc.engine.display.keyState.load() == 1;
        keyRoot.setSelected (locked ? proc.engine.display.keyRoot.load() : -1);
        keyScale.setSelected (locked ? proc.engine.display.keyMinor.load() : -1);
    }
    presets.setName (proc.presetName);
}

void VoxIvoEditor::stepPreset (int step)
{
    const int n = (int) factoryPresets().size();
    proc.loadPreset ((proc.currentPreset + step + n) % n);
    presets.setName (proc.presetName);
}

void VoxIvoEditor::showPresetMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&lnf);
    const auto& list = factoryPresets();
    for (int i = 0; i < (int) list.size(); ++i) m.addItem (i + 1, list[(size_t) i].name, true, i == proc.currentPreset);
    juce::Component::SafePointer<VoxIvoEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presets).withMinimumWidth (presets.getWidth()),
                     [safe] (int r) { if (safe != nullptr && r > 0) { safe->proc.loadPreset (r - 1); safe->presets.setName (safe->proc.presetName); } });
}
} // namespace voxivo
