#include "StickerArtwork.h"
#include "AppPaths.h"
#include <BinaryData.h>

using namespace juce;

namespace stickers
{
namespace
{
const Palette day { Colour (0xff342344), Colour (0xff594571), Colour (0xff785d97), Colour (0xfffff5ff),
                    Colour (0xfff0e2f6), Colour (0xffe1cdeb), Colour (0xffb49add), Colour (0xffe5a5c5), Colour (0x4c584170) };
const Palette dark { Colour (0xfff7e9ff), Colour (0xffd5bfe9), Colour (0xffa589c1), Colour (0xff564268),
                     Colour (0xff312440), Colour (0xff48345b), Colour (0xff7553a7), Colour (0xff8a4c80), Colour (0x800e091a) };

void flowingInk (Graphics& g, Rectangle<float> area, float phase, float night)
{
    // Broad overlapping pools with contours that drift one exposure at a time.
    static constexpr struct Pool { float x, y, width, height, offset; } pools[] {
        { -0.02f, 0.43f, 0.44f, 0.37f, 0.2f }, { 0.89f, 0.21f, 0.42f, 0.42f, 1.8f },
        { 0.85f, 0.91f, 0.44f, 0.30f, 4.1f }, { 0.14f, 1.03f, 0.43f, 0.30f, 2.7f }
    };
    for (const auto& pool : pools)
    {
        const auto time = phase + pool.offset;
        const auto centre = area.getRelativePoint (pool.x + 0.10f * std::sin (time), pool.y + 0.13f * std::cos (time));
        const auto radiusX = area.getWidth() * (pool.width + 0.045f * std::sin (time * 2.0f));
        const auto radiusY = area.getHeight() * (pool.height + 0.05f * std::cos (time * 2.0f));
        Path outline;
        constexpr int points = 12;
        std::array<Point<float>, points> contour;
        for (int i = 0; i < points; ++i)
        {
            const auto angle = MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (points);
            const auto stretch = 1.0f + 0.21f * std::sin (angle * 3.0f + time) + 0.086f * std::cos (angle * 5.0f - time);
            contour[static_cast<std::size_t> (i)] = centre + Point<float> (std::cos (angle) * radiusX, std::sin (angle) * radiusY) * stretch;
        }
        outline.startNewSubPath ((contour.back() + contour.front()) * 0.5f);
        for (std::size_t i = 0; i < contour.size(); ++i)
            outline.quadraticTo (contour[i], (contour[i] + contour[(i + 1) % contour.size()]) * 0.5f);
        outline.closeSubPath();

        const auto ink = Colour (0x4ab38dcc).interpolatedWith (Colour (0x52735b9e), night);
        const auto edge = Colour (0x3c9973b0).interpolatedWith (Colour (0x416b5687), night);
        g.setGradientFill (ColourGradient (ink, centre, ink.withMultipliedAlpha (0.50f),
                                          centre + Point<float> (radiusX, radiusY), true));
        g.fillPath (outline);
        g.setColour (edge);
        g.strokePath (outline, PathStrokeType (2.5f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (edge.withMultipliedAlpha (0.35f));
        g.strokePath (outline, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded),
                      AffineTransform::translation (2.4f, -1.6f));
    }
}

File themeFile()
{
    return shunsui::appDirectory().getChildFile ("theme.txt");
}

void drawThemeIcon (Graphics& g, Rectangle<float> area, Colour ink, bool moon)
{
    const auto centre = area.getCentre();
    if (moon)
    {
        Path crescent;
        crescent.startNewSubPath (-2.0f, -8.4f);
        crescent.cubicTo (-10.0f, -6.9f, -11.2f, 4.2f, -4.6f, 8.3f);
        crescent.cubicTo (1.0f, 11.6f, 7.3f, 7.2f, 7.9f, 3.2f);
        crescent.cubicTo (2.6f, 5.4f, -5.3f, 0.1f, -2.0f, -8.4f);
        crescent.closeSubPath();
        crescent.applyTransform (AffineTransform::translation (centre.x + 0.5f, centre.y - 0.8f));
        g.setColour (ink);
        g.fillPath (crescent);
        return;
    }

    g.setColour (ink);
    g.fillEllipse (centre.x - 4.5f, centre.y - 4.0f, 9.0f, 8.0f);
    for (int ray = 0; ray < 8; ++ray)
    {
        const auto angle = static_cast<float> (ray) * MathConstants<float>::pi / 4.0f;
        const Point<float> direction { std::cos (angle), std::sin (angle) };
        g.drawLine (Line<float> (centre + direction * 7.0f, centre + direction * (ray % 2 == 0 ? 10.1f : 11.2f)), 1.65f);
    }
}

void drawSettingsIcon (Graphics& g, Rectangle<float> area, Colour ink)
{
    const auto centre = area.getCentre();
    Path cog;
    for (int i = 0; i < 32; ++i)
    {
        const auto angle = static_cast<float> (i) * MathConstants<float>::twoPi / 32.0f;
        const auto radius = (i % 4 == 0 || i % 4 == 3) ? 7.6f : 9.4f;
        const auto point = centre + Point<float> (std::cos (angle), std::sin (angle)) * radius;
        if (i == 0) cog.startNewSubPath (point);
        else cog.lineTo (point);
    }
    cog.closeSubPath();
    g.setColour (ink);
    g.strokePath (cog, PathStrokeType (1.55f, PathStrokeType::curved, PathStrokeType::rounded));
    g.drawEllipse (centre.x - 3.2f, centre.y - 3.0f, 6.4f, 6.0f, 1.55f);
}
}

Palette palette (float night)
{
    if (night <= 0.0f) return day;
    if (night >= 1.0f) return dark;
    const auto mix = [night] (Colour a, Colour b) { return a.interpolatedWith (b, night); };
    return { mix (day.ink, dark.ink), mix (day.muted, dark.muted), mix (day.line, dark.line),
             mix (day.edge, dark.edge), mix (day.paper, dark.paper), mix (day.tint, dark.tint),
             mix (day.accent, dark.accent), mix (day.pink, dark.pink), mix (day.shade, dark.shade) };
}

Artwork::Artwork()
    : regularFace (Typeface::createSystemTypefaceFor (ShunsuiArt::GaeguRegular_ttf, ShunsuiArt::GaeguRegular_ttfSize)),
      boldFace (Typeface::createSystemTypefaceFor (ShunsuiArt::GaeguBold_ttf, ShunsuiArt::GaeguBold_ttfSize)),
      cyrillicFace (Typeface::createSystemTypefaceFor (ShunsuiArt::Neucha_ttf, ShunsuiArt::Neucha_ttfSize))
{}

Font Artwork::font (float height, bool bold, bool cyrillic) const
{
    const auto& face = cyrillic ? cyrillicFace : (bold ? boldFace : regularFace);
    return face != nullptr ? Font (FontOptions (face).withHeight (height)) : Font (FontOptions (height));
}

const Image& Artwork::paper (bool night)
{
    if (! lightPaper.isValid())
        lightPaper = SoftwareImageType{}.convert (ImageFileFormat::loadFrom (ShunsuiArt::paper_png, ShunsuiArt::paper_pngSize)).rescaled (960, 960);
    if (! night || ! lightPaper.isValid())
        return lightPaper;

    if (! darkPaper.isValid())
    {
        darkPaper = Image (Image::RGB, lightPaper.getWidth(), lightPaper.getHeight(), false, SoftwareImageType{});
        const Image::BitmapData source (lightPaper, Image::BitmapData::readOnly);
        const Image::BitmapData dest (darkPaper, Image::BitmapData::writeOnly);
        for (int y = 0; y < dest.height; ++y)
            for (int x = 0; x < dest.width; ++x)
            {
                const auto pixel = source.getPixelColour (x, y);
                const auto pigment = jlimit (0.0f, 1.0f, (0.96f - pixel.getPerceivedBrightness()) * 2.55f);
                dest.setPixelColour (x, y, Colour (0xff21172f).interpolatedWith (Colour (0xff725384), pigment));
            }
    }
    return darkPaper;
}

Path cutout (Rectangle<float> area, float corner)
{
    const auto r = area.getHeight() * corner / area.getWidth();
    Path path;
    path.startNewSubPath (r, 0.07f);
    path.cubicTo (0.20f, 0.01f, 0.41f, 0.04f, 0.56f, 0.025f);
    path.cubicTo (0.72f, 0.02f, 0.89f, 0.09f, 1.0f - r, 0.055f);
    path.quadraticTo (0.995f, 0.04f, 0.994f, corner + 0.05f);
    path.cubicTo (1.0f, 0.44f, 0.986f, 0.59f, 0.993f, 1.0f - corner);
    path.quadraticTo (0.997f, 0.97f, 1.0f - r, 0.96f);
    path.cubicTo (0.76f, 0.97f, 0.62f, 0.93f, 0.48f, 0.973f);
    path.cubicTo (0.33f, 0.995f, 0.19f, 0.95f, r, 0.98f);
    path.quadraticTo (0.008f, 0.98f, 0.009f, 1.0f - corner);
    path.cubicTo (0.003f, 0.63f, 0.019f, 0.35f, 0.011f, corner + 0.04f);
    path.quadraticTo (0.011f, 0.075f, r, 0.07f);
    path.closeSubPath();
    path.applyTransform (AffineTransform::scale (area.getWidth(), area.getHeight()).translated (area.getX(), area.getY()));
    return path;
}

void sticker (Graphics& g, Rectangle<float> area, Colour fill, const Palette& colours, float edge)
{
    const auto path = cutout (area, 0.23f);
    g.setColour (colours.shade);
    g.fillPath (path, AffineTransform::translation (0.8f, 2.3f));
    g.setColour (colours.edge);
    g.strokePath (path, PathStrokeType (edge + 1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (fill);
    g.fillPath (path);
    g.setColour (colours.line.withAlpha (0.42f));
    g.strokePath (path, PathStrokeType (0.9f, PathStrokeType::curved, PathStrokeType::rounded));
}

void Artwork::drawBackground (Graphics& g, Rectangle<float> area, float night, float phase)
{
    const auto& colours = palette (night);
    g.fillAll (colours.paper);
    if (night < 1.0f) g.drawImage (paper (false), area);
    if (night > 0.0f)
    {
        Graphics::ScopedSaveState save (g);
        g.setOpacity (night);
        g.drawImage (paper (true), area);
    }
    flowingInk (g, area, phase, night);
    g.setColour (colours.line.withAlpha (0.70f));
    g.drawRoundedRectangle (area.reduced (6.6f), 12.5f, 1.2f);
    Path divider;
    divider.startNewSubPath (7.5f, 63.0f);
    divider.cubicTo (147.0f, 61.6f, 290.0f, 63.8f, 472.5f, 62.7f);
    g.strokePath (divider, PathStrokeType (1.25f, PathStrokeType::curved, PathStrokeType::rounded));
}

const Image& Artwork::cassette (bool night)
{
    if (! lightCassette.isValid())
    {
        const auto image = ImageFileFormat::loadFrom (ShunsuiArt::cassette_png, ShunsuiArt::cassette_pngSize);
        if (image.isValid())
            lightCassette = SoftwareImageType{}.convert (image).rescaled (356, roundToInt (356.0f * static_cast<float> (image.getHeight())
                                                                                              / static_cast<float> (image.getWidth())));
    }
    if (! night || ! lightCassette.isValid())
        return lightCassette;

    if (! darkCassette.isValid())
    {
        darkCassette = lightCassette.createCopy();
        const Image::BitmapData data (darkCassette, Image::BitmapData::readWrite);
        for (int y = 0; y < data.height; ++y)
            for (int x = 0; x < data.width; ++x)
            {
                const auto sample = data.getPixelColour (x, y);
                if (sample.getAlpha() == 0)
                    continue;
                const auto cream = jlimit (0.0f, 1.0f, (sample.getGreen() - 208.0f) / 37.0f);
                data.setPixelColour (x, y, sample.interpolatedWith (Colour (0xff604777).withAlpha (sample.getAlpha()), cream * 0.83f));
            }
    }
    return darkCassette;
}

void Artwork::drawCassette (Graphics& g, Rectangle<float> area, float night, float opacity)
{
    Graphics::ScopedSaveState save (g);
    if (night < 1.0f)
    {
        g.setOpacity (opacity);
        g.drawImage (cassette (false), area, RectanglePlacement::centred | RectanglePlacement::onlyReduceInSize);
    }
    if (night > 0.0f)
    {
        g.setOpacity (opacity * night);
        g.drawImage (cassette (true), area, RectanglePlacement::centred | RectanglePlacement::onlyReduceInSize);
    }
}

void waveform (Graphics& g, Rectangle<float> area, Colour ink, bool reverse, float phase)
{
    Path path;
    path.startNewSubPath (0.0f, 0.58f);
    const auto rise = 0.14f * std::sin (phase);
    const auto fall = 0.15f * std::cos (phase);
    path.cubicTo (0.14f, 0.59f, 0.17f, 0.23f + rise, 0.25f, 0.22f + rise);
    path.cubicTo (0.35f, 0.18f + rise, 0.36f, 0.93f - fall, 0.46f, 0.93f - fall);
    path.cubicTo (0.55f, 0.93f - fall, 0.57f, 0.09f - rise, 0.67f, 0.12f - rise);
    path.cubicTo (0.76f, 0.14f, 0.77f, 0.72f, 0.85f, 0.69f);
    path.cubicTo (0.90f, 0.68f, 0.90f, 0.49f, 0.99f, 0.51f);
    if (reverse)
        path.applyTransform (AffineTransform::scale (-1.0f, 1.0f).translated (1.0f, 0.0f));
    path.applyTransform (AffineTransform::scale (area.getWidth(), area.getHeight()).translated (area.getX(), area.getY()));
    g.setColour (ink);
    g.strokePath (path, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

bool savedNightMode() { return themeFile().loadFileAsString().trim() == "night"; }

void saveNightMode (bool night)
{
    const auto file = themeFile();
    if (file.getParentDirectory().createDirectory().wasOk())
        file.replaceWithText (night ? "night" : "day");
}

Font Look::getTextButtonFont (TextButton& button, int height)
{
    return artwork.font (jmin (23.0f, height * 0.68f), true, cyrillic || button.getComponentID() == "language-ru");
}

void Look::drawButtonBackground (Graphics& g, Button& button, const Colour& fill, bool hover, bool down)
{
    const auto& colours = palette (night);
    auto area = button.getLocalBounds().toFloat().reduced (3.0f, 3.4f);
    if (down) area.translate (0.0f, 1.0f);
    auto surface = fill;
    if ((hover || button.hasKeyboardFocus (false)) && button.isEnabled())
        surface = surface.interpolatedWith (colours.edge, 0.23f);
    sticker (g, area, surface, colours, 3.5f);
}

void Look::drawButtonText (Graphics& g, TextButton& button, bool, bool down)
{
    const auto area = button.getLocalBounds().toFloat().translated (0.0f, down ? 1.0f : 0.0f);
    const auto ink = palette (night).ink.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.55f);
    const auto icon = button.getComponentID();
    if (icon == "settings")
    {
        drawSettingsIcon (g, area, ink);
        return;
    }
    if (icon == "history")
    {
        const auto centre = area.getCentre();
        juce::Path outline;
        outline.addCentredArc (centre.x, centre.y, 8.0f, 8.0f, 0.0f, -0.75f, 4.77f, true);
        g.setColour (ink);
        g.strokePath (outline, juce::PathStrokeType (1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (centre.x - 8.0f, centre.y, centre.x - 10.1f, centre.y - 3.3f, 1.55f);
        g.drawLine (centre.x - 8.0f, centre.y, centre.x - 5.1f, centre.y - 3.0f, 1.55f);
        g.drawLine (centre.x, centre.y - 4.8f, centre.x, centre.y, 1.55f);
        g.drawLine (centre.x, centre.y, centre.x + 3.9f, centre.y + 2.4f, 1.55f);
        return;
    }
    if (icon == "sun" || icon == "moon")
    {
        drawThemeIcon (g, area, ink, icon == "moon");
        return;
    }

    g.setColour (ink);
    if (icon == "history-note")
    {
        const auto x = area.getRight() - 15.0f;
        const auto y = area.getCentreY();
        Path arrow;
        arrow.startNewSubPath (x - 4.0f, y - 2.0f);
        arrow.lineTo (x, y + 2.0f);
        arrow.lineTo (x + 4.0f, y - 2.0f);
        g.strokePath (arrow, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setFont (artwork.font (18.0f, true, cyrillic));
        g.drawFittedText (button.getButtonText(), area.toNearestInt().withTrimmedLeft (10).withTrimmedRight (26),
                          Justification::centredLeft, 1, 0.82f);
        return;
    }

    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.drawFittedText (button.getButtonText(), area.toNearestInt().reduced (7, 0), Justification::centred, 1, 0.92f);
}

void Look::drawTextEditorOutline (Graphics& g, int width, int height, TextEditor& editor)
{
    const auto& colours = palette (night);
    g.setColour (colours.line.withAlpha (editor.hasKeyboardFocus (true) ? 0.90f : 0.40f));
    const Rectangle<float> area { 2.5f, 2.5f, static_cast<float> (width) - 5.0f, static_cast<float> (height) - 5.0f };
    g.strokePath (cutout (area, 0.18f), PathStrokeType (1.25f, PathStrokeType::curved, PathStrokeType::rounded));
}
}
