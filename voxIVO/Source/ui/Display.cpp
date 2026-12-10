#include "Display.h"
#include "Widgets.h"

namespace voxivo::ui
{
using namespace voxivo::theme;

Display::Display (const voxivo::Display& s) : src (s)
{
    bands.fill (-60.0f); curve.fill (-60.0f);
    setInterceptsMouseClicks (false, false);
}

void Display::tick()
{
    // envolventes: suben rápido y bajan suave (se lee como un medidor, no parpadea)
    for (size_t b = 0; b < bands.size(); ++b)
    {
        const float t = src.bandDb[b].load();
        bands[b] += (t > bands[b] ? 0.55f : 0.16f) * (t - bands[b]);
    }
    for (size_t c = 0; c < curve.size(); ++c)
    {
        const float t = src.curveDb[c].load();
        curve[c] += (t > curve[c] ? 0.5f : 0.14f) * (t - curve[c]);
    }
    blink += 0.06f; if (blink > juce::MathConstants<float>::twoPi) blink -= juce::MathConstants<float>::twoPi;

    // tonalidad
    const int ks = manualRoot >= 0 ? 2 : (src.keyState.load() == 2 ? 1 : src.keyState.load());
    const bool minr = manualRoot >= 0 ? manualMinor : src.keyMinor.load() == 1;
    const juce::String scale = minr ? "MINOR" : "MAJOR";
    const juce::String root = juce::String::fromUTF8 (noteName (manualRoot >= 0 ? manualRoot : src.keyRoot.load()));
    learn = src.learn.load();
    keyState = ks;
    const auto dotSep = juce::String::fromUTF8 (" \xc2\xb7 ");
    if (ks == 0) keyText = "LISTENING" + dotSep + juce::String (juce::roundToInt (learn * 100.0f)) + " %";
    else keyText = "KEY " + root + " " + scale + dotSep + (ks == 2 ? "MANUAL" : "AUTO");

    // acorde (sólo si ha cambiado)
    const int serial = src.serial.load();
    if (serial != lastSerial)
    {
        lastSerial = serial;
        Chord c;
        c.root = src.root.load(); c.quality = src.quality.load();
        const int fl = src.flags.load();
        c.seventh = (fl & 1) != 0; c.maj7 = (fl & 2) != 0; c.add9 = (fl & 4) != 0;
        const auto nm = chordName (c);
        chordBase = juce::String::fromUTF8 (nm.first.c_str()); chordExt = juce::String::fromUTF8 (nm.second.c_str());
        // notas sin repetir (de grave a agudo); la que cantas, en blanco
        noteNames.clear(); melodyIndex = -1;
        const int n = std::min (src.numNotes.load(), voxivo::Display::kMaxNotes), mel = src.melody.load();
        std::vector<int> seen;
        for (int i = 0; i < n; ++i)
        {
            const int p = pc (src.notes[(size_t) i].load());
            if (std::find (seen.begin(), seen.end(), p) != seen.end()) continue;
            seen.push_back (p);
            noteNames.add (juce::String::fromUTF8 (noteName (p)));
            if (p == pc (mel)) melodyIndex = noteNames.size() - 1;
        }
        // la melodía ya salió antes si estaba doblada: se marca su última aparición (la de arriba)
        for (int i = 0; i < noteNames.size(); ++i) if (noteNames[i] == juce::String::fromUTF8 (noteName (pc (mel)))) melodyIndex = i;
    }
    repaint();
}

void Display::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    juce::Path p; p.addRoundedRectangle (b, 18.0f);
    g.setColour (screen); g.fillPath (p);
    {   // sombra interior (pantalla hundida)
        juce::Path ring; ring.addRectangle (b.expanded (30)); ring.addRoundedRectangle (b, 18.0f); ring.setUsingNonZeroWinding (false);
        g.saveState(); g.reduceClipRegion (p);
        cachedShadow (g, ring, juce::Colours::black.withAlpha (0.6f), 12, { 0, 2 });
        g.restoreState();
    }
    g.setColour (edge); g.drawRoundedRectangle (b.reduced (0.5f), 17.5f, 1.0f);
    paintChord (g, { 28.0f, 22.0f, 210.0f, b.getHeight() - 44.0f });
    // separador
    juce::ColourGradient sep (juce::Colours::white.withAlpha (0.0f), 244, 24, juce::Colours::white.withAlpha (0.0f), 244, b.getHeight() - 24, false);
    sep.addColour (0.5, juce::Colours::white.withAlpha (0.07f));
    g.setGradientFill (sep); g.fillRect (244.0f, 24.0f, 1.0f, b.getHeight() - 48.0f);
    paintSpectrum (g, { 262.0f, 18.0f, b.getWidth() - 262.0f - 22.0f, b.getHeight() - 36.0f });
}

void Display::paintChord (juce::Graphics& g, juce::Rectangle<float> r)
{
    // LED: fijo con la tonalidad decidida, late mientras AUTO escucha
    const float a = keyState == 0 ? 0.35f + 0.65f * (0.5f + 0.5f * std::sin (blink)) : 1.0f;
    led (g, { r.getX() + 3.5f, r.getY() + 7.0f }, 3.5f, a);
    caps (g, keyText, { r.getX() + 15.0f, r.getY(), r.getWidth() + 20, 14.0f }, juce::Justification::centredLeft, dim, 9.5f, 0.24f);
    const float nameY = r.getY() + 32.0f;
    if (chordBase.isEmpty() || src.numNotes.load() == 0)
    {
        g.setColour (faint); g.setFont (font (F::soraBold, 64.0f, -0.03f));
        g.drawText (juce::String::fromUTF8 ("\xe2\x80\x94"), juce::Rectangle<float> (r.getX(), nameY, r.getWidth(), 60), juce::Justification::centredLeft, false);
        caps (g, "SING TO START", { r.getX(), nameY + 74.0f, r.getWidth(), 16 }, juce::Justification::centredLeft, dim, 10.0f, 0.2f);
        return;
    }
    const auto big = font (F::soraBold, 64.0f, -0.03f), small = font (F::soraSemi, 34.0f, -0.01f);
    // si el nombre no cabe (p. ej. «B♭maj7(9)») se reduce todo un poco
    float scale = 1.0f;
    const float wTotal = textWidth (big, chordBase) + textWidth (small, chordExt);
    if (wTotal > r.getWidth()) scale = r.getWidth() / wTotal;
    const auto bigS = font (F::soraBold, 64.0f * scale, -0.03f), smallS = font (F::soraSemi, 34.0f * scale, -0.01f);
    const float wb = textWidth (bigS, chordBase);
    // las dos partes sobre la misma línea base (como «Fm<small>7</small>» en la maqueta)
    const float baseline = nameY + 30.0f + bigS.getAscent() * 0.5f - bigS.getDescent() * 0.2f;
    g.setColour (ink);
    g.setFont (bigS); g.drawSingleLineText (chordBase, juce::roundToInt (r.getX()), juce::roundToInt (baseline));
    g.setFont (smallS); g.drawSingleLineText (chordExt, juce::roundToInt (r.getX() + wb + 1.0f), juce::roundToInt (baseline));
    // notas
    juce::AttributedString s;
    const auto nf = font (F::man, 13.0f, 0.05f);
    for (int i = 0; i < noteNames.size(); ++i)
    {
        if (i > 0) s.append (juce::String::fromUTF8 (" \xc2\xb7 "), nf, mute);
        s.append (noteNames[i], nf, i == melodyIndex ? ink : mute);
    }
    s.setJustification (juce::Justification::centredLeft);
    s.draw (g, { r.getX(), nameY + 72.0f, r.getWidth() + 10, 18 });
}

void Display::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float W = r.getWidth(), H = r.getHeight(), base = r.getY() + H - 20.0f, top = r.getY() + 6.0f;
    auto yOf = [&] (float db) { return base - juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * (base - top); };
    // rejilla
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    for (int i = 1; i < 4; ++i) g.fillRect (r.getX(), std::round (r.getY() + (base - r.getY()) * i / 4.0f), W, 1.0f);
    const float m = juce::jlimit (0.0f, 1.0f, morph);
    // eje: 80 Hz … 15 kHz logarítmico (el mismo de las bandas del motor y de la curva)
    auto xOfHz = [&] (double hz) { return r.getX() + (float) (std::log (hz / 80.0) / std::log (15000.0 / 80.0)) * W; };
    // VOCODER: bandas
    const int nb = voxivo::Display::kBands;
    const float bw = W / nb;
    g.setColour (ink.withAlpha (0.10f + 0.62f * m));
    for (int b = 0; b < nb; ++b)
    {
        const float y = yOf (bands[(size_t) b]);
        const float h = std::max (2.0f, base - y);
        g.fillRoundedRectangle (r.getX() + b * bw + 1.5f, base - h, bw - 3.0f, h, 2.0f);
    }
    // TALKBOX: curva (la boca)
    juce::Path curveP;
    const int nc = voxivo::Display::kCurve;
    for (int c = 0; c < nc; ++c)
    {
        const float x = r.getX() + W * c / (nc - 1), y = yOf (curve[(size_t) c]);
        if (c == 0) curveP.startNewSubPath (x, y); else curveP.lineTo (x, y);
    }
    juce::Path fill (curveP);
    fill.lineTo (r.getRight(), base); fill.lineTo (r.getX(), base); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (theme::led.withAlpha (0.16f * (1.0f - m)), 0, top, theme::led.withAlpha (0.0f), 0, base, false));
    g.fillPath (fill);
    g.setColour (theme::led.withAlpha (0.95f - 0.7f * m));
    g.strokePath (curveP, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // frecuencias
    g.setFont (font (F::manX, 9.0f, 0.06f));
    g.setColour (dim);
    for (auto [txt, hz] : { std::pair<const char*, double> { "100", 100 }, { "500", 500 }, { "1K", 1000 }, { "3K", 3000 }, { "8K", 8000 } })
        g.drawText (txt, juce::Rectangle<float> (xOfHz (hz) - 2.0f, r.getBottom() - 12.0f, 40, 12), juce::Justification::centredLeft, false);
}
} // namespace voxivo::ui
