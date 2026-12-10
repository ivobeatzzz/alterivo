#include "Widgets.h"
#include "BinaryData.h"
#include <unordered_map>

namespace voxivo::ui
{
using namespace voxivo::theme;
using PST = juce::PathStrokeType;

// ------------------------------------------------------------------------------------- fuentes
Fonts::Fonts()
{
    auto load = [] (const char* d, int s) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) s); };
    soraLight = load (BinaryData::SoraLight_ttf, BinaryData::SoraLight_ttfSize);
    soraSemi  = load (BinaryData::SoraSemiBold_ttf, BinaryData::SoraSemiBold_ttfSize);
    soraBold  = load (BinaryData::SoraBold_ttf, BinaryData::SoraBold_ttfSize);
    manBold   = load (BinaryData::ManropeBold_ttf, BinaryData::ManropeBold_ttfSize);
    manX      = load (BinaryData::ManropeExtraBold_ttf, BinaryData::ManropeExtraBold_ttfSize);
}

juce::Font font (F face, float size, float tracking)
{
    // sin «static»: un puntero estático sobreviviría a la descarga de JUCE cuando el DAW cierra el último voxIVO
    const juce::SharedResourcePointer<Fonts> f;
    juce::Typeface::Ptr tf;
    switch (face)
    {
        case F::soraLight: tf = f->soraLight; break;
        case F::soraSemi:  tf = f->soraSemi; break;
        case F::soraBold:  tf = f->soraBold; break;
        case F::man:       tf = f->manBold; break;
        case F::manX:      tf = f->manX; break;
    }
    auto o = tf != nullptr ? juce::FontOptions (tf) : juce::FontOptions (size, juce::Font::bold);
    return juce::Font (o.withPointHeight (size).withKerningFactor (tracking));
}
float textWidth (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

// ------------------------------------------------------------------------------------- sombras con caché
namespace
{
struct ShadowCache
{
    struct Entry { juce::Image img; juce::uint32 lastUse = 0; };
    std::unordered_map<juce::uint64, Entry> map;
    juce::uint32 clock = 0;
    size_t pixels = 0;
};
juce::uint64 shapeKey (const juce::Path& p, juce::Point<float> origin, int radius)
{
    juce::uint64 h = 1469598103934665603ull;
    auto mix = [&h] (juce::int64 v) { h ^= (juce::uint64) v; h *= 1099511628211ull; };
    mix (radius);
    for (juce::Path::Iterator it (p); it.next();)
    {
        mix ((juce::int64) it.elementType);
        for (float v : { it.x1 - origin.x, it.y1 - origin.y, it.x2 - origin.x, it.y2 - origin.y, it.x3 - origin.x, it.y3 - origin.y })
            mix ((juce::int64) std::lround (v * 8.0f));
    }
    return h;
}
} // namespace

void cachedShadow (juce::Graphics& g, const juce::Path& path, juce::Colour colour, int radius, juce::Point<int> offset)
{
    if (radius <= 0 || path.isEmpty()) return;
    const auto area = (path.getBounds().getSmallestIntegerContainer() + offset).expanded (radius + 1);
    if (area.getWidth() <= 2 || area.getHeight() <= 2 || ! g.getClipBounds().intersects (area)) return;
    const juce::SharedResourcePointer<ShadowCache> cache;
    auto& c = *cache;
    const auto key = shapeKey (path, area.getPosition().toFloat() - offset.toFloat(), radius);
    auto it = c.map.find (key);
    if (it == c.map.end())
    {
        juce::Image img (juce::Image::SingleChannel, area.getWidth(), area.getHeight(), true, juce::SoftwareImageType());
        {
            juce::Graphics g2 (img);
            g2.setColour (juce::Colours::white);
            g2.fillPath (path, juce::AffineTransform::translation ((float) (offset.x - area.getX()), (float) (offset.y - area.getY())));
        }
        img.getPixelData()->applySingleChannelBoxBlurEffect (radius);
        c.pixels += (size_t) area.getWidth() * (size_t) area.getHeight();
        while (c.pixels > 6'000'000 && ! c.map.empty())
        {
            auto oldest = c.map.begin();
            for (auto e = c.map.begin(); e != c.map.end(); ++e) if (e->second.lastUse < oldest->second.lastUse) oldest = e;
            c.pixels -= (size_t) oldest->second.img.getWidth() * (size_t) oldest->second.img.getHeight();
            c.map.erase (oldest);
        }
        it = c.map.emplace (key, ShadowCache::Entry { img, 0 }).first;
    }
    it->second.lastUse = ++c.clock;
    g.setColour (colour);
    g.drawImageAt (it->second.img, area.getX(), area.getY(), true);
}

void caps (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour c, float size, float tracking)
{
    // «tracking» en em, como en la maqueta (CSS letter-spacing). JUCE lo mide sobre la altura de la fuente,
    // que en Manrope es ~1,7 em: se convierte para que el espaciado sea el mismo que en la maqueta.
    g.setColour (c);
    g.setFont (font (F::manX, size, tracking * 0.6f));
    g.drawText (t, r, j, false);
}

void led (juce::Graphics& g, juce::Point<float> c, float r, float alpha)
{
    juce::ColourGradient glow (theme::led.withAlpha (0.45f * alpha), c.x, c.y, theme::led.withAlpha (0.0f), c.x + r * 3.2f, c.y, true);
    g.setGradientFill (glow);
    g.fillEllipse (c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
    g.setColour (theme::led.withAlpha (alpha));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
}

void drawWordmark (juce::Graphics& g, juce::Point<float> p)
{
    // «vox» Sora Light + «IVO» Sora Bold, 34 px; debajo la línea del plugin (igual en todos los IVO)
    const auto light = font (F::soraLight, 34.0f, -0.01f), bold = font (F::soraBold, 34.0f, -0.01f);
    const float w1 = textWidth (light, "vox");
    g.setColour (ink);
    g.setFont (light); g.drawText ("vox", juce::Rectangle<float> (p.x, p.y, w1 + 4, 42), juce::Justification::centredLeft, false);
    g.setFont (bold); g.drawText ("IVO", juce::Rectangle<float> (p.x + w1, p.y, 120, 42), juce::Justification::centredLeft, false);
    caps (g, u8 ("TALKBOX \xc2\xb7 VOCODER"), { p.x + 2, p.y + 44, 260, 14 }, juce::Justification::centredLeft, dim, 9.5f, 0.26f);
}

void drawIvoMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    // el IVO de ivobeatz.com (símbolo «ivo-mk», inclinado). Unidades de fuente con el eje Y hacia arriba.
    static const char* d = "M89.0 0 235.2 688H469.5L323.3 0Z M659.0 0 546.5 688H796.7L845.2 228H849.5L1094.6 688H1334.1L930.3 0Z "
                           "M2085.4 344Q2048.4 170 1926.2 79.0Q1804.1 -12 1615.4 -12Q1426.7 -12 1343.6 78.5Q1260.6 169 1297.8 344"
                           "Q1335.0 519 1456.5 609.5Q1578.0 700 1766.7 700Q1955.4 700 2038.9 609.0Q2122.4 518 2085.4 344Z"
                           "M1544.2 376 1530.5 312Q1515.0 239 1545.1 196.0Q1575.2 153 1650.5 153Q1725.7 153 1774.6 196.0"
                           "Q1823.5 239 1839.0 312L1852.6 376Q1868.1 449 1837.5 492.0Q1806.9 535 1731.6 535Q1656.4 535 1608.0 492.0"
                           "Q1559.7 449 1544.2 376Z";
    auto p = juce::Drawable::parseSVGPath (d);
    p.applyTransform (juce::AffineTransform::scale (1.0f, -1.0f));
    p.applyTransform (p.getTransformToScaleToFit (r, true, juce::Justification::centred));
    g.setColour (c);
    g.fillPath (p);
}

// ------------------------------------------------------------------------------------- aspecto general
LookAndFeel::LookAndFeel()
    : holdFonts (std::make_shared<juce::SharedResourcePointer<Fonts>>()),
      holdShadows (std::make_shared<juce::SharedResourcePointer<ShadowCache>>())
{
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, pill);
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
    setColour (juce::PopupMenu::headerTextColourId, dim);
    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, ink);
    setColour (juce::TooltipWindow::outlineColourId, line);
}
juce::Font LookAndFeel::getPopupMenuFont() { return font (F::man, 14.0f); }
void LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // tres puntos discretos en la esquina (en vez de las rayas de JUCE)
    g.setColour ((isMouseOver || isMouseDragging ? mute : faint).withAlpha (0.9f));
    const float s = (float) std::min (w, h), d = 1.6f;
    for (auto [x, y] : { std::pair<float, float> { 0.78f, 0.42f }, { 0.78f, 0.78f }, { 0.42f, 0.78f } })
        g.fillEllipse (s * x - d, s * y - d, d * 2, d * 2);
}
void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (panel);
    g.setColour (line); g.drawRect (0, 0, w, h, 1);
}
void LookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                     bool isTicked, bool, const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator) { g.setColour (line); g.fillRect (area.reduced (12, 0).withHeight (1).withY (area.getCentreY())); return; }
    auto r = area.toFloat().reduced (4, 1);
    if (isHighlighted && isActive) { g.setColour (pill); g.fillRoundedRectangle (r, 6.0f); }
    if (isTicked) led (g, { r.getX() + 12, r.getCentreY() }, 2.5f);
    g.setColour (isActive ? ink : faint);
    g.setFont (font (F::man, 14.0f));
    g.drawText (text, r.withTrimmedLeft (24), juce::Justification::centredLeft, true);
}
void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (panel);
    g.setColour (line); g.drawRect (0, 0, w, h, 1);
    juce::AttributedString s;
    s.append (text, font (F::man, 13.0f), ink);
    s.setWordWrap (juce::AttributedString::byWord);
    s.setJustification (juce::Justification::topLeft);
    juce::TextLayout tl; tl.createLayout (s, (float) w - 20.0f);
    tl.draw (g, { 10.0f, 8.0f, (float) w - 20.0f, (float) h - 16.0f });
}
juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s; s.append (text, font (F::man, 13.0f), ink); s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout tl; tl.createLayout (s, 280.0f);
    const int w = (int) std::ceil (std::min (280.0f, tl.getWidth())) + 20, h = (int) std::ceil (tl.getHeight()) + 16;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12, pos.y + 16, w, h).constrainedWithin (parent);
}

// ------------------------------------------------------------------------------------- mando
Knob::Knob (juce::RangedAudioParameter& p, juce::String l, bool b)
    : param (p), att (p, [this] (float v) { norm = param.convertTo0to1 (v); repaint(); if (onValue) onValue(); }), label (std::move (l)), big (b)
{
    // sin foco de teclado: la barra espaciadora, las flechas y los atajos siguen siendo de Ableton
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setTitle (big ? "Talkbox / Vocoder" : label);
    att.sendInitialUpdate();
}

juce::String Knob::valueText() const { return param.getText (norm, 16); }

void Knob::setNorm (float v, bool notifyHost)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    if (notifyHost) att.setValueAsPartOfGesture (param.convertFrom0to1 (v));
    else norm = v;
}

void Knob::paint (juce::Graphics& g)
{
    const float box = (float) boxFor (big);
    const juce::Point<float> c (getWidth() * 0.5f, box * 0.5f);
    const float r = big ? 75.0f : 48.0f, tr = r + (big ? 14.0f : 11.0f), sw = big ? 4.0f : 3.0f;
    const float a0 = juce::MathConstants<float>::pi * -0.75f, a1 = juce::MathConstants<float>::pi * 0.75f;
    const float ang = a0 + norm * (a1 - a0);
    // carril y valor
    juce::Path trackP; trackP.addCentredArc (c.x, c.y, tr, tr, 0, a0, a1, true);
    g.setColour (track); g.strokePath (trackP, PST (sw + 1.0f, PST::curved, PST::rounded));
    if (norm > 0.002f)
    {
        juce::Path v; v.addCentredArc (c.x, c.y, tr, tr, 0, a0, ang, true);
        g.setColour (big ? theme::led : ink);
        g.strokePath (v, PST (sw, PST::curved, PST::rounded));
    }
    // cuerpo: sombra proyectada, degradado radial con luz arriba, aro fino y cara interior
    juce::Path body; body.addEllipse (c.x - r, c.y - r, r * 2, r * 2);
    cachedShadow (g, body, juce::Colours::black.withAlpha (0.65f), big ? 9 : 6, { 0, big ? 10 : 7 });
    juce::ColourGradient grad (knobTop, c.x, c.y - r * 0.44f, knobBot, c.x, c.y + r * 1.06f, true);
    grad.addColour (0.55, knobMid);
    g.setGradientFill (grad); g.fillPath (body);
    g.setColour (juce::Colours::white.withAlpha (hasKeyboardFocus (false) ? 0.22f : 0.08f));
    g.drawEllipse (c.x - r + 0.5f, c.y - r + 0.5f, r * 2 - 1, r * 2 - 1, 1.0f);
    const float fr = r * 0.8f;
    g.setGradientFill (juce::ColourGradient (faceTop, c.x, c.y - fr, faceBot, c.x, c.y + fr, false));
    g.fillEllipse (c.x - fr, c.y - fr, fr * 2, fr * 2);
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.drawEllipse (c.x - fr, c.y - fr, fr * 2, fr * 2, 1.0f);
    // indicador
    const auto p1 = c.getPointOnCircumference (r * 0.78f, ang), p2 = c.getPointOnCircumference (r * 0.42f, ang);
    g.setColour (big ? juce::Colour (0xffeef3e2) : juce::Colour (0xffe9ece2));
    g.drawLine ({ p1, p2 }, big ? 3.5f : 2.8f);
    g.fillEllipse (p1.x - (big ? 1.75f : 1.4f), p1.y - (big ? 1.75f : 1.4f), big ? 3.5f : 2.8f, big ? 3.5f : 2.8f);
    g.fillEllipse (p2.x - (big ? 1.75f : 1.4f), p2.y - (big ? 1.75f : 1.4f), big ? 3.5f : 2.8f, big ? 3.5f : 2.8f);
    if (! big)
    {
        g.setColour (ink);
        g.setFont (font (F::soraBold, 20.0f, -0.01f));
        g.drawText (valueText(), juce::Rectangle<float> (0, box + 4, (float) getWidth(), 26), juce::Justification::centredTop, false);
        const bool hot = isMouseOverOrDragging() || hasKeyboardFocus (false);
        caps (g, label, { 0, box + 33, (float) getWidth(), 14 }, juce::Justification::centredTop, hot ? mute : dim);
    }
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    dragStart = norm; dragging = true;
    att.beginGesture();
}
void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    setNorm (dragStart - (float) e.getDistanceFromDragStartY() / 220.0f * fine, true);
}
void Knob::mouseUp (const juce::MouseEvent&) { if (dragging) { dragging = false; att.endGesture(); } }
void Knob::mouseDoubleClick (const juce::MouseEvent&)
{
    att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
}
void Knob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float d = (w.deltaY != 0 ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (d == 0) return;
    att.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm + (d > 0 ? 0.02f : -0.02f))));
}
bool Knob::keyPressed (const juce::KeyPress& k)
{
    float d = 0;
    if (k.isKeyCode (juce::KeyPress::upKey) || k.isKeyCode (juce::KeyPress::rightKey)) d = 1;
    if (k.isKeyCode (juce::KeyPress::downKey) || k.isKeyCode (juce::KeyPress::leftKey)) d = -1;
    if (d == 0) return false;
    att.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm + d * (k.getModifiers().isShiftDown() ? 0.1f : 0.01f))));
    return true;
}

// ------------------------------------------------------------------------------------- conmutador
Segmented::Segmented (juce::StringArray n, Style s) : names (std::move (n)), style (s)
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}
juce::Font Segmented::itemFont() const { return style == Style::key ? font (F::manX, 11.0f, 0.05f) : font (F::manX, 10.0f, 0.12f); }
int Segmented::idealWidth() const
{
    const auto f = itemFont();
    float w = 8.0f;   // relleno del hueco
    for (int i = 0; i < names.size(); ++i)
        w += textWidth (f, names[i]) + (style == Style::key ? 20.0f : 28.0f + 13.0f) + (i > 0 ? 2.0f : 0.0f);
    return (int) std::ceil (w);
}
juce::Rectangle<float> Segmented::itemBounds (int i) const
{
    const auto f = itemFont();
    float x = 4.0f;
    for (int j = 0; j < names.size(); ++j)
    {
        const float w = textWidth (f, names[j]) + (style == Style::key ? 20.0f : 28.0f + 13.0f);
        if (j == i) return { x, 4.0f, w, (float) getHeight() - 8.0f };
        x += w + 2.0f;
    }
    return {};
}
int Segmented::itemAt (juce::Point<float> p) const
{
    for (int i = 0; i < names.size(); ++i) if (itemBounds (i).expanded (1.0f, 4.0f).contains (p)) return i;
    return -1;
}
void Segmented::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float alpha = isEnabled() ? 1.0f : 0.45f;
    // hueco
    g.setColour (screen.withMultipliedAlpha (alpha)); g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    g.setColour (edge.withMultipliedAlpha (alpha)); g.drawRoundedRectangle (b.reduced (0.5f), b.getHeight() * 0.5f - 0.5f, 1.0f);
    const auto f = itemFont();
    for (int i = 0; i < names.size(); ++i)
    {
        const auto r = itemBounds (i);
        const bool on = i == selected;
        if (on)
        {
            juce::Path p; p.addRoundedRectangle (r, r.getHeight() * 0.5f);
            cachedShadow (g, p, juce::Colours::black.withAlpha (0.45f * alpha), 3, { 0, 2 });
            g.setColour (pill.withMultipliedAlpha (alpha)); g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha (0.06f * alpha));
            g.drawLine (r.getX() + r.getHeight() * 0.5f, r.getY() + 0.5f, r.getRight() - r.getHeight() * 0.5f, r.getY() + 0.5f, 1.0f);
        }
        auto tr = r;
        if (on && style == Style::normal)
        {
            led (g, { r.getX() + 14.0f + 2.5f, r.getCentreY() }, 2.5f, alpha);
            tr = r.withTrimmedLeft (13.0f);
        }
        const bool hot = isEnabled() && i == hover;
        g.setColour ((on || hot ? ink : dim).withMultipliedAlpha (alpha));
        g.setFont (f);
        g.drawText (names[i], tr, juce::Justification::centred, false);
    }
    if (hasKeyboardFocus (false) && isEnabled())
    {
        g.setColour (ink.withAlpha (0.5f));
        g.drawRoundedRectangle (b.reduced (1.0f), b.getHeight() * 0.5f - 1.0f, 1.5f);
    }
}
void Segmented::mouseMove (const juce::MouseEvent& e) { const int h = itemAt (e.position); if (h != hover) { hover = h; repaint(); } }
void Segmented::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    const int i = itemAt (e.position);
    if (i >= 0 && onPick) onPick (i);
}
bool Segmented::keyPressed (const juce::KeyPress& k)
{
    if (! isEnabled() || names.isEmpty()) return false;
    int d = 0;
    if (k.isKeyCode (juce::KeyPress::rightKey) || k.isKeyCode (juce::KeyPress::upKey)) d = 1;
    if (k.isKeyCode (juce::KeyPress::leftKey) || k.isKeyCode (juce::KeyPress::downKey)) d = -1;
    if (d == 0) return false;
    if (onPick) onPick (juce::jlimit (0, names.size() - 1, std::max (0, selected) + d));
    return true;
}

ChoiceSegmented::ChoiceSegmented (juce::RangedAudioParameter& p, juce::StringArray n, Style s)
    : Segmented (std::move (n), s), att (p, [this] (float v) { setSelected ((int) std::lround (v)); })
{
    onPick = [this] (int i) { att.setValueAsCompleteGesture ((float) i); };
    setTitle (p.getName (64));
    att.sendInitialUpdate();
}

// ------------------------------------------------------------------------------------- presets
PresetBar::PresetBar()
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle ("Preset");
}

// ------------------------------------------------------------------------------------- DETECT
DetectButton::DetectButton()
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle ("Detect key");
}
void DetectButton::setActive (bool a, float p)
{
    if (a) phase += 0.09f;
    if (a != active || (a && std::abs (p - progress) > 0.004f) || a) { active = a; progress = p; repaint(); }
}
int DetectButton::idealWidth() const
{
    return (int) std::ceil (textWidth (font (F::manX, 10.0f, 0.12f), "DETECT") + 28.0f + 13.0f + 8.0f);
}
void DetectButton::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (screen); g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    g.setColour (edge); g.drawRoundedRectangle (b.reduced (0.5f), b.getHeight() * 0.5f - 0.5f, 1.0f);
    const auto r = b.reduced (4.0f);
    const bool hot = isMouseOver();
    if (active)
    {
        juce::Path p; p.addRoundedRectangle (r, r.getHeight() * 0.5f);
        cachedShadow (g, p, juce::Colours::black.withAlpha (0.45f), 3, { 0, 2 });
        g.setColour (pill); g.fillPath (p);
        // progreso de la escucha: una línea fina lima bajo el texto
        g.setColour (theme::led.withAlpha (0.7f));
        g.fillRoundedRectangle (r.getX() + 14.0f, r.getBottom() - 6.0f, (r.getWidth() - 28.0f) * juce::jlimit (0.0f, 1.0f, progress), 1.5f, 0.75f);
    }
    const float a = active ? 0.35f + 0.65f * (0.5f + 0.5f * std::sin (phase)) : (hot ? 0.55f : 0.25f);
    led (g, { r.getX() + 16.5f, r.getCentreY() }, 2.5f, a);
    g.setColour (active || hot ? ink : dim);
    g.setFont (font (F::manX, 10.0f, 0.12f));
    g.drawText ("DETECT", r.withTrimmedLeft (13.0f), juce::Justification::centred, false);
}
int PresetBar::zoneAt (juce::Point<float> p) const
{
    if (p.x < 40) return 0;
    if (p.x > getWidth() - 40) return 2;
    return 1;
}
void PresetBar::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float rad = b.getHeight() * 0.5f;
    g.setColour (panel); g.fillRoundedRectangle (b, rad);
    g.setColour (line); g.drawRoundedRectangle (b.reduced (0.5f), rad - 0.5f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.drawLine (rad, 1.5f, b.getWidth() - rad, 1.5f, 1.0f);
    auto chevron = [&] (float cx, bool left, bool hot)
    {
        juce::Path p;
        const float cy = b.getCentreY();
        if (left) { p.startNewSubPath (cx + 1.5f, cy - 3.5f); p.lineTo (cx - 2.0f, cy); p.lineTo (cx + 1.5f, cy + 3.5f); }
        else      { p.startNewSubPath (cx - 1.5f, cy - 3.5f); p.lineTo (cx + 2.0f, cy); p.lineTo (cx - 1.5f, cy + 3.5f); }
        g.setColour (hot ? ink : mute);
        g.strokePath (p, PST (1.8f, PST::curved, PST::rounded));
    };
    chevron (20.0f, true, hover == 0);
    chevron (b.getWidth() - 20.0f, false, hover == 2);
    g.setColour (hover == 1 ? ink : ink.withAlpha (0.94f));
    g.setFont (font (F::soraSemi, 15.0f));
    g.drawText (name, b.reduced (40, 0), juce::Justification::centred, true);
}
void PresetBar::mouseMove (const juce::MouseEvent& e) { const int z = zoneAt (e.position); if (z != hover) { hover = z; repaint(); } }
void PresetBar::mouseDown (const juce::MouseEvent& e)
{
    const int z = zoneAt (e.position);
    if (z == 0 && onStep) onStep (-1);
    else if (z == 2 && onStep) onStep (1);
    else if (z == 1 && onMenu) onMenu();
}

// ------------------------------------------------------------------------------------- salida
OutputSlider::OutputSlider (juce::RangedAudioParameter& p)
    : param (p), att (p, [this] (float v) { norm = param.convertTo0to1 (v); repaint(); })
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    setTitle ("Output");
    att.sendInitialUpdate();
}
void OutputSlider::paint (juce::Graphics& g)
{
    const float cy = getHeight() * 0.5f;
    const juce::Rectangle<float> tr (7.0f, cy - 2.0f, kTrackW, 4.0f);
    g.setColour (juce::Colour (0xff060606)); g.fillRoundedRectangle (tr, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.04f)); g.drawLine (tr.getX() + 2, tr.getBottom() + 0.5f, tr.getRight() - 2, tr.getBottom() + 0.5f, 1.0f);
    g.setColour (faint); g.fillRoundedRectangle (tr.withWidth (kTrackW * norm), 2.0f);
    const float x = tr.getX() + kTrackW * norm;
    juce::Path thumb; thumb.addEllipse (x - 7.0f, cy - 7.0f, 14.0f, 14.0f);
    cachedShadow (g, thumb, juce::Colours::black.withAlpha (0.6f), 3, { 0, 2 });
    g.setColour (ink); g.fillPath (thumb);
    if (hasKeyboardFocus (false)) { g.setColour (ink.withAlpha (0.5f)); g.drawEllipse (x - 9.5f, cy - 9.5f, 19.0f, 19.0f, 1.2f); }
    g.setColour (mute);
    g.setFont (font (F::man, 12.0f));
    g.drawText (param.getText (norm, 16), juce::Rectangle<float> (tr.getRight() + 21.0f, 0, 70.0f, (float) getHeight()), juce::Justification::centredLeft, false);
}
void OutputSlider::setFromX (float x)
{
    att.setValueAsPartOfGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, (x - 7.0f) / kTrackW)));
}
void OutputSlider::mouseDown (const juce::MouseEvent& e) { att.beginGesture(); setFromX (e.position.x); }
void OutputSlider::mouseDrag (const juce::MouseEvent& e) { setFromX (e.position.x); }
void OutputSlider::mouseUp (const juce::MouseEvent&) { att.endGesture(); }
void OutputSlider::mouseDoubleClick (const juce::MouseEvent&) { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
bool OutputSlider::keyPressed (const juce::KeyPress& k)
{
    float d = 0;
    if (k.isKeyCode (juce::KeyPress::rightKey) || k.isKeyCode (juce::KeyPress::upKey)) d = 1;
    if (k.isKeyCode (juce::KeyPress::leftKey) || k.isKeyCode (juce::KeyPress::downKey)) d = -1;
    if (d == 0) return false;
    att.setValueAsCompleteGesture (juce::jlimit (-12.0f, 12.0f, param.convertFrom0to1 (norm) + d * 0.5f));
    return true;
}
} // namespace voxivo::ui
