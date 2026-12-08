#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stickers
{
struct Palette
{
    juce::Colour ink, muted, line, edge, paper, tint, accent, pink, shade;
};

Palette palette (float night);

class Artwork final
{
public:
    Artwork();
    juce::Font font (float height, bool bold = false, bool cyrillic = false) const;
    void drawBackground (juce::Graphics&, juce::Rectangle<float>, float night, float phase);
    void drawCassette (juce::Graphics&, juce::Rectangle<float>, float night, float opacity);

private:
    const juce::Typeface::Ptr regularFace, boldFace, cyrillicFace;
    juce::Image lightPaper, darkPaper, lightCassette, darkCassette;
    const juce::Image& paper (bool night);
    const juce::Image& cassette (bool night);
};

juce::Path cutout (juce::Rectangle<float> area, float corner = 0.12f);
void sticker (juce::Graphics&, juce::Rectangle<float>, juce::Colour fill, const Palette&, float edge = 2.5f);
void waveform (juce::Graphics&, juce::Rectangle<float>, juce::Colour, bool reverse, float phase);
bool savedNightMode();
void saveNightMode (bool night);

class Look final : public juce::LookAndFeel_V4
{
public:
    explicit Look (Artwork& art) : artwork (art) {}
    float night = 0.0f;
    bool cyrillic = false;
    juce::Font getTextButtonFont (juce::TextButton&, int height) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool hover, bool down) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;

private:
    Artwork& artwork;
};
}
