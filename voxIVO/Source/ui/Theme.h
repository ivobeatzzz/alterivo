// voxIVO — colores de ivobeatz.com (diciembre 2026): negro y blanco minimalista. El lima sólo en los LEDs,
// el arco del mando grande, la curva de la pantalla y lo que está vivo.
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace voxivo::theme
{
inline const juce::Colour bg       { 0xff0a0a0a };
inline const juce::Colour bgTop    { 0xff121212 };
inline const juce::Colour panel    { 0xff161616 };
inline const juce::Colour screen   { 0xff0d0d0d };
inline const juce::Colour line     { 0xff2a2a27 };
inline const juce::Colour edge     { 0xff222220 };
inline const juce::Colour ink      { 0xfff4f4f0 };
inline const juce::Colour mute     { 0xffa3a39c };
inline const juce::Colour dim      { 0xff8c8c86 };
inline const juce::Colour faint    { 0xff5f5f5b };
inline const juce::Colour led      { 0xffb9d86c };
inline const juce::Colour pill     { 0xff232321 };
inline const juce::Colour track    { 0xff1d1d1b };
inline const juce::Colour knobTop  { 0xff3d3d3b };
inline const juce::Colour knobMid  { 0xff222221 };
inline const juce::Colour knobBot  { 0xff141414 };
inline const juce::Colour faceTop  { 0xff2c2c2a };
inline const juce::Colour faceBot  { 0xff181817 };

inline constexpr int kW = 900, kH = 690;   // tamaño base de la ventana (escalable)
} // namespace voxivo::theme
