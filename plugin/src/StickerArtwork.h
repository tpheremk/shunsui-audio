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

class StickerButton final : public juce::TextButton, private juce::Timer
{
public:
    using juce::TextButton::TextButton;
    ~StickerButton() override { shutdown(); }

    void shutdown()
    {
        stopping = true;
        stopTimer();
        onClick = nullptr;
    }

private:
    void buttonStateChanged() override
    {
        juce::TextButton::buttonStateChanged();
        if (! stopping) startTimerHz (60);
    }

    void clicked() override
    {
        if (! stopping)
        {
            clickTime = juce::Time::getMillisecondCounterHiRes();
            startTimerHz (60);
        }
    }

    void timerCallback() override
    {
        const auto target = isEnabled() && isOver() ? 1.0f : 0.0f;
        hover += (target - hover) * 0.26f;
        const auto progress = juce::jlimit (0.0f, 1.0f, static_cast<float> ((juce::Time::getMillisecondCounterHiRes() - clickTime) / 280.0));
        spring = std::sin (progress * juce::MathConstants<float>::twoPi) * (1.0f - progress);
        if (progress >= 1.0f && std::abs (target - hover) < 0.004f)
        {
            hover = target;
            stopTimer();
        }
        repaint();
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        juce::Graphics::ScopedSaveState save (g);
        const auto centre = getLocalBounds().toFloat().getCentre();
        const auto scale = 1.0f + 0.018f * hover + 0.074f * spring - (down ? 0.045f : 0.0f);
        g.addTransform (juce::AffineTransform::scale (scale, scale, centre.x, centre.y)
            .rotated (-0.018f * hover + 0.05f * spring, centre.x, centre.y).translated (0.0f, -0.8f * hover));
        juce::TextButton::paintButton (g, highlighted, down);
    }

    float hover = 0.0f, spring = 0.0f;
    double clickTime = -500.0;
    bool stopping = false;
};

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
