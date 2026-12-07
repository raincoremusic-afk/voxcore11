#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    // Restrained cold-metal palette: one clear cyan identity with steel-blue support tones.
    const juce::Colour accent       (0xff58e4eb);
    const juce::Colour lowCutAccent (0xff78aab7);
    const juce::Colour accentDim    (0xff17616b);
    const juce::Colour textMain     (0xffe2e9ed);
    const juce::Colour textSoft     (0xffb3c1c9);
    const juce::Colour textMuted    (0xff81939e);
    const juce::Colour textOnDeck   (0xffc5d0d6);
    const juce::Colour textDeckSoft (0xff7c8b95);
    const juce::Colour inputTrace   (0xff54b9d5);
    const juce::Colour outputTrace  (0xff65f1e5);
    // Suppressor reduction uses a cool violet trace, clearly separated from IN/OUT cyan.
    const juce::Colour reductionTrace (0xffb58cff);
    const juce::Colour suppressorAccent (0xffa98aff);
    const juce::Colour compressorAccent (0xff79a7b6);
    const juce::Colour eqAccent (0xff8caeb8);
    const juce::Colour saturationAccent (0xff6baeb4);
    const juce::Colour deEsserAccent (0xff7ea8ba);
    const juce::Colour shBandAccent (0xff59c4cf);
    const juce::Colour sBandAccent (0xff9bb0ba);
    const juce::Colour transientAccent (0xff65b8c2);

    juce::Colour coreHeatColour (float amount) noexcept
    {
        const float p = juce::jlimit (0.0f, 1.0f, amount);
        const juce::Colour cold (0xff24343b), ember (0xff741d18), redOrange (0xffc9441d);
        const juce::Colour orange (0xffff7928), amber (0xffffc34f), whiteHot (0xfffff1d8);
        if (p < 0.25f) return cold.interpolatedWith (ember, p / 0.25f);
        if (p < 0.50f) return ember.interpolatedWith (redOrange, (p - 0.25f) / 0.25f);
        if (p < 0.75f) return redOrange.interpolatedWith (orange, (p - 0.50f) / 0.25f);
        if (p < 0.92f) return orange.interpolatedWith (amber, (p - 0.75f) / 0.17f);
        return amber.interpolatedWith (whiteHot, (p - 0.92f) / 0.08f);
    }

    // Layered graphite chassis treatment: soft depth, thin machined edge and a restrained top reflection.
    void drawBrushedMetalPlate (juce::Graphics& g,
                                juce::Rectangle<float> area,
                                juce::Colour top,
                                juce::Colour bottom,
                                float radius,
                                bool drawScrews = false)
    {
        if (area.isEmpty())
            return;

        g.setColour (juce::Colour (0xff02050a).withAlpha (0.78f));
        g.fillRoundedRectangle (area.translated (0.0f, 3.0f), radius + 1.0f);

        juce::ColourGradient body (top, area.getX(), area.getY(),
                                   bottom, area.getRight(), area.getBottom(), false);
        g.setGradientFill (body);
        g.fillRoundedRectangle (area, radius);

        const auto inner = area.reduced (1.0f);
        g.setColour (juce::Colour (0xffe6f4ff).withAlpha (0.18f));
        g.drawRoundedRectangle (inner, radius, 0.9f);
        g.setColour (juce::Colour (0xff020711).withAlpha (0.64f));
        g.drawRoundedRectangle (area.reduced (3.0f), juce::jmax (1.0f, radius - 3.0f), 1.0f);

        // A narrow upper reflection gives the plate a glass-coated, machined edge.
        juce::ColourGradient reflection (juce::Colours::white.withAlpha (0.13f),
                                         area.getX() + radius, area.getY() + 1.0f,
                                         juce::Colours::white.withAlpha (0.0f),
                                         area.getX() + radius, area.getY() + 16.0f, false);
        g.setGradientFill (reflection);
        g.fillRoundedRectangle (area.reduced (2.0f), radius - 1.0f);

        // Fine horizontal grain, clipped to the panel and kept deliberately low contrast.
        g.saveState();
        g.reduceClipRegion (area.reduced (10.0f).toNearestInt());
        for (int lineY = juce::roundToInt (area.getY()) + 5;
             lineY < juce::roundToInt (area.getBottom()) - 3; lineY += 4)
        {
            const float alpha = ((lineY / 4) % 2 == 0) ? 0.025f : 0.012f;
            g.setColour (juce::Colour (0xffb8c7d0).withAlpha (alpha));
            g.drawHorizontalLine (lineY, area.getX() + 5.0f, area.getRight() - 5.0f);
        }
        g.restoreState();

        if (drawScrews)
        {
            const float inset = 11.0f;
            const juce::Point<float> points[] = {
                { area.getX() + inset, area.getY() + inset },
                { area.getRight() - inset, area.getY() + inset },
                { area.getX() + inset, area.getBottom() - inset },
                { area.getRight() - inset, area.getBottom() - inset }
            };
            for (const auto& point : points)
            {
                const juce::Rectangle<float> screw (point.x - 3.2f, point.y - 3.2f, 6.4f, 6.4f);
                juce::ColourGradient screwFace (juce::Colour (0xff8fa2b2),
                                                point.x - 2.0f, point.y - 2.5f,
                                                juce::Colour (0xff263644),
                                                point.x + 2.0f, point.y + 2.5f, false);
                g.setColour (juce::Colour (0xff02050a));
                g.fillEllipse (screw.expanded (1.0f));
                g.setGradientFill (screwFace);
                g.fillEllipse (screw);
                g.setColour (juce::Colour (0xff14212c));
                g.drawLine (point.x - 1.6f, point.y + 1.3f,
                            point.x + 1.6f, point.y - 1.3f, 0.75f);
            }
        }
    }

    void drawControlDeck (juce::Graphics& g,
                          juce::Rectangle<float> area,
                          juce::Colour accentColour,
                          float radius = 13.0f)
    {
        if (area.isEmpty())
            return;

        g.setColour (juce::Colour (0xff01040a).withAlpha (0.82f));
        g.fillRoundedRectangle (area.translated (0.0f, 3.0f), radius + 1.0f);

        juce::ColourGradient deck (juce::Colour (0xff08111a), area.getX(), area.getY(),
                                   juce::Colour (0xff010307), area.getRight(), area.getBottom(), false);
        g.setGradientFill (deck);
        g.fillRoundedRectangle (area, radius);

        g.setColour (juce::Colour (0xff73899a).withAlpha (0.28f));
        g.drawRoundedRectangle (area.reduced (0.6f), radius, 1.0f);
        g.setColour (juce::Colour (0xff02070d).withAlpha (0.88f));
        g.drawRoundedRectangle (area.reduced (2.3f), radius - 2.0f, 1.0f);

        // Accent light is reflected into the top bevel, not painted as a full neon border.
        juce::Path accentLip;
        accentLip.addRoundedRectangle (area.getX() + 14.0f, area.getY() + 3.0f,
                                       area.getWidth() - 28.0f, 2.2f, 1.1f);
        g.setColour (accentColour.withAlpha (0.20f));
        g.strokePath (accentLip, juce::PathStrokeType (5.0f));
        g.setColour (accentColour.withAlpha (0.84f));
        g.fillRoundedRectangle (area.getX() + 16.0f, area.getY() + 3.0f,
                                area.getWidth() - 32.0f, 1.2f, 0.6f);

        // Subtle perforation detail, borrowed from hardware panels but kept very quiet.
        for (int row = 0; row < 2; ++row)
            for (int column = 0; column < 5; ++column)
            {
                const float dotX = area.getRight() - 22.0f - static_cast<float> (column) * 5.2f;
                const float dotY = area.getBottom() - 17.0f - static_cast<float> (row) * 5.2f;
                g.setColour (juce::Colour (0xff344657).withAlpha (0.25f));
                g.fillEllipse (dotX, dotY, 1.8f, 1.8f);
            }
    }

    void strokeNeonPath (juce::Graphics& g,
                         const juce::Path& path,
                         juce::Colour colour,
                         float width)
    {
        g.setColour (colour.withAlpha (0.10f));
        g.strokePath (path, juce::PathStrokeType (width * 4.0f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour.withAlpha (0.24f));
        g.strokePath (path, juce::PathStrokeType (width * 2.0f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (width,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawKnobArc (juce::Graphics& g,
                      juce::Point<float> centre,
                      float radius,
                      float startAngle,
                      float endAngle,
                      juce::Colour colour,
                      float thickness)
    {
        const float span = endAngle - startAngle;
        if (std::abs (span) < 0.0001f || radius <= 0.0f)
            return;

        const int steps = juce::jlimit (4, 240,
            static_cast<int> (std::ceil (std::abs (span) * radius / 3.5f)));
        juce::Path arc;
        for (int i = 0; i <= steps; ++i)
        {
            const float proportion = static_cast<float> (i) / static_cast<float> (steps);
            const float angle = startAngle + span * proportion;
            const juce::Point<float> point (centre.x + std::cos (angle) * radius,
                                            centre.y + std::sin (angle) * radius);
            if (i == 0)
                arc.startNewSubPath (point);
            else
                arc.lineTo (point);
        }

        g.setColour (colour);
        g.strokePath (arc, juce::PathStrokeType (thickness,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawMetalKnobFace (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float radius = bounds.getWidth() * 0.5f;

        // Single machined body: deep shadow, satin steel rim and matte graphite cap.
        g.setColour (juce::Colour (0xff000205).withAlpha (0.92f));
        g.fillEllipse (bounds.expanded (1.5f).translated (0.0f, 3.0f));

        juce::ColourGradient outer (juce::Colour (0xff8b9aa3),
                                    cx - radius * 0.55f, cy - radius * 0.78f,
                                    juce::Colour (0xff1a252d),
                                    cx + radius * 0.58f, cy + radius * 0.78f, false);
        g.setGradientFill (outer);
        g.fillEllipse (bounds);
        g.setColour (juce::Colour (0xffdce6eb).withAlpha (0.25f));
        g.drawEllipse (bounds.reduced (0.7f), 0.9f);

        const auto bezel = bounds.reduced (3.4f);
        juce::ColourGradient bezelGradient (juce::Colour (0xff263640),
                                            bezel.getX(), bezel.getY(),
                                            juce::Colour (0xff070d13),
                                            bezel.getRight(), bezel.getBottom(), false);
        g.setGradientFill (bezelGradient);
        g.fillEllipse (bezel);
        g.setColour (juce::Colour (0xff9aabb4).withAlpha (0.36f));
        g.drawEllipse (bezel, 0.9f);

        const auto face = bounds.reduced (8.2f);
        juce::ColourGradient faceGradient (juce::Colour (0xff344550),
                                           cx - radius * 0.48f, cy - radius * 0.62f,
                                           juce::Colour (0xff091118),
                                           cx + radius * 0.45f, cy + radius * 0.68f, false);
        g.setGradientFill (faceGradient);
        g.fillEllipse (face);

        // A restrained satin reflection adds curvature without a bright stripe.
        juce::ColourGradient reflection (juce::Colour (0xffd5e0e5).withAlpha (0.13f),
                                         cx - radius * 0.20f, cy - radius * 0.28f,
                                         juce::Colour (0xffd5e0e5).withAlpha (0.0f),
                                         cx - radius * 0.20f, cy + radius * 0.18f, true);
        g.setGradientFill (reflection);
        g.fillEllipse (face.reduced (1.0f));
        g.setColour (juce::Colour (0xffc3d0d6).withAlpha (0.18f));
        g.drawEllipse (face.reduced (1.0f), 0.75f);

        // Fine inner groove creates a tactile step around the centre cap.
        g.setColour (juce::Colour (0xff02070b).withAlpha (0.78f));
        g.drawEllipse (face.reduced (5.0f), 0.9f);
    }

    // Neon edge treatment used sparingly on the main control cards.
    void drawNeonFrame (juce::Graphics& g, juce::Rectangle<float> area,
                        juce::Colour colour, float intensity = 1.0f)
    {
        juce::Path frame;
        frame.addRoundedRectangle (area.reduced (1.0f), 12.0f);
        strokeNeonPath (g, frame, colour.withAlpha (0.72f * intensity), 0.9f);
    }

    // Cold neon schematic of a vacuum tube. The selected mode receives a brighter halo.
    void drawTubeIllustration (juce::Graphics& g, juce::Rectangle<float> area,
                               juce::Colour glowColour, bool selected)
    {
        // Clip the complete drawing to its clickable tile so glow never escapes the frame.
        g.saveState();
        g.reduceClipRegion (area.reduced (10.0f).toNearestInt());
        const float cx = area.getCentreX();
        const float cy = area.getCentreY() - 3.0f;
        const float scale = juce::jlimit (0.30f, 0.42f, (area.getHeight() - 34.0f) / 224.0f);
        g.addTransform (juce::AffineTransform (scale, 0.0f, cx * (1.0f - scale),
                                                0.0f, scale, cy * (1.0f - scale)));
        const float intensity = selected ? 1.0f : 0.40f;

        juce::ColourGradient halo (glowColour.withAlpha (selected ? 0.22f : 0.075f),
                                   cx, cy - 25.0f, glowColour.withAlpha (0.0f),
                                   cx, cy + 112.0f, true);
        g.setGradientFill (halo);
        g.fillEllipse (cx - 132.0f, cy - 134.0f, 264.0f, 264.0f);

        juce::Path envelope;
        envelope.startNewSubPath (cx - 25.0f, cy + 75.0f);
        envelope.lineTo (cx - 25.0f, cy + 48.0f);
        envelope.cubicTo (cx - 43.0f, cy + 18.0f, cx - 56.0f, cy - 16.0f, cx - 53.0f, cy - 54.0f);
        envelope.cubicTo (cx - 50.0f, cy - 96.0f, cx - 28.0f, cy - 116.0f, cx, cy - 116.0f);
        envelope.cubicTo (cx + 28.0f, cy - 116.0f, cx + 50.0f, cy - 96.0f, cx + 53.0f, cy - 54.0f);
        envelope.cubicTo (cx + 56.0f, cy - 16.0f, cx + 43.0f, cy + 18.0f, cx + 25.0f, cy + 48.0f);
        envelope.lineTo (cx + 25.0f, cy + 75.0f);
        envelope.closeSubPath();

        juce::ColourGradient glass (juce::Colour (0xff5fc8dd).withAlpha (selected ? 0.13f : 0.045f),
                                    cx - 25.0f, cy - 92.0f,
                                    juce::Colour (0xff07131d).withAlpha (0.96f),
                                    cx + 24.0f, cy + 78.0f, false);
        g.setGradientFill (glass);
        g.fillPath (envelope);
        g.setColour (glowColour.withAlpha (0.50f + 0.42f * intensity));
        g.strokePath (envelope, juce::PathStrokeType (selected ? 2.4f : 1.55f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Schematic plates, grid and filament.
        g.setColour (juce::Colour (0xff8ca6b7).withAlpha (0.60f));
        g.drawLine (cx - 17.0f, cy - 42.0f, cx - 17.0f, cy + 34.0f, 2.0f);
        g.drawLine (cx + 17.0f, cy - 42.0f, cx + 17.0f, cy + 34.0f, 2.0f);
        for (int i = 0; i < 5; ++i)
        {
            const float y = cy - 35.0f + static_cast<float> (i) * 17.0f;
            g.setColour (glowColour.withAlpha (0.45f + 0.35f * intensity));
            g.drawLine (cx - 12.0f, y, cx + 12.0f, y, 1.25f);
        }
        juce::Path filament;
        filament.startNewSubPath (cx, cy - 29.0f);
        filament.lineTo (cx - 7.0f, cy - 14.0f);
        filament.lineTo (cx + 7.0f, cy + 1.0f);
        filament.lineTo (cx - 7.0f, cy + 16.0f);
        filament.lineTo (cx, cy + 31.0f);
        strokeNeonPath (g, filament, glowColour.withAlpha (0.95f), selected ? 2.0f : 1.4f);

        juce::ColourGradient base (juce::Colour (0xff536879), cx - 25.0f, cy + 69.0f,
                                   juce::Colour (0xff101b26), cx + 25.0f, cy + 102.0f, false);
        g.setGradientFill (base);
        g.fillRoundedRectangle (cx - 30.0f, cy + 68.0f, 60.0f, 28.0f, 5.0f);
        g.setColour (glowColour.withAlpha (0.72f));
        g.drawRoundedRectangle (cx - 30.0f, cy + 68.0f, 60.0f, 28.0f, 5.0f, 1.0f);
        for (int pin = -1; pin <= 1; ++pin)
            g.drawLine (cx + static_cast<float> (pin) * 15.0f, cy + 95.0f,
                        cx + static_cast<float> (pin) * 15.0f, cy + 108.0f, 2.0f);
        g.restoreState();
    }

    // Cold neon schematic of a compact tape cassette.
    void drawCassetteIllustration (juce::Graphics& g, juce::Rectangle<float> area,
                                   juce::Colour glowColour, bool selected)
    {
        // The cassette glow is intentionally contained inside the same tile bounds.
        g.saveState();
        g.reduceClipRegion (area.toNearestInt());
        const float cx = area.getCentreX();
        const float cy = area.getCentreY() + 2.0f;
        const float scale = juce::jmin (0.38f, juce::jmin ((area.getWidth() - 12.0f) / 264.0f,
                                                           (area.getHeight() - 18.0f) / 164.0f));
        g.addTransform (juce::AffineTransform (scale, 0.0f, cx * (1.0f - scale),
                                                0.0f, scale, cy * (1.0f - scale)));
        const float intensity = selected ? 1.0f : 0.42f;
        juce::ColourGradient halo (glowColour.withAlpha (selected ? 0.20f : 0.07f), cx, cy,
                                   glowColour.withAlpha (0.0f), cx, cy + 118.0f, true);
        g.setGradientFill (halo);
        g.fillEllipse (cx - 156.0f, cy - 120.0f, 312.0f, 240.0f);

        const juce::Rectangle<float> body (cx - 132.0f, cy - 82.0f, 264.0f, 164.0f);
        juce::ColourGradient shell (juce::Colour (0xff263744), body.getX(), body.getY(),
                                    juce::Colour (0xff050b12), body.getRight(), body.getBottom(), false);
        g.setGradientFill (shell);
        g.fillRoundedRectangle (body, 13.0f);
        g.setColour (glowColour.withAlpha (0.40f + 0.45f * intensity));
        g.drawRoundedRectangle (body.reduced (0.8f), 12.0f, selected ? 2.0f : 1.1f);
        g.setColour (juce::Colour (0xff647d90).withAlpha (0.42f));
        g.drawRoundedRectangle (body.reduced (6.0f), 9.0f, 1.0f);

        const juce::Rectangle<float> window (cx - 91.0f, cy - 47.0f, 182.0f, 76.0f);
        g.setColour (juce::Colour (0xff02070d));
        g.fillRoundedRectangle (window, 7.0f);
        g.setColour (glowColour.withAlpha (0.50f + 0.35f * intensity));
        g.drawRoundedRectangle (window, 7.0f, 1.2f);

        for (float reelX : { cx - 48.0f, cx + 48.0f })
        {
            g.setColour (juce::Colour (0xff01050a));
            g.fillEllipse (reelX - 29.0f, cy - 40.0f, 58.0f, 58.0f);
            g.setColour (juce::Colour (0xff263a49));
            g.fillEllipse (reelX - 22.0f, cy - 33.0f, 44.0f, 44.0f);
            g.setColour (glowColour.withAlpha (0.42f + 0.48f * intensity));
            g.drawEllipse (reelX - 22.0f, cy - 33.0f, 44.0f, 44.0f, 1.3f);
            g.setColour (juce::Colour (0xff07111a));
            g.fillEllipse (reelX - 9.0f, cy - 20.0f, 18.0f, 18.0f);
            for (int spoke = 0; spoke < 6; ++spoke)
            {
                const float a = juce::MathConstants<float>::twoPi * static_cast<float> (spoke) / 6.0f;
                g.drawLine (reelX + std::cos (a) * 10.0f, cy - 11.0f + std::sin (a) * 10.0f,
                            reelX + std::cos (a) * 18.0f, cy - 11.0f + std::sin (a) * 18.0f, 1.2f);
            }
        }

        g.setColour (glowColour.withAlpha (0.66f + 0.25f * intensity));
        g.drawLine (cx - 74.0f, cy + 38.0f, cx + 74.0f, cy + 38.0f, 1.4f);
        g.drawRoundedRectangle (cx - 54.0f, cy + 45.0f, 108.0f, 18.0f, 4.0f, 1.1f);
        g.setColour (juce::Colour (0xff8da4b4).withAlpha (0.55f));
        g.drawLine (cx - 36.0f, cy + 53.0f, cx + 36.0f, cy + 53.0f, 1.0f);

        for (const auto& screw : { juce::Point<float> (cx - 112.0f, cy - 62.0f),
                                   juce::Point<float> (cx + 112.0f, cy - 62.0f),
                                   juce::Point<float> (cx - 112.0f, cy + 62.0f),
                                   juce::Point<float> (cx + 112.0f, cy + 62.0f) })
        {
            g.setColour (juce::Colour (0xff536b7d));
            g.fillEllipse (screw.x - 3.0f, screw.y - 3.0f, 6.0f, 6.0f);
            g.setColour (juce::Colour (0xff0a131c));
            g.drawLine (screw.x - 1.4f, screw.y + 1.2f, screw.x + 1.4f, screw.y - 1.2f, 0.8f);
        }
        g.restoreState();
    }

}


// ============================================================
// SPECTRUM DISPLAY — CLEAN INPUT / OUTPUT COMPARISON
// ============================================================

SpectrumDisplay::SpectrumDisplay (VOX_COREAudioProcessor& source)
    : processor (source), analyzer (source.getSpectrumAnalyzer())
{
    auto& parameters = processor.getParameters();
    eqLowFrequency = parameters.getRawParameterValue ("eqLowFrequency");
    eqLowGain = parameters.getRawParameterValue ("eqLowGain");
    eqMidFrequency = parameters.getRawParameterValue ("eqMidFrequency");
    eqMidGain = parameters.getRawParameterValue ("eqMidGain");
    eqMidQ = parameters.getRawParameterValue ("eqMidQ");
    eqHighFrequency = parameters.getRawParameterValue ("eqHighFrequency");
    eqHighGain = parameters.getRawParameterValue ("eqHighGain");
    deEsserShFrequency = parameters.getRawParameterValue ("deEsserShFrequency");
    deEsserShThreshold = parameters.getRawParameterValue ("deEsserShThreshold");
    deEsserSFrequency = parameters.getRawParameterValue ("deEsserSFrequency");
    deEsserSThreshold = parameters.getRawParameterValue ("deEsserSThreshold");
    lowCutFrequency = parameters.getRawParameterValue ("lowCutFrequency");
    lowCutSlope = parameters.getRawParameterValue ("lowCutSlope");
    lowCutEnabled = parameters.getRawParameterValue ("lowCutEnabled");

    windowValues.resize (fftSize);
    inputDb.assign (numBins, floorDb);
    outputDb.assign (numBins, floorDb);

    windowSum = 0.0f;

    for (int i = 0; i < fftSize; ++i)
    {
        const float phase = juce::MathConstants<float>::twoPi
                          * static_cast<float> (i)
                          / static_cast<float> (fftSize);
        const float value = 0.5f - 0.5f * std::cos (phase);
        windowValues[static_cast<size_t> (i)] = value;
        windowSum += value;
    }

    startTimerHz (30);
}

SpectrumDisplay::~SpectrumDisplay()
{
    stopTimer();
}

juce::Rectangle<float> SpectrumDisplay::getPlotBounds() const
{
    return { 58.0f, 48.0f,
             static_cast<float> (getWidth()) - 78.0f,
             static_cast<float> (getHeight()) - 88.0f };
}

void SpectrumDisplay::timerCallback()
{
    const int count = analyzer.readSamples (incomingSamples.data(), fifoReadBlock);
    if (count <= 0)
        return;

    for (int i = 0; i < count; ++i)
    {
        const auto& sample = incomingSamples[static_cast<size_t> (i)];
        inputRing[static_cast<size_t> (ringWritePosition)] = sample.input;
        outputRing[static_cast<size_t> (ringWritePosition)] = sample.output;
        ringWritePosition = (ringWritePosition + 1) % fftSize;
        samplesInBuffer = juce::jmin (fftSize, samplesInBuffer + 1);
    }

    if (samplesInBuffer >= fftSize)
    {
        calculateSpectrum();
        repaint();
    }
}

void SpectrumDisplay::calculateSpectrum()
{
    inputFftData.fill (0.0f);
    outputFftData.fill (0.0f);

    for (int i = 0; i < fftSize; ++i)
    {
        const int position = (ringWritePosition + i) % fftSize;
        const float window = windowValues[static_cast<size_t> (i)];
        inputFftData[static_cast<size_t> (i)] = inputRing[static_cast<size_t> (position)] * window;
        outputFftData[static_cast<size_t> (i)] = outputRing[static_cast<size_t> (position)] * window;
    }

    fft.performFrequencyOnlyForwardTransform (inputFftData.data(), true);
    fft.performFrequencyOnlyForwardTransform (outputFftData.data(), true);

    const float normalization = windowSum > 0.0f ? 2.0f / windowSum : 1.0f;

    for (int bin = 0; bin < numBins; ++bin)
    {
        const float inMagnitude = inputFftData[static_cast<size_t> (bin)] * normalization;
        const float outMagnitude = outputFftData[static_cast<size_t> (bin)] * normalization;

        const float newInputDb = juce::Decibels::gainToDecibels (
            juce::jmax (inMagnitude, 1.0e-9f), floorDb);
        const float newOutputDb = juce::Decibels::gainToDecibels (
            juce::jmax (outMagnitude, 1.0e-9f), floorDb);

        const size_t index = static_cast<size_t> (bin);
        const float inputSpeed = newInputDb > inputDb[index] ? 0.52f : 0.16f;
        const float outputSpeed = newOutputDb > outputDb[index] ? 0.52f : 0.16f;

        inputDb[index] += inputSpeed * (newInputDb - inputDb[index]);
        outputDb[index] += outputSpeed * (newOutputDb - outputDb[index]);
    }
}

juce::Path SpectrumDisplay::createSpectrumPath (
    const std::vector<float>& spectrum,
    juce::Rectangle<float> plot,
    double sampleRate) const
{
    juce::Path path;
    // De-Esser uses a focused high-frequency window; other pages retain the full spectrum.
    const double minFrequency = 20.0;
    const double maxFrequency = juce::jmax (minFrequency + 100.0,
        juce::jmin (20000.0, sampleRate * 0.49));
    const double logRange = std::log (maxFrequency / minFrequency);
    const int pixels = juce::jmax (2, juce::roundToInt (plot.getWidth()));

    for (int pixel = 0; pixel <= pixels; ++pixel)
    {
        const double proportion = static_cast<double> (pixel) / static_cast<double> (pixels);
        const double frequency = minFrequency * std::exp (proportion * logRange);
        const double binPosition = frequency * static_cast<double> (fftSize) / sampleRate;
        const int lowerBin = juce::jlimit (0, numBins - 2,
            static_cast<int> (std::floor (binPosition)));
        const float fraction = static_cast<float> (binPosition - static_cast<double> (lowerBin));
        const float db = juce::jlimit (floorDb, 0.0f,
            juce::jmap (fraction,
                spectrum[static_cast<size_t> (lowerBin)],
                spectrum[static_cast<size_t> (lowerBin + 1)]));

        const float x = plot.getX() + static_cast<float> (pixel);
        const float y = plot.getBottom() - (db - floorDb) / (0.0f - floorDb) * plot.getHeight();

        if (pixel == 0)
            path.startNewSubPath (x, y);
        else
            path.lineTo (x, y);
    }

    return path;
}

void SpectrumDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    drawBrushedMetalPlate (g, bounds, juce::Colour (0xff101b26),
                           juce::Colour (0xff03070c), 14.0f, false);

    const auto glassBounds = getPlotBounds().expanded (8.0f, 8.0f);
    g.setColour (juce::Colour (0xe0091116));
    g.fillRoundedRectangle (glassBounds, 8.0f);
    g.setColour (juce::Colour (0xff91a0a6).withAlpha (0.22f));
    g.drawRoundedRectangle (glassBounds, 8.0f, 0.8f);


    // Unified legend: all three analysis layers remain visible on this shared live display.
    const int legendY = 15;
    float legendX = static_cast<float> (getWidth()) - 520.0f;
    const auto drawLegendItem = [&] (juce::Colour colour, const juce::String& text, float itemWidth)
    {
        g.setColour (colour);
        g.fillEllipse (legendX, static_cast<float> (legendY + 4), 7.0f, 7.0f);
        g.setColour (textSoft);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (text, juce::Rectangle<float> (legendX + 11.0f, static_cast<float> (legendY),
                                                  itemWidth - 11.0f, 16.0f),
                    juce::Justification::centredLeft);
        legendX += itemWidth;
    };
    drawLegendItem (inputTrace, "IN", 48.0f);
    drawLegendItem (outputTrace, "OUT", 55.0f);
    if (suppressorOverlayVisible) drawLegendItem (reductionTrace, "SUPPRESS", 92.0f);
    if (deEsserOverlayVisible)
    {
        drawLegendItem (shBandAccent, juce::String::fromUTF8 ("\xD0\xA8"), 42.0f);
        drawLegendItem (sBandAccent, juce::String::fromUTF8 ("\xD0\xA1"), 42.0f);
    }
    if (equalizerOverlayVisible) drawLegendItem (eqAccent, "EQ", 45.0f);
    if (lowCutOverlayVisible) drawLegendItem (lowCutAccent, "LOW CUT", 82.0f);

    const auto plot = getPlotBounds();
    g.setColour (juce::Colour (0xd9091116));
    g.fillRoundedRectangle (plot.expanded (7.0f, 7.0f), 7.0f);
    g.setColour (juce::Colour (0xffa8b4b8).withAlpha (0.18f));
    g.drawRoundedRectangle (plot.expanded (7.0f, 7.0f), 7.0f, 0.8f);
    const double sampleRate = juce::jmax (1000.0, analyzer.getSampleRate());
    const double minFrequency = 20.0;
    const double maxFrequency = juce::jmax (minFrequency + 100.0,
        juce::jmin (20000.0, sampleRate * 0.49));
    const double logRange = std::log (maxFrequency / minFrequency);

    // Sparse dB guides keep the spectrum readable while the suppressor lane remains distinct.
    for (int division = 0; division <= 3; ++division)
    {
        const float fraction = static_cast<float> (division) / 3.0f;
        const float y = plot.getY() + fraction * plot.getHeight();
        const int db = juce::roundToInt (-90.0f * fraction);
        g.setColour (juce::Colour (0xff30485d).withAlpha (0.66f));
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (textMuted);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (juce::String (db), 12, juce::roundToInt (y - 7.0f), 36, 14,
                    juce::Justification::centredRight);
    }

    struct Marker { double frequency; const char* text; };
    static constexpr Marker fullRangeMarkers[] = {
        { 50.0, "50" }, { 250.0, "250" }, { 1000.0, "1k" },
        { 5000.0, "5k" }, { 20000.0, "20k" }
    };
    static constexpr Marker sibilanceMarkers[] = {
        { 2500.0, "2.5k" }, { 3500.0, "3.5k" }, { 5000.0, "5k" },
        { 7500.0, "7.5k" }, { 10000.0, "10k" }, { 15000.0, "15k" },
        { 20000.0, "20k" }
    };

    const auto* markers = fullRangeMarkers;
    const int markerCount = 5;

    for (int i = 0; i < markerCount; ++i)
    {
        const auto& marker = markers[i];
        if (marker.frequency < minFrequency || marker.frequency > maxFrequency)
            continue;
        const float x = plot.getX() + static_cast<float> (
            std::log (marker.frequency / minFrequency) / logRange) * plot.getWidth();
        g.setColour (juce::Colour (0xff30485d).withAlpha (0.48f));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (textMuted);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (marker.text, juce::roundToInt (x - 22.0f),
                    juce::roundToInt (plot.getBottom() + 8.0f), 44, 13,
                    juce::Justification::centred);
    }

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());

    if (deEsserOverlayVisible)
    {
        const auto drawBand = [&] (float centreFrequency, float thresholdDb,
                                   juce::Colour colour)
        {
            constexpr double detectorQ = 2.2;
            const double halfBandwidth = 0.5 / detectorQ;
            const double lowerFrequency = juce::jmax (minFrequency,
                static_cast<double> (centreFrequency) * (1.0 - halfBandwidth));
            const double upperFrequency = juce::jmin (maxFrequency,
                static_cast<double> (centreFrequency) * (1.0 + halfBandwidth));
            const float left = plot.getX() + static_cast<float> (
                std::log (lowerFrequency / minFrequency) / logRange) * plot.getWidth();
            const float right = plot.getX() + static_cast<float> (
                std::log (upperFrequency / minFrequency) / logRange) * plot.getWidth();
            const float centre = plot.getX() + static_cast<float> (
                std::log (juce::jmax (static_cast<float> (minFrequency), centreFrequency)
                          / minFrequency) / logRange) * plot.getWidth();
            const float safeThreshold = juce::jlimit (-90.0f, 0.0f, thresholdDb);
            const float thresholdY = plot.getBottom()
                - ((safeThreshold + 90.0f) / 90.0f) * plot.getHeight();

            // Highlight the detector's active frequency window and the region
            // above its threshold, while leaving the whole incoming spectrum visible.
            g.setColour (colour.withAlpha (0.075f));
            g.fillRect (left, plot.getY(), juce::jmax (1.0f, right - left), plot.getHeight());
            g.setColour (colour.withAlpha (0.055f));
            g.fillRect (left, plot.getY(), juce::jmax (1.0f, right - left),
                        juce::jmax (0.0f, thresholdY - plot.getY()));
            // The centre marker and shaded detector lane sit behind the live traces.
            // A brighter threshold line and readable label are drawn in the foreground below.
            g.setColour (colour.withAlpha (0.55f));
            g.drawVerticalLine (juce::roundToInt (centre), plot.getY(), plot.getBottom());
        };

        const float shFrequency = deEsserShFrequency != nullptr
            ? deEsserShFrequency->load (std::memory_order_relaxed) : 4500.0f;
        const float shThreshold = deEsserShThreshold != nullptr
            ? deEsserShThreshold->load (std::memory_order_relaxed) : -30.0f;
        const float sFrequency = deEsserSFrequency != nullptr
            ? deEsserSFrequency->load (std::memory_order_relaxed) : 7000.0f;
        const float sThreshold = deEsserSThreshold != nullptr
            ? deEsserSThreshold->load (std::memory_order_relaxed) : -32.0f;
        drawBand (shFrequency, shThreshold, shBandAccent);
        drawBand (sFrequency, sThreshold, sBandAccent);
    }

    if (samplesInBuffer >= fftSize)
    {
        auto inputPath = createSpectrumPath (inputDb, plot, sampleRate);
        auto outputPath = createSpectrumPath (outputDb, plot, sampleRate);

        if (suppressorOverlayVisible)
        {
            // Live attenuation map from the suppressor's own FFT gain envelope.
            // It is deliberately separated into a lower lane so it cannot be
            // confused with the signal's dB spectrum.
            constexpr float maxSuppressionDb = 12.0f;
            constexpr float reductionLaneHeight = 0.34f;
            const float laneTop = plot.getBottom() - plot.getHeight() * reductionLaneHeight;

            g.setColour (reductionTrace.withAlpha (0.045f));
            g.fillRect (plot.getX(), laneTop, plot.getWidth(), plot.getHeight() * reductionLaneHeight);

            for (int guide = 1; guide <= 2; ++guide)
            {
                const float guideY = plot.getBottom()
                    - plot.getHeight() * reductionLaneHeight * static_cast<float> (guide) / 3.0f;
                g.setColour (reductionTrace.withAlpha (0.12f));
                g.drawHorizontalLine (juce::roundToInt (guideY), plot.getX(), plot.getRight());
            }

            juce::Path suppressionPath;
            const int suppressionPixels = juce::jmax (2, juce::roundToInt (plot.getWidth()));
            for (int pixel = 0; pixel <= suppressionPixels; ++pixel)
            {
                const double proportion = static_cast<double> (pixel)
                                        / static_cast<double> (suppressionPixels);
                const double frequency = 20.0 * std::exp (proportion * logRange);
                const float reduction = juce::jlimit (0.0f, maxSuppressionDb,
                    processor.getSuppressorReductionDbAtFrequency (frequency));
                const float y = plot.getBottom() - (reduction / maxSuppressionDb)
                              * plot.getHeight() * reductionLaneHeight;
                const float x = plot.getX() + static_cast<float> (pixel);
                if (pixel == 0)
                    suppressionPath.startNewSubPath (x, y);
                else
                    suppressionPath.lineTo (x, y);
            }

            juce::Path suppressionFill = suppressionPath;
            suppressionFill.lineTo (plot.getRight(), plot.getBottom());
            suppressionFill.lineTo (plot.getX(), plot.getBottom());
            suppressionFill.closeSubPath();

            juce::ColourGradient reductionGradient (reductionTrace.withAlpha (0.30f),
                                                     plot.getX(), laneTop,
                                                     accent.withAlpha (0.035f),
                                                     plot.getX(), plot.getBottom(), false);
            g.setGradientFill (reductionGradient);
            g.fillPath (suppressionFill);
            strokeNeonPath (g, suppressionPath, reductionTrace.withAlpha (0.94f), 1.7f);

            // The reduction trace is self-explanatory; omit the redundant caption.
        }

        juce::Path inputFill = inputPath;
        inputFill.lineTo (plot.getRight(), plot.getBottom());
        inputFill.lineTo (plot.getX(), plot.getBottom());
        inputFill.closeSubPath();
        juce::ColourGradient inputGradient (inputTrace.withAlpha (0.16f),
                                             plot.getX(), plot.getY(),
                                             inputTrace.withAlpha (0.005f),
                                             plot.getX(), plot.getBottom(), false);
        g.setGradientFill (inputGradient);
        g.fillPath (inputFill);

        juce::Path outputFill = outputPath;
        outputFill.lineTo (plot.getRight(), plot.getBottom());
        outputFill.lineTo (plot.getX(), plot.getBottom());
        outputFill.closeSubPath();
        g.setColour (outputTrace.withAlpha (0.045f));
        g.fillPath (outputFill);
        strokeNeonPath (g, inputPath, inputTrace.withAlpha (0.95f), 1.55f);
        strokeNeonPath (g, outputPath, outputTrace.withAlpha (0.96f), 1.75f);




    }
    else
    {
        // Keep the analyzer quiet when idle instead of showing an instructional message.
    }

        // De-Esser threshold indicators are drawn in the foreground so the
        // threshold never disappears behind the incoming spectrum trace.
        if (deEsserOverlayVisible)
        {
            const auto drawThresholdFront = [&] (float centreFrequency, float thresholdDb,
                                                  juce::Colour colour, const juce::String& name)
            {
                constexpr double detectorQ = 2.2;
                const double halfBandwidth = 0.5 / detectorQ;
                const double lowerFrequency = juce::jmax (minFrequency,
                    static_cast<double> (centreFrequency) * (1.0 - halfBandwidth));
                const double upperFrequency = juce::jmin (maxFrequency,
                    static_cast<double> (centreFrequency) * (1.0 + halfBandwidth));
                if (upperFrequency <= lowerFrequency)
                    return;
                const float left = plot.getX() + static_cast<float> (
                    std::log (lowerFrequency / minFrequency) / logRange) * plot.getWidth();
                const float right = plot.getX() + static_cast<float> (
                    std::log (upperFrequency / minFrequency) / logRange) * plot.getWidth();
                const float safeThreshold = juce::jlimit (-90.0f, 0.0f, thresholdDb);
                const float thresholdY = plot.getBottom()
                    - ((safeThreshold + 90.0f) / 90.0f) * plot.getHeight();

                g.setColour (colour.withAlpha (0.16f));
                g.drawLine (left, thresholdY, right, thresholdY, 7.0f);
                g.setColour (colour.withAlpha (1.0f));
                g.drawLine (left, thresholdY, right, thresholdY, 2.4f);
                g.fillEllipse (left - 3.2f, thresholdY - 3.2f, 6.4f, 6.4f);
                g.fillEllipse (right - 3.2f, thresholdY - 3.2f, 6.4f, 6.4f);

                const juce::String label = name + " THR " + juce::String (thresholdDb, 0) + " dB";
                const float labelWidth = 94.0f;
                const float labelX = juce::jlimit (plot.getX() + 2.0f,
                    plot.getRight() - labelWidth - 2.0f, (left + right) * 0.5f - labelWidth * 0.5f);
                const float labelY = juce::jlimit (plot.getY() + 2.0f,
                    plot.getBottom() - 18.0f, thresholdY - 20.0f);
                g.setColour (juce::Colour (0xff030810).withAlpha (0.96f));
                g.fillRoundedRectangle (labelX, labelY, labelWidth, 16.0f, 3.0f);
                g.setColour (colour);
                g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
                g.drawText (label, juce::Rectangle<float> (labelX, labelY, labelWidth, 16.0f),
                            juce::Justification::centred);
            };

            const float shFrequency = deEsserShFrequency != nullptr
                ? deEsserShFrequency->load (std::memory_order_relaxed) : 4500.0f;
            const float shThreshold = deEsserShThreshold != nullptr
                ? deEsserShThreshold->load (std::memory_order_relaxed) : -30.0f;
            const float sFrequency = deEsserSFrequency != nullptr
                ? deEsserSFrequency->load (std::memory_order_relaxed) : 7000.0f;
            const float sThreshold = deEsserSThreshold != nullptr
                ? deEsserSThreshold->load (std::memory_order_relaxed) : -32.0f;
            drawThresholdFront (shFrequency, shThreshold, shBandAccent,
                                juce::String::fromUTF8 ("\xD0\xA8"));
            drawThresholdFront (sFrequency, sThreshold, sBandAccent,
                                juce::String::fromUTF8 ("\xD0\xA1"));
        }

        // EQ response is painted into the same live analyzer surface as IN/OUT,
        // avoiding a second component covering the spectrum graph.
        if (equalizerOverlayVisible)
        {
            const auto load = [] (const std::atomic<float>* value, float fallback)
            {
                return value != nullptr ? value->load (std::memory_order_relaxed) : fallback;
            };
            const float lf = juce::jmax (20.0f, load (eqLowFrequency, 100.0f));
            const float lg = load (eqLowGain, 0.0f);
            const float mf = juce::jmax (20.0f, load (eqMidFrequency, 1000.0f));
            const float mg = load (eqMidGain, 0.0f);
            const float q = juce::jmax (0.4f, load (eqMidQ, 1.0f));
            const float hf = juce::jmax (20.0f, load (eqHighFrequency, 8000.0f));
            const float hg = load (eqHighGain, 0.0f);
            const double currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
            const float responseCentre = plot.getY() + plot.getHeight() * 0.50f;
            constexpr float maxResponseDb = 15.0f;
            juce::Path response;
            const int responsePixels = juce::jmax (2, juce::roundToInt (plot.getWidth()));
            for (int pixel = 0; pixel <= responsePixels; ++pixel)
            {
                const double proportion = static_cast<double> (pixel)
                                        / static_cast<double> (responsePixels);
                const double frequency = minFrequency * std::exp (proportion * logRange);
                const float responseDb = juce::jlimit (-maxResponseDb, maxResponseDb,
                    AnalogEQ::calculateResponseDb (frequency, currentSampleRate,
                        lf, lg, mf, mg, q, hf, hg));
                const float px = plot.getX() + static_cast<float> (pixel);
                const float py = responseCentre - (responseDb / maxResponseDb)
                                               * (plot.getHeight() * 0.43f);
                if (pixel == 0)
                    response.startNewSubPath (px, py);
                else
                    response.lineTo (px, py);
            }
            juce::Path responseFill = response;
            responseFill.lineTo (plot.getRight(), responseCentre);
            responseFill.lineTo (plot.getX(), responseCentre);
            responseFill.closeSubPath();
            g.setColour (eqAccent.withAlpha (0.08f));
            g.fillPath (responseFill);
            g.setColour (eqAccent.withAlpha (0.42f));
            g.drawHorizontalLine (juce::roundToInt (responseCentre),
                                  plot.getX(), plot.getRight());
            strokeNeonPath (g, response, eqAccent.withAlpha (0.99f), 2.0f);
        }

    // Low-cut response curve is a real filter transfer function, not an illustrative slope.
    // It remains visible when bypassed (dimmed), so the user can preview the chosen cutoff.
    if (lowCutOverlayVisible)
    {
        const float cutoff = lowCutFrequency != nullptr
            ? lowCutFrequency->load (std::memory_order_relaxed) : 80.0f;
        const int slope = lowCutSlope != nullptr
            && lowCutSlope->load (std::memory_order_relaxed) >= 0.5f ? 24 : 12;
        const bool enabled = lowCutEnabled != nullptr
            && lowCutEnabled->load (std::memory_order_relaxed) > 0.5f;
        juce::Path response;
        const int pixels = juce::jmax (2, juce::roundToInt (plot.getWidth()));
        for (int pixel = 0; pixel <= pixels; ++pixel)
        {
            const double proportion = static_cast<double> (pixel) / static_cast<double> (pixels);
            const double frequency = minFrequency * std::exp (proportion * logRange);
            const float responseDb = LowCut::calculateResponseDb (
                frequency, sampleRate, cutoff, slope);
            const float y = plot.getBottom()
                - ((juce::jlimit (-90.0f, 0.0f, responseDb) + 90.0f) / 90.0f)
                    * plot.getHeight();
            const float x = plot.getX() + static_cast<float> (pixel);
            if (pixel == 0)
                response.startNewSubPath (x, y);
            else
                response.lineTo (x, y);
        }

        juce::Path fill = response;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setColour (lowCutAccent.withAlpha (enabled ? 0.105f : 0.045f));
        g.fillPath (fill);
        g.setColour (lowCutAccent.withAlpha (enabled ? 0.28f : 0.12f));
        g.strokePath (response, juce::PathStrokeType (5.0f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (lowCutAccent.withAlpha (enabled ? 0.98f : 0.48f));
        g.strokePath (response, juce::PathStrokeType (2.1f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float cutoffX = plot.getX() + static_cast<float> (
            std::log (juce::jlimit (minFrequency, maxFrequency, static_cast<double> (cutoff))
                      / minFrequency) / logRange) * plot.getWidth();
        g.setColour (lowCutAccent.withAlpha (enabled ? 0.70f : 0.30f));
        g.drawVerticalLine (juce::roundToInt (cutoffX), plot.getY(), plot.getBottom());
        g.setColour (lowCutAccent.withAlpha (enabled ? 1.0f : 0.54f));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("CUTOFF", juce::roundToInt (cutoffX - 28.0f),
                    juce::roundToInt (plot.getY() + 5.0f), 56, 13,
                    juce::Justification::centred);
    }

    g.restoreState();
}


// ============================================================
// COMPRESSOR METER — ANALOG GR NEEDLE AND INPUT / OUTPUT
// ============================================================

CompressorMeter::CompressorMeter (VOX_COREAudioProcessor& source)
    : processor (source)
{
    startTimerHz (30);
}

CompressorMeter::~CompressorMeter()
{
    stopTimer();
}

void CompressorMeter::timerCallback()
{
    const float reduction = juce::jlimit (0.0f, 20.0f,
        processor.getFetGainReductionDb());

    const float grCoefficient = reduction > smoothedReduction ? 0.62f : 0.15f;
    smoothedReduction += grCoefficient * (reduction - smoothedReduction);

    const float inputDb = processor.getFetInputPeakDb();
    const float outputDb = processor.getFetOutputPeakDb();

    smoothedInputDb += (inputDb > smoothedInputDb ? 0.55f : 0.20f)
        * (inputDb - smoothedInputDb);
    smoothedOutputDb += (outputDb > smoothedOutputDb ? 0.55f : 0.20f)
        * (outputDb - smoothedOutputDb);

    repaint();
}

void CompressorMeter::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 170.0f || bounds.getHeight() < 150.0f)
        return;

    const auto mainText = juce::Colour (0xffe7eef1);
    const auto softText = juce::Colour (0xffaebdc5);
    const auto needleColour = juce::Colour (0xffe6a184);

    drawBrushedMetalPlate (g, bounds, juce::Colour (0xff17232d),
                           juce::Colour (0xff050a10), 12.0f, false);
    const auto face = bounds.reduced (7.0f);
    juce::ColourGradient glass (juce::Colour (0xff182a36), face.getX(), face.getY(),
                                juce::Colour (0xff03080e), face.getRight(), face.getBottom(), false);
    g.setGradientFill (glass);
    g.fillRoundedRectangle (face, 9.0f);
    g.setColour (juce::Colour (0xff9aaeb8).withAlpha (0.28f));
    g.drawRoundedRectangle (face, 9.0f, 0.9f);

    g.setColour (softText);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText ("GAIN REDUCTION", juce::Rectangle<float> (face.getX() + 10.0f, face.getY() + 5.0f,
                                                          face.getWidth() * 0.58f, 18.0f),
                juce::Justification::centredLeft);
    g.setColour (needleColour);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (juce::String (smoothedReduction, 1) + " dB",
                juce::Rectangle<float> (face.getRight() - 76.0f, face.getY() + 4.0f, 66.0f, 20.0f),
                juce::Justification::centredRight);

    const float top = face.getY() + 28.0f;
    const float levelAreaHeight = 34.0f;
    const float dialBottom = face.getBottom() - levelAreaHeight - 8.0f;
    const float dialHeight = juce::jmax (54.0f, dialBottom - top);
    const float centreX = face.getCentreX();
    const float pivotY = dialBottom - 4.0f;
    const float radiusX = face.getWidth() * 0.425f;
    const float radiusY = dialHeight * 0.77f;
    const float startAngle = juce::MathConstants<float>::pi * (200.0f / 180.0f);
    const float endAngle = juce::MathConstants<float>::pi * (340.0f / 180.0f);

    juce::Path arc;
    constexpr int arcSteps = 80;
    for (int i = 0; i <= arcSteps; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (arcSteps);
        const float angle = startAngle + (endAngle - startAngle) * t;
        const juce::Point<float> p (centreX + std::cos (angle) * radiusX,
                                    pivotY + std::sin (angle) * radiusY);
        if (i == 0) arc.startNewSubPath (p); else arc.lineTo (p);
    }
    g.setColour (juce::Colour (0xff8598a2).withAlpha (0.68f));
    g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    for (int i = 0; i <= 20; i += 2)
    {
        const float fraction = static_cast<float> (i) / 20.0f;
        const float angle = endAngle - fraction * (endAngle - startAngle);
        const bool major = (i % 5) == 0;
        const float inner = major ? 0.76f : 0.86f;
        const juce::Point<float> p1 (centreX + std::cos (angle) * radiusX * inner,
                                     pivotY + std::sin (angle) * radiusY * inner);
        const juce::Point<float> p2 (centreX + std::cos (angle) * radiusX * 0.96f,
                                     pivotY + std::sin (angle) * radiusY * 0.96f);
        g.setColour (mainText.withAlpha (major ? 0.9f : 0.45f));
        g.drawLine (p1.x, p1.y, p2.x, p2.y, major ? 1.35f : 0.8f);
        if (major)
        {
            const float lx = centreX + std::cos (angle) * radiusX * 0.61f;
            const float ly = pivotY + std::sin (angle) * radiusY * 0.61f;
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.setColour (mainText);
            g.drawText (i == 0 ? "0" : "-" + juce::String (i),
                        juce::Rectangle<float> (lx - 13.0f, ly - 7.0f, 26.0f, 14.0f),
                        juce::Justification::centred);
        }
    }

    const float reduction = juce::jlimit (0.0f, 20.0f, smoothedReduction);
    const float needleAngle = endAngle - (reduction / 20.0f) * (endAngle - startAngle);
    const juce::Point<float> tip (centreX + std::cos (needleAngle) * radiusX * 0.91f,
                                  pivotY + std::sin (needleAngle) * radiusY * 0.91f);
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.drawLine (centreX + 1.2f, pivotY + 1.5f, tip.x + 1.2f, tip.y + 1.5f, 4.0f);
    g.setColour (needleColour.withAlpha (0.22f));
    g.drawLine (centreX, pivotY, tip.x, tip.y, 4.6f);
    g.setColour (needleColour);
    g.drawLine (centreX, pivotY, tip.x, tip.y, 2.0f);
    juce::ColourGradient hub (juce::Colour (0xffe5edf1), centreX - 4.0f, pivotY - 4.0f,
                              juce::Colour (0xff243540), centreX + 4.0f, pivotY + 4.0f, false);
    g.setGradientFill (hub);
    g.fillEllipse (centreX - 4.8f, pivotY - 4.8f, 9.6f, 9.6f);

    const float barY = face.getBottom() - 25.0f;
    const float barX = face.getX() + 35.0f;
    const float barWidth = juce::jmax (24.0f, face.getWidth() - 95.0f);
    const auto drawLevel = [&] (float y, const juce::String& label, float value, juce::Colour colour)
    {
        g.setColour (softText);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (label, juce::Rectangle<float> (face.getX() + 8.0f, y - 4.0f, 24.0f, 13.0f),
                    juce::Justification::centredLeft);
        const juce::Rectangle<float> bar (barX, y, barWidth, 7.0f);
        g.setColour (juce::Colour (0xff02060a));
        g.fillRoundedRectangle (bar, 3.0f);
        const float amount = juce::jlimit (0.0f, 1.0f, (value + 60.0f) / 60.0f);
        if (amount > 0.001f)
        {
            g.setColour (colour.withAlpha (0.22f));
            g.fillRoundedRectangle (bar.withWidth (barWidth * amount).expanded (0.4f), 3.0f);
            g.setColour (colour);
            g.fillRoundedRectangle (bar.withWidth (barWidth * amount), 3.0f);
        }
    };
    drawLevel (barY, "IN", smoothedInputDb, inputTrace);
    drawLevel (barY + 11.0f, "OUT", smoothedOutputDb, outputTrace);
}


// ============================================================
// SUBTLE NEON TYPOGRAPHY
// ============================================================

void VOX_COREAudioProcessorEditor::GlowLabelLookAndFeel::drawLabel (
    juce::Graphics& g, juce::Label& label)
{
    auto textArea = label.getBorderSize().subtractedFrom (label.getLocalBounds());
    const auto base = label.findColour (juce::Label::textColourId);
    const auto glow = juce::Colour (0xff62eaf0).withAlpha (0.065f);

    if (label.isEnabled())
    {
        g.setFont (label.getFont());
        g.setColour (glow);
        for (const auto offset : { juce::Point<int> (-1, 0), juce::Point<int> (1, 0) })
            g.drawFittedText (label.getText(), textArea.translated (offset.x, offset.y),
                              label.getJustificationType(), 1);
    }

    g.setFont (label.getFont());
    g.setColour (label.isEnabled() ? base : base.withAlpha (0.45f));
    g.drawFittedText (label.getText(), textArea, label.getJustificationType(), 1);
}

// ============================================================
// TACTILE MACHINED ROTARY CONTROL
// ============================================================

void VOX_COREAudioProcessorEditor::KnobLookAndFeel::drawRotarySlider (
    juce::Graphics& g,
    int x, int y, int width, int height,
    float sliderPos,
    float rotaryStartAngle,
    float rotaryEndAngle,
    juce::Slider& slider)
{
    juce::ignoreUnused (sliderPos);

    const juce::Point<float> centre (static_cast<float> (x) + static_cast<float> (width) * 0.5f,
                                    static_cast<float> (y) + static_cast<float> (height) * 0.5f);
    const bool isCore = slider.getName() == "CORE MIX";
    const float radius = juce::jmin (isCore ? 66.0f : 37.0f,
        juce::jmin (static_cast<float> (width), static_cast<float> (height)) * 0.43f);
    const float position = juce::jlimit (0.0f, 1.0f,
        static_cast<float> (slider.valueToProportionOfLength (slider.getValue())));
    const float angle = rotaryStartAngle + position * (rotaryEndAngle - rotaryStartAngle);

    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float zeroPosition = bipolar
        ? juce::jlimit (0.0f, 1.0f,
            static_cast<float> (slider.valueToProportionOfLength (0.0)))
        : 0.0f;
    const float zeroAngle = rotaryStartAngle + zeroPosition * (rotaryEndAngle - rotaryStartAngle);
    const float value = static_cast<float> (slider.getValue());

    const juce::Colour positiveColour (0xff68c6cd);
    const juce::Colour negativeColour (0xffd39b7c);
    const juce::Colour normalColour = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const juce::Colour activeColour = bipolar
        ? (value < -0.0001f ? negativeColour : positiveColour)
        : normalColour;

    const juce::Rectangle<float> body (centre.x - radius, centre.y - radius,
                                       radius * 2.0f, radius * 2.0f);
    if (isCore && position > 0.001f)
    {
        const auto heat = coreHeatColour (position);
        juce::ColourGradient thermalHalo (heat.withAlpha (0.025f + 0.25f * position),
                                          centre.x, centre.y,
                                          heat.withAlpha (0.0f), centre.x, centre.y + radius * 2.2f, true);
        g.setGradientFill (thermalHalo);
        g.fillEllipse (body.expanded (radius * (0.42f + 0.28f * position)));
        drawKnobArc (g, centre, radius + 8.0f, rotaryStartAngle,
                     rotaryStartAngle + position * (rotaryEndAngle - rotaryStartAngle),
                     heat.withAlpha (0.30f + 0.65f * position), 4.0f + 2.0f * position);

        // Fine thermal index marks: the active part heats up with the blend amount.
        const float indexRadius = radius + 7.0f;
        constexpr int indexCount = 11;
        for (int tick = 0; tick < indexCount; ++tick)
        {
            const float t = static_cast<float> (tick) / static_cast<float> (indexCount - 1);
            const float tickAngle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const bool warmed = t <= position + 0.0001f;
            const float inner = indexRadius - (tick % 2 == 0 ? 3.8f : 2.5f);
            const float outer = indexRadius + (tick % 2 == 0 ? 3.8f : 2.5f);
            g.setColour (warmed ? heat.withAlpha (0.55f + 0.40f * position)
                                : juce::Colour (0xff71838d).withAlpha (0.62f));
            g.drawLine (centre.x + std::cos (tickAngle) * inner,
                        centre.y + std::sin (tickAngle) * inner,
                        centre.x + std::cos (tickAngle) * outer,
                        centre.y + std::sin (tickAngle) * outer,
                        tick % 2 == 0 ? 1.8f : 1.0f);
        }

        // A second, softer halo gives the CORE control a more physical heated-metal edge.
        drawKnobArc (g, centre, radius + 12.0f, rotaryStartAngle,
                     rotaryStartAngle + position * (rotaryEndAngle - rotaryStartAngle),
                     heat.withAlpha (0.18f + 0.28f * position), 1.5f);
    }
    drawMetalKnobFace (g, body);

    const float ringRadius = radius + 4.0f;
    const juce::Point<float> ringCentre = centre;

    // The full scale is always identical. Active sections receive a soft neon bloom.
    drawKnobArc (g, ringCentre, ringRadius, rotaryStartAngle, rotaryEndAngle,
                 juce::Colour (0xff344650), 3.2f);

    const float activeStart = bipolar ? zeroAngle : rotaryStartAngle;
    const float activeEnd = angle;
    if (std::abs (activeEnd - activeStart) > 0.0008f)
    {
        drawKnobArc (g, ringCentre, ringRadius, activeStart, activeEnd,
                     activeColour.withAlpha (0.16f), 17.0f);
        drawKnobArc (g, ringCentre, ringRadius, activeStart, activeEnd,
                     activeColour.withAlpha (0.32f), 9.0f);
        drawKnobArc (g, ringCentre, ringRadius, activeStart, activeEnd,
                     activeColour, 2.8f);
    }

    const auto drawScaleTick = [&] (float tickAngle, float length, float thickness,
                                   juce::Colour colour)
    {
        const float inner = ringRadius - length * 0.5f;
        const float outer = ringRadius + length * 0.5f;
        g.setColour (colour);
        g.drawLine (centre.x + std::cos (tickAngle) * inner,
                    centre.y + std::sin (tickAngle) * inner,
                    centre.x + std::cos (tickAngle) * outer,
                    centre.y + std::sin (tickAngle) * outer, thickness);
    };

    drawScaleTick (rotaryStartAngle, 5.0f, 1.0f, juce::Colour (0xffc1cdd3).withAlpha (0.70f));
    drawScaleTick (rotaryEndAngle, 5.0f, 1.0f, juce::Colour (0xffc1cdd3).withAlpha (0.70f));

    if (bipolar)
    {
        // Clear zero detent: the indicator grows left or right from this exact point.
        drawScaleTick (zeroAngle, 8.0f, 2.0f, juce::Colour (0xffedf4f6));
        g.setColour (juce::Colour (0xffdce6e9).withAlpha (0.90f));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("0",
                    juce::Rectangle<int> (juce::roundToInt (centre.x - 8.0f),
                                          juce::roundToInt (centre.y - ringRadius - 17.0f), 16, 13),
                    juce::Justification::centred);
    }

    // Bright end marker follows exactly the same computed angle as the pointer.
    const juce::Point<float> endPoint (centre.x + std::cos (angle) * ringRadius,
                                       centre.y + std::sin (angle) * ringRadius);
    g.setColour (activeColour.withAlpha (0.12f));
    g.fillEllipse (endPoint.x - 8.0f, endPoint.y - 8.0f, 16.0f, 16.0f);
    g.setColour (activeColour.withAlpha (0.34f));
    g.fillEllipse (endPoint.x - 4.8f, endPoint.y - 4.8f, 9.6f, 9.6f);
    g.setColour (activeColour);
    g.fillEllipse (endPoint.x - 2.5f, endPoint.y - 2.5f, 5.0f, 5.0f);

    // Short, raised metal pointer. No separate blue line or offset ghost pointer.
    const float pointerInner = radius * (isCore ? 0.57f : 0.23f);
    const float pointerOuter = radius * (isCore ? 0.78f : 0.70f);
    const juce::Point<float> pointerStart (centre.x + std::cos (angle) * pointerInner,
                                           centre.y + std::sin (angle) * pointerInner);
    const juce::Point<float> pointerEnd (centre.x + std::cos (angle) * pointerOuter,
                                         centre.y + std::sin (angle) * pointerOuter);
    g.setColour (juce::Colour (0xff000205).withAlpha (0.88f));
    g.drawLine (pointerStart.x + 0.8f, pointerStart.y + 1.4f,
                pointerEnd.x + 0.8f, pointerEnd.y + 1.4f, isCore ? 3.8f : 4.4f);
    g.setColour (activeColour.withAlpha (0.18f));
    g.drawLine (pointerStart.x, pointerStart.y, pointerEnd.x, pointerEnd.y, isCore ? 7.0f : 6.0f);
    g.setColour (activeColour.brighter (0.35f));
    g.drawLine (pointerStart.x, pointerStart.y, pointerEnd.x, pointerEnd.y, isCore ? 2.5f : 2.35f);
    g.setColour (juce::Colour (0xff91a9b3));
    g.fillEllipse (pointerEnd.x - 1.8f, pointerEnd.y - 1.8f, 3.6f, 3.6f);

    // Central cap anchors the pointer and gives the control a physical pivot.
    const float hubRadius = radius * (isCore ? 0.43f : 0.22f);
    juce::ColourGradient hub (juce::Colour (0xff6d818b), centre.x - hubRadius,
                              centre.y - hubRadius, juce::Colour (0xff080f15),
                              centre.x + hubRadius, centre.y + hubRadius, false);
    g.setGradientFill (hub);
    g.fillEllipse (centre.x - hubRadius, centre.y - hubRadius,
                   hubRadius * 2.0f, hubRadius * 2.0f);
    g.setColour (juce::Colour (0xffd4dfe3).withAlpha (0.35f));
    g.drawEllipse (centre.x - hubRadius, centre.y - hubRadius,
                   hubRadius * 2.0f, hubRadius * 2.0f, 0.9f);

    if (isCore)
    {
        g.setColour (juce::Colour (0xffe6f4f4).withAlpha (0.96f));
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold | juce::Font::italic));
        g.drawText ("CORE", juce::Rectangle<float> (centre.x - hubRadius + 2.0f,
                    centre.y - 12.0f, hubRadius * 2.0f - 4.0f, 24.0f),
                    juce::Justification::centred, false);
    }

    if (! slider.isEnabled())
    {
        g.setColour (juce::Colours::black.withAlpha (0.48f));
        g.fillEllipse (body);
    }
}

// ============================================================
// STATUS BUTTONS
// ============================================================

VOX_COREAudioProcessorEditor::PowerButton::PowerButton()
{
    setClickingTogglesState (true);
}

void VOX_COREAudioProcessorEditor::PowerButton::paintButton (
    juce::Graphics& g, bool highlighted, bool pressed)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();

    if (coreKnobStyle)
    {
        const auto centre = r.getCentre();
        const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.43f;
        const auto glow = juce::Colour (0xff62fff0);
        const float intensity = on ? 1.0f : 0.12f;

        // A soft radial bloom makes the core appear to ignite when switched on.
        juce::ColourGradient bloom (glow.withAlpha (0.42f * intensity),
                                    centre.x, centre.y,
                                    glow.withAlpha (0.0f),
                                    centre.x, centre.y + radius * 1.75f, true);
        g.setGradientFill (bloom);
        g.fillEllipse (r.expanded (r.getWidth() * 0.19f));

        // Machined outer ring and illuminated 270-degree scale.
        g.setColour (juce::Colour (0xff01060a).withAlpha (0.95f));
        g.fillEllipse (r.reduced (r.getWidth() * 0.015f).translated (0.0f, 2.0f));
        juce::ColourGradient rim (juce::Colour (0xff829aa4),
                                  centre.x - radius, centre.y - radius,
                                  juce::Colour (0xff111e27),
                                  centre.x + radius, centre.y + radius, false);
        g.setGradientFill (rim);
        g.fillEllipse (r.reduced (r.getWidth() * 0.045f));
        g.setColour (glow.withAlpha (on ? 0.22f : 0.07f));
        g.drawEllipse (r.expanded (r.getWidth() * 0.035f), on ? 9.0f : 4.0f);
        g.setColour (glow.withAlpha (on ? 0.95f : 0.22f));
        g.drawEllipse (r.reduced (r.getWidth() * 0.055f), on ? 1.8f : 1.0f);

        const float start = juce::MathConstants<float>::pi * 0.72f;
        const float end = juce::MathConstants<float>::pi * 2.28f;
        drawKnobArc (g, centre, radius * 0.91f, start, end,
                     juce::Colour (0xff425560).withAlpha (0.72f), 2.0f);
        drawKnobArc (g, centre, radius * 0.91f, start,
                     on ? end : start + 0.045f,
                     glow.withAlpha (on ? 0.98f : 0.25f), 3.0f);

        // Fine tick marks reinforce the rotary silhouette without implying an analogue value.
        for (int i = 0; i <= 20; ++i)
        {
            const float p = static_cast<float> (i) / 20.0f;
            const float a = start + (end - start) * p;
            const float inner = radius * 0.98f;
            const float outer = radius * (i % 5 == 0 ? 1.12f : 1.06f);
            g.setColour (glow.withAlpha (on && i <= 20 ? 0.75f : 0.20f));
            g.drawLine (centre.x + std::cos (a) * inner,
                        centre.y + std::sin (a) * inner,
                        centre.x + std::cos (a) * outer,
                        centre.y + std::sin (a) * outer,
                        i % 5 == 0 ? 1.4f : 0.8f);
        }

        const auto faceBounds = r.reduced (r.getWidth() * 0.19f);
        juce::ColourGradient cap (on ? juce::Colour (0xff24565b) : juce::Colour (0xff263640),
                                  faceBounds.getX(), faceBounds.getY(),
                                  on ? juce::Colour (0xff071c23) : juce::Colour (0xff080f16),
                                  faceBounds.getRight(), faceBounds.getBottom(), false);
        g.setGradientFill (cap);
        g.fillEllipse (faceBounds);
        g.setColour (glow.withAlpha (on ? 0.72f : 0.18f));
        g.drawEllipse (faceBounds.reduced (1.0f), 1.0f);

        // The illuminated central core is the visual signature of this final-stage effect.
        const float coreRadius = radius * 0.24f;
        juce::ColourGradient coreGlow (glow.withAlpha (on ? 0.95f : 0.18f),
                                       centre.x - coreRadius * 0.35f, centre.y - coreRadius * 0.45f,
                                       glow.withAlpha (0.04f),
                                       centre.x + coreRadius, centre.y + coreRadius, true);
        g.setGradientFill (coreGlow);
        g.fillEllipse (centre.x - coreRadius * 1.8f, centre.y - coreRadius * 1.8f,
                       coreRadius * 3.6f, coreRadius * 3.6f);
        g.setColour (glow.withAlpha (on ? 0.98f : 0.28f));
        g.fillEllipse (centre.x - coreRadius * 0.42f, centre.y - coreRadius * 0.42f,
                       coreRadius * 0.84f, coreRadius * 0.84f);
        if (highlighted || pressed)
        {
            g.setColour (juce::Colours::white.withAlpha (pressed ? 0.12f : 0.06f));
            g.fillEllipse (faceBounds);
        }
        return;
    }

    if (on)
    {
        g.setColour (accent.withAlpha (0.10f));
        g.fillRoundedRectangle (r.expanded (4.0f), 10.0f);
        g.setColour (accent.withAlpha (0.18f));
        g.drawRoundedRectangle (r.expanded (2.0f), 9.0f, 2.0f);
    }
    auto top = on ? juce::Colour (0xff1b4850) : juce::Colour (0xff2d3942);
    auto bottom = on ? juce::Colour (0xff0a242b) : juce::Colour (0xff101820);
    if (highlighted) top = top.brighter (0.10f);
    if (pressed) bottom = bottom.darker (0.10f);

    juce::ColourGradient face (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (juce::Colour (0xff91a2af).withAlpha (0.30f));
    g.drawRoundedRectangle (r, 7.0f, 1.0f);

    const float ledX = r.getX() + 10.0f;
    const float ledY = r.getCentreY();
    g.setColour (on ? accent : juce::Colour (0xff3a4a58));
    g.fillEllipse (ledX - 3.0f, ledY - 3.0f, 6.0f, 6.0f);

    const float cx = r.getCentreX() + 7.0f;
    const float cy = r.getCentreY();
    juce::Path arc;
    arc.addCentredArc (cx, cy + 1.0f, 7.0f, 7.0f, 0.0f,
                       juce::MathConstants<float>::pi * 0.18f,
                       juce::MathConstants<float>::pi * 1.82f, true);
    g.setColour (on ? juce::Colour (0xffe8f4ef) : juce::Colour (0xffc0c8c8));
    g.strokePath (arc, juce::PathStrokeType (1.8f,
        juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine (cx, cy - 9.0f, cx, cy + 1.0f, 1.8f);
}

VOX_COREAudioProcessorEditor::BandButton::BandButton()
{
    setClickingTogglesState (true);
}

void VOX_COREAudioProcessorEditor::BandButton::paintButton (
    juce::Graphics& g, bool highlighted, bool pressed)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();
    if (on)
    {
        g.setColour (accent.withAlpha (0.12f));
        g.fillRoundedRectangle (r.expanded (3.0f), 9.0f);
        g.setColour (accent.withAlpha (0.22f));
        g.drawRoundedRectangle (r.expanded (1.5f), 7.5f, 1.6f);
    }
    auto top = on ? juce::Colour (0xff1b4d59) : juce::Colour (0xff354452);
    auto bottom = on ? juce::Colour (0xff0a2731) : juce::Colour (0xff131e29);
    if (highlighted) top = top.brighter (0.12f);
    if (pressed) bottom = bottom.darker (0.12f);

    juce::ColourGradient face (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colour (0xff91a4b2).withAlpha (0.30f));
    g.drawRoundedRectangle (r, 6.0f, 0.9f);
    g.setColour (on ? accent : juce::Colour (0xff8192a1));
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText (on ? "ON" : "OFF", r.toNearestInt(), juce::Justification::centred);
}

// ============================================================
// MECHANICAL RATIO PUSH BUTTONS
// ============================================================

VOX_COREAudioProcessorEditor::RatioButton::RatioButton (const juce::String& caption)
    : buttonCaption (caption)
{
    setClickingTogglesState (true);
}

void VOX_COREAudioProcessorEditor::RatioButton::paintButton (
    juce::Graphics& g, bool highlighted, bool pressed)
{
    auto bounds = getLocalBounds().toFloat().reduced (2.0f);
    const bool isDown = getToggleState();
    const float lift = isDown ? 1.0f : 0.0f;
    bounds = bounds.translated (0.0f, lift);

    g.setColour (juce::Colour (0xff060b0e).withAlpha (0.72f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 2.0f), 5.0f);

    if (isDown)
    {
        g.setColour (accent.withAlpha (0.13f));
        g.fillRoundedRectangle (bounds.expanded (3.0f), 8.0f);
        g.setColour (accent.withAlpha (0.20f));
        g.drawRoundedRectangle (bounds.expanded (1.5f), 6.5f, 1.5f);
    }
    const auto top = isDown ? juce::Colour (0xff32656b)
                            : juce::Colour (0xff303d47);
    const auto bottom = isDown ? juce::Colour (0xff16343b)
                               : juce::Colour (0xff101820);
    juce::ColourGradient face (top, bounds.getX(), bounds.getY(),
                               bottom, bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (bounds, 5.0f);

    g.setColour (isDown ? accent.withAlpha (0.82f)
                        : juce::Colour (0xff96a7b6).withAlpha (0.28f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

    const float ledX = bounds.getCentreX();
    const float ledY = bounds.getY() + 6.0f;
    g.setColour (isDown ? accent
                        : juce::Colour (0xff1a2936));
    g.fillEllipse (ledX - 2.5f, ledY - 2.5f, 5.0f, 5.0f);

    if (isDown)
    {
        g.setColour (accent.withAlpha (0.16f));
        g.fillEllipse (ledX - 5.0f, ledY - 5.0f, 10.0f, 10.0f);
    }

    if (isDown)
    {
        g.setColour (accent.withAlpha (0.35f));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (buttonCaption,
                    juce::Rectangle<int> (juce::roundToInt (bounds.getX() - 1.0f),
                                          juce::roundToInt (bounds.getY() + 8.0f),
                                          juce::roundToInt (bounds.getWidth() + 2.0f),
                                          juce::roundToInt (bounds.getHeight() - 8.0f)),
                    juce::Justification::centred);
    }
    g.setColour (isDown ? juce::Colour (0xfff0f3fa)
                        : juce::Colour (0xffc0cbd5));
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (buttonCaption,
                juce::Rectangle<int> (juce::roundToInt (bounds.getX()),
                                      juce::roundToInt (bounds.getY() + 9.0f),
                                      juce::roundToInt (bounds.getWidth()),
                                      juce::roundToInt (bounds.getHeight() - 9.0f)),
                juce::Justification::centred);

    juce::ignoreUnused (highlighted, pressed);
}

// ============================================================
// SIDEBAR MODULE NAVIGATION
// ============================================================

VOX_COREAudioProcessorEditor::ModuleNavButton::ModuleNavButton (
    const juce::String& text, int number, juce::Colour colour)
    : juce::TextButton (text), moduleNumber (number), accentColour (colour)
{
    setClickingTogglesState (true);
}

void VOX_COREAudioProcessorEditor::ModuleNavButton::paintButton (
    juce::Graphics& g, bool highlighted, bool pressed)
{
    auto r = getLocalBounds().toFloat().reduced (0.8f);
    const bool active = getToggleState();
    const auto top = active ? juce::Colour (0xff172832) : juce::Colour (0xff0a1219);
    const auto bottom = active ? juce::Colour (0xff0a171f) : juce::Colour (0xff050a10);

    g.setColour (juce::Colour (0xff000205).withAlpha (0.88f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 7.0f);
    juce::ColourGradient face (highlighted ? top.brighter (0.06f) : top,
                               r.getX(), r.getY(),
                               pressed ? bottom.darker (0.10f) : bottom,
                               r.getX(), r.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (r, 7.0f);

    g.setColour (active ? accentColour.withAlpha (0.40f)
                        : juce::Colour (0xff71818b).withAlpha (0.16f));
    g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, active ? 1.0f : 0.7f);

    if (active)
    {
        g.setColour (accentColour.withAlpha (0.16f));
        g.fillRoundedRectangle (r.getX() + 1.0f, r.getY() + 8.0f,
                                5.0f, r.getHeight() - 16.0f, 2.5f);
        g.setColour (accentColour);
        g.fillRoundedRectangle (r.getX() + 2.0f, r.getY() + 11.0f,
                                1.8f, r.getHeight() - 22.0f, 0.9f);
    }

    g.setColour (active ? juce::Colour (0xffe4edf1) : juce::Colour (0xffa5b2ba));
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (getButtonText(),
                juce::Rectangle<int> (juce::roundToInt (r.getX() + 16.0f),
                                      juce::roundToInt (r.getY()),
                                      juce::roundToInt (r.getWidth() - 34.0f),
                                      juce::roundToInt (r.getHeight())),
                juce::Justification::centredLeft, true);

    const float ledX = r.getRight() - 12.0f;
    const float ledY = r.getCentreY();
    g.setColour (juce::Colour (0xff02060a));
    g.fillEllipse (ledX - 3.4f, ledY - 3.4f, 6.8f, 6.8f);
    if (active)
    {
        g.setColour (accentColour.withAlpha (0.18f));
        g.fillEllipse (ledX - 5.0f, ledY - 5.0f, 10.0f, 10.0f);
    }
    g.setColour (active ? accentColour : juce::Colour (0xff3d505c));
    g.fillEllipse (ledX - 2.1f, ledY - 2.1f, 4.2f, 4.2f);
}


// ============================================================
// EDITOR CONSTRUCTOR
// ============================================================


// ============================================================
// EDITOR CONSTRUCTOR
// ============================================================

VOX_COREAudioProcessorEditor::VOX_COREAudioProcessorEditor (
    VOX_COREAudioProcessor& processor)
    : AudioProcessorEditor (&processor),
      audioProcessor (processor),
      spectrumDisplay (processor),
      compressorMeter (processor)
{
    setSize (1500, 900);
    setResizable (false, false);
    startTimerHz (30);

    brandLabel.setText ("VOX CORE", juce::dontSendNotification);
    brandLabel.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    brandLabel.setColour (juce::Label::textColourId, juce::Colour (0xffd5f6f5));
    brandLabel.setLookAndFeel (&glowLabelLookAndFeel);
    addAndMakeVisible (brandLabel);

    // Legacy navigation controls are retained internally but hidden in the one-screen layout.
    for (auto* tab : { &suppressorTab, &deEsserTab, &compressorTab,
                       &equalizerTab, &saturationTab, &transientTab })
    {
        tab->setClickingTogglesState (true);
        tab->setRadioGroupId (741);
        addAndMakeVisible (*tab);
    }

    suppressorTab.onClick = [this] { showPage (Page::suppressor); };
    deEsserTab.onClick = [this] { showPage (Page::deEsser); };
    compressorTab.onClick = [this] { showPage (Page::compressor); };
    equalizerTab.onClick = [this] { showPage (Page::equalizer); };
    saturationTab.onClick = [this] { showPage (Page::saturation); };
    transientTab.onClick = [this] { showPage (Page::transientShaper); };

    addAndMakeVisible (spectrumDisplay);
    addAndMakeVisible (compressorMeter);
    compressorMeter.setVisible (false);

    // Suppressor controls.
    lowBandLabel.setText ("LOW", juce::dontSendNotification);
    midBandLabel.setText ("MID", juce::dontSendNotification);
    highBandLabel.setText ("HIGH", juce::dontSendNotification);
    sensitivityLabel.setText ("SENSITIVITY", juce::dontSendNotification);

    auto setupControlLabel = [this] (juce::Label& label)
    {
        label.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        label.setColour (juce::Label::textColourId, juce::Colour (0xffb7dce0));
        label.setJustificationType (juce::Justification::centred);
        label.setLookAndFeel (&glowLabelLookAndFeel);
        addAndMakeVisible (label);
    };

    lowCutFrequencyLabel.setText ("LOW CUT", juce::dontSendNotification);
    setupControlLabel (lowCutFrequencyLabel);
    lowCutFrequencyLabel.setJustificationType (juce::Justification::centredLeft);
    lowCutFrequencyLabel.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    lowCutEnableButton.setTooltip ("Enable or bypass the vocal high-pass filter");
    lowCutFrequencySlider.setTooltip ("Vocal low-cut frequency. Start gently and adjust by ear.");
    lowCutSlopeBox.addItem ("12 dB / OCT", 1);
    lowCutSlopeBox.addItem ("24 dB / OCT", 2);
    lowCutSlopeBox.setSelectedId (1, juce::dontSendNotification);
    lowCutSlopeBox.setJustificationType (juce::Justification::centred);
    lowCutSlopeBox.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff080f17));
    lowCutSlopeBox.setColour (juce::ComboBox::textColourId, textMain);
    lowCutSlopeBox.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff6d8290).withAlpha (0.56f));
    lowCutSlopeBox.setColour (juce::ComboBox::arrowColourId, lowCutAccent);
    addAndMakeVisible (lowCutEnableButton);
    addAndMakeVisible (lowCutSlopeBox);

    // Mouth cleanup: two independent controls and an adaptive Learn action.
    mouthClickLabel.setText ("MOUTH", juce::dontSendNotification);
    mouthBreathLabel.setText ("BREATH", juce::dontSendNotification);
    setupControlLabel (mouthClickLabel);
    setupControlLabel (mouthBreathLabel);
    mouthLearnButton.setTooltip ("Analyse the incoming vocal for 3 seconds and adapt click / breath detection.");
    mouthLearnButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff173b43));
    mouthLearnButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff28616a));
    mouthLearnButton.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffc7f5f2));
    mouthLearnButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    mouthLearnButton.onClick = [this] { audioProcessor.requestMouthLearn(); };
    addAndMakeVisible (mouthLearnButton);

    configureKnob (coreMixSlider, 0.0, 100.0, 0.1, "%", 0, 0.0);
    coreMixSlider.setName ("CORE MIX");
    coreMixSlider.setTooltip ("CORE intensity: chorus first, then room and harmonics. 0% is fully dry.");
    coreMixSlider.onValueChange = [this] { repaint(); };
    coreMixSlider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffff7b35));
    addAndMakeVisible (coreMixSlider);

    setupControlLabel (lowBandLabel);
    setupControlLabel (midBandLabel);
    setupControlLabel (highBandLabel);
    setupControlLabel (sensitivityLabel);

    addAndMakeVisible (suppressorEnableButton);
    addAndMakeVisible (lowBandButton);
    addAndMakeVisible (midBandButton);
    addAndMakeVisible (highBandButton);

    // ========================================================
    // TWO-BAND DE-ESSER — independent Ш and С regions
    // ========================================================
    deEsserShFrequencyLabel.setText ("FREQ", juce::dontSendNotification);
    deEsserShThresholdLabel.setText ("THRESH", juce::dontSendNotification);
    deEsserShRangeLabel.setText ("RANGE", juce::dontSendNotification);
    deEsserSFrequencyLabel.setText ("FREQ", juce::dontSendNotification);
    deEsserSThresholdLabel.setText ("THRESH", juce::dontSendNotification);
    deEsserSRangeLabel.setText ("RANGE", juce::dontSendNotification);
    setupControlLabel (deEsserShFrequencyLabel);
    setupControlLabel (deEsserShThresholdLabel);
    setupControlLabel (deEsserShRangeLabel);
    setupControlLabel (deEsserSFrequencyLabel);
    setupControlLabel (deEsserSThresholdLabel);
    setupControlLabel (deEsserSRangeLabel);
    addAndMakeVisible (deEsserEnableButton);

    // ========================================================
    // FET COMPRESSOR — FOUR ANALOG CONTROLS
    // ========================================================
    fetInputLabel.setText ("INPUT", juce::dontSendNotification);
    fetAttackLabel.setText ("ATTACK", juce::dontSendNotification);
    fetReleaseLabel.setText ("RELEASE", juce::dontSendNotification);
    fetOutputLabel.setText ("OUTPUT", juce::dontSendNotification);

    auto setupFetLabel = [this] (juce::Label& label)
    {
        label.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        label.setColour (juce::Label::textColourId, juce::Colour (0xffb7dce0));
        label.setJustificationType (juce::Justification::centred);
        label.setLookAndFeel (&glowLabelLookAndFeel);
        addAndMakeVisible (label);
    };

    setupFetLabel (fetInputLabel);
    setupFetLabel (fetAttackLabel);
    setupFetLabel (fetReleaseLabel);
    setupFetLabel (fetOutputLabel);

    // ========================================================
    // ANALOG EQ — LOW SHELF / MID BELL / HIGH SHELF
    // ========================================================
    eqLowFrequencyLabel.setText ("LOW FREQ", juce::dontSendNotification);
    eqLowGainLabel.setText ("LOW GAIN", juce::dontSendNotification);
    eqMidFrequencyLabel.setText ("MID FREQ", juce::dontSendNotification);
    eqMidGainLabel.setText ("MID GAIN", juce::dontSendNotification);
    eqMidQLabel.setText ("MID Q", juce::dontSendNotification);
    eqHighFrequencyLabel.setText ("HIGH FREQ", juce::dontSendNotification);
    eqHighGainLabel.setText ("HIGH GAIN", juce::dontSendNotification);

    setupFetLabel (eqLowFrequencyLabel);
    setupFetLabel (eqLowGainLabel);
    setupFetLabel (eqMidFrequencyLabel);
    setupFetLabel (eqMidGainLabel);
    setupFetLabel (eqMidQLabel);
    setupFetLabel (eqHighFrequencyLabel);
    setupFetLabel (eqHighGainLabel);

    // TUBE / TAPE SATURATION
    saturationDriveLabel.setText ("DRIVE", juce::dontSendNotification);
    saturationToneLabel.setText ("TONE", juce::dontSendNotification);
    saturationMixLabel.setText ("DRY / WET", juce::dontSendNotification);
    saturationOutputLabel.setText ("OUTPUT", juce::dontSendNotification);
    setupFetLabel (saturationDriveLabel);
    setupFetLabel (saturationToneLabel);
    setupFetLabel (saturationMixLabel);
    setupFetLabel (saturationOutputLabel);

    transientLowAttackLabel.setText ("LOW ATTACK", juce::dontSendNotification);
    transientLowSustainLabel.setText ("LOW SUSTAIN", juce::dontSendNotification);
    transientHighAttackLabel.setText ("HIGH ATTACK", juce::dontSendNotification);
    transientHighSustainLabel.setText ("HIGH SUSTAIN", juce::dontSendNotification);
    transientCrossoverLabel.setText ("CROSSOVER", juce::dontSendNotification);
    setupFetLabel (transientLowAttackLabel);
    setupFetLabel (transientLowSustainLabel);
    setupFetLabel (transientHighAttackLabel);
    setupFetLabel (transientHighSustainLabel);
    setupFetLabel (transientCrossoverLabel);

    tubeModeButton.setRadioGroupId (742);
    tapeModeButton.setRadioGroupId (742);
    // 1176 ratio keys are one-of-four radio controls, never multi-select.
    ratio4Button.setClickingTogglesState (true);
    ratio8Button.setClickingTogglesState (true);
    ratio12Button.setClickingTogglesState (true);
    ratio20Button.setClickingTogglesState (true);
    ratio4Button.setRadioGroupId (743);
    ratio8Button.setRadioGroupId (743);
    ratio12Button.setRadioGroupId (743);
    ratio20Button.setRadioGroupId (743);
    // Keep the legacy choice parameter in sync with the four visible ratio keys.
    ratio4Button.onClick = [this]
    {
        if (auto* parameter = audioProcessor.getParameters().getParameter ("fetRatio"))
            parameter->setValueNotifyingHost (0.0f);
    };
    ratio8Button.onClick = [this]
    {
        if (auto* parameter = audioProcessor.getParameters().getParameter ("fetRatio"))
            parameter->setValueNotifyingHost (1.0f / 3.0f);
    };
    ratio12Button.onClick = [this]
    {
        if (auto* parameter = audioProcessor.getParameters().getParameter ("fetRatio"))
            parameter->setValueNotifyingHost (2.0f / 3.0f);
    };
    ratio20Button.onClick = [this]
    {
        if (auto* parameter = audioProcessor.getParameters().getParameter ("fetRatio"))
            parameter->setValueNotifyingHost (1.0f);
    };
    tubeModeButton.setTooltip ("Click the tube illustration to select Tube saturation");
    tapeModeButton.setTooltip ("Click the cassette illustration to select Tape saturation");
    tubeModeButton.onClick = [this] { repaint(); };
    tapeModeButton.onClick = [this] { repaint(); };
    tubeModeButton.setAlpha (0.0f);
    tapeModeButton.setAlpha (0.0f);
    tubeModeButton.setInterceptsMouseClicks (true, true);
    tapeModeButton.setInterceptsMouseClicks (true, true);

    addAndMakeVisible (compressorEnableButton);
    addAndMakeVisible (equalizerEnableButton);
    addAndMakeVisible (saturationEnableButton);
    addAndMakeVisible (transientEnableButton);
    addAndMakeVisible (transientLowAttackLabel);
    addAndMakeVisible (transientLowSustainLabel);
    addAndMakeVisible (transientHighAttackLabel);
    addAndMakeVisible (transientHighSustainLabel);
    addAndMakeVisible (transientCrossoverLabel);
    addAndMakeVisible (tubeModeButton);
    addAndMakeVisible (tapeModeButton);
    addAndMakeVisible (ratio4Button);
    addAndMakeVisible (ratio8Button);
    addAndMakeVisible (ratio12Button);
    addAndMakeVisible (ratio20Button);

    configureKnob (mouthClickSlider, 0.0, 100.0, 0.1, "%", 0, 0.0);
    configureKnob (mouthBreathSlider, 0.0, 100.0, 0.1, "%", 0, 0.0);
    mouthClickSlider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    mouthClickSlider.setTooltip ("Mouth De-Click: reduce sharp lip and mouth transients.");
    mouthBreathSlider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    mouthBreathSlider.setTooltip ("De-Breathe: reduce breath noise while retaining the vocal body.");

    configureKnob (lowCutFrequencySlider, 20.0, 300.0, 1.0, "Hz", 0, 80.0);
    lowCutFrequencySlider.setSkewFactorFromMidPoint (80.0);
    lowCutFrequencySlider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    lowCutFrequencySlider.setDoubleClickReturnValue (true, 80.0);

    configureKnob (lowAmountSlider, 0.0, 1.0, 0.001, "%", 0, 0.0);
    configureKnob (midAmountSlider, 0.0, 1.0, 0.001, "%", 0, 0.0);
    configureKnob (highAmountSlider, 0.0, 1.0, 0.001, "%", 0, 0.0);
    configureKnob (sensitivitySlider, 0.0, 1.0, 0.001, "%", 0, 0.0);

    configureKnob (deEsserShFrequencySlider, 2000.0, 9000.0, 1.0, "Hz", 0, 4500.0);
    configureKnob (deEsserShThresholdSlider, -60.0, -6.0, 0.1, "dB", 1, -30.0);
    configureKnob (deEsserShRangeSlider, 0.0, 18.0, 0.1, "dB", 1, 0.0);
    configureKnob (deEsserSFrequencySlider, 3500.0, 14000.0, 1.0, "Hz", 0, 7000.0);
    configureKnob (deEsserSThresholdSlider, -60.0, -6.0, 0.1, "dB", 1, -32.0);
    configureKnob (deEsserSRangeSlider, 0.0, 18.0, 0.1, "dB", 1, 0.0);

    configureKnob (fetInputSlider, -24.0, 24.0, 0.1, "dB", 1, 0.0);
    configureKnob (fetAttackSlider, 0.02, 0.8, 0.01, "ms", 2, 0.30);
    configureKnob (fetReleaseSlider, 50.0, 1100.0, 1.0, "ms", 0, 120.0);
    configureKnob (fetOutputSlider, -24.0, 24.0, 0.1, "dB", 1, 0.0);

    configureKnob (eqLowFrequencySlider, 35.0, 350.0, 1.0, "Hz", 0, 100.0);
    configureKnob (eqLowGainSlider, -12.0, 12.0, 0.1, "dB", 1, 0.0);
    configureKnob (eqMidFrequencySlider, 200.0, 8000.0, 1.0, "Hz", 0, 1000.0);
    configureKnob (eqMidGainSlider, -12.0, 12.0, 0.1, "dB", 1, 0.0);
    configureKnob (eqMidQSlider, 0.4, 4.0, 0.01, "Q", 2, 1.0);
    configureKnob (eqHighFrequencySlider, 2000.0, 18000.0, 1.0, "Hz", 0, 8000.0);
    configureKnob (eqHighGainSlider, -12.0, 12.0, 0.1, "dB", 1, 0.0);

    configureKnob (saturationDriveSlider, 0.0, 24.0, 0.1, "dB", 1, 0.0);
    configureKnob (saturationToneSlider, 0.0, 100.0, 0.1, "%", 0, 50.0);
    configureKnob (saturationMixSlider, 0.0, 100.0, 0.1, "%", 0, 100.0);
    configureKnob (saturationOutputSlider, -12.0, 12.0, 0.1, "dB", 1, 0.0);

    configureKnob (transientLowAttackSlider, -100.0, 100.0, 0.1, "%", 0, 0.0);
    configureKnob (transientLowSustainSlider, -100.0, 100.0, 0.1, "%", 0, 0.0);
    configureKnob (transientHighAttackSlider, -100.0, 100.0, 0.1, "%", 0, 0.0);
    configureKnob (transientHighSustainSlider, -100.0, 100.0, 0.1, "%", 0, 0.0);
    configureKnob (transientCrossoverSlider, 80.0, 1600.0, 1.0, "Hz", 0, 250.0);

    for (auto* slider : { &lowAmountSlider, &midAmountSlider, &highAmountSlider, &sensitivitySlider })
        slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
    for (auto* slider : { &deEsserShFrequencySlider, &deEsserShThresholdSlider,
                          &deEsserShRangeSlider, &deEsserSFrequencySlider,
                          &deEsserSThresholdSlider, &deEsserSRangeSlider,
                          &fetInputSlider, &fetAttackSlider, &fetReleaseSlider, &fetOutputSlider,
                          &eqLowFrequencySlider, &eqLowGainSlider,
                          &eqMidFrequencySlider, &eqMidGainSlider, &eqMidQSlider,
                          &eqHighFrequencySlider, &eqHighGainSlider })
        slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
    for (auto* slider : { &saturationDriveSlider, &saturationToneSlider,
                          &saturationMixSlider, &saturationOutputSlider })
        slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
    for (auto* slider : { &transientLowAttackSlider, &transientLowSustainSlider,
                          &transientHighAttackSlider, &transientHighSustainSlider,
                          &transientCrossoverSlider })
        slider->setColour (juce::Slider::rotarySliderFillColourId, accent);

    // Double-click restores the neutral starting positions.
    lowAmountSlider.setDoubleClickReturnValue (true, 0.0);
    midAmountSlider.setDoubleClickReturnValue (true, 0.0);
    highAmountSlider.setDoubleClickReturnValue (true, 0.0);
    sensitivitySlider.setDoubleClickReturnValue (true, 0.0);
    deEsserShFrequencySlider.setDoubleClickReturnValue (true, 4500.0);
    deEsserShThresholdSlider.setDoubleClickReturnValue (true, -30.0);
    deEsserShRangeSlider.setDoubleClickReturnValue (true, 0.0);
    deEsserSFrequencySlider.setDoubleClickReturnValue (true, 7000.0);
    deEsserSThresholdSlider.setDoubleClickReturnValue (true, -32.0);
    deEsserSRangeSlider.setDoubleClickReturnValue (true, 0.0);
    fetInputSlider.setDoubleClickReturnValue (true, 0.0);
    fetAttackSlider.setDoubleClickReturnValue (true, 0.30);
    fetReleaseSlider.setDoubleClickReturnValue (true, 120.0);
    fetOutputSlider.setDoubleClickReturnValue (true, 0.0);
    eqLowFrequencySlider.setDoubleClickReturnValue (true, 100.0);
    eqLowGainSlider.setDoubleClickReturnValue (true, 0.0);
    eqMidFrequencySlider.setDoubleClickReturnValue (true, 1000.0);
    eqMidGainSlider.setDoubleClickReturnValue (true, 0.0);
    eqMidQSlider.setDoubleClickReturnValue (true, 1.0);
    eqHighFrequencySlider.setDoubleClickReturnValue (true, 8000.0);
    eqHighGainSlider.setDoubleClickReturnValue (true, 0.0);
    saturationDriveSlider.setDoubleClickReturnValue (true, 0.0);
    saturationToneSlider.setDoubleClickReturnValue (true, 50.0);
    saturationMixSlider.setDoubleClickReturnValue (true, 100.0);
    saturationOutputSlider.setDoubleClickReturnValue (true, 0.0);
    transientLowAttackSlider.setDoubleClickReturnValue (true, 0.0);
    transientLowSustainSlider.setDoubleClickReturnValue (true, 0.0);
    transientHighAttackSlider.setDoubleClickReturnValue (true, 0.0);
    transientHighSustainSlider.setDoubleClickReturnValue (true, 0.0);
    transientCrossoverSlider.setDoubleClickReturnValue (true, 250.0);

    auto& parameters = audioProcessor.getParameters();

    mouthClickAttachment = std::make_unique<SliderAttachment> (parameters, "mouthClickAmount", mouthClickSlider);
    mouthBreathAttachment = std::make_unique<SliderAttachment> (parameters, "mouthBreathAmount", mouthBreathSlider);

    lowCutFrequencyAttachment = std::make_unique<SliderAttachment> (
        parameters, "lowCutFrequency", lowCutFrequencySlider);
    lowCutEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "lowCutEnabled", lowCutEnableButton);
    lowCutSlopeAttachment = std::make_unique<ComboBoxAttachment> (
        parameters, "lowCutSlope", lowCutSlopeBox);

    lowAmountAttachment = std::make_unique<SliderAttachment> (
        parameters, "resonanceLowAmount", lowAmountSlider);
    midAmountAttachment = std::make_unique<SliderAttachment> (
        parameters, "resonanceMidAmount", midAmountSlider);
    highAmountAttachment = std::make_unique<SliderAttachment> (
        parameters, "resonanceHighAmount", highAmountSlider);
    sensitivityAttachment = std::make_unique<SliderAttachment> (
        parameters, "resonanceSensitivity", sensitivitySlider);

    deEsserShFrequencyAttachment = std::make_unique<SliderAttachment> (
        parameters, "deEsserShFrequency", deEsserShFrequencySlider);
    deEsserShThresholdAttachment = std::make_unique<SliderAttachment> (
        parameters, "deEsserShThreshold", deEsserShThresholdSlider);
    deEsserShRangeAttachment = std::make_unique<SliderAttachment> (
        parameters, "deEsserShRange", deEsserShRangeSlider);
    deEsserSFrequencyAttachment = std::make_unique<SliderAttachment> (
        parameters, "deEsserSFrequency", deEsserSFrequencySlider);
    deEsserSThresholdAttachment = std::make_unique<SliderAttachment> (
        parameters, "deEsserSThreshold", deEsserSThresholdSlider);
    deEsserSRangeAttachment = std::make_unique<SliderAttachment> (
        parameters, "deEsserSRange", deEsserSRangeSlider);

    suppressorEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "resonanceEnabled", suppressorEnableButton);
    lowEnabledAttachment = std::make_unique<ButtonAttachment> (
        parameters, "resonanceLowEnabled", lowBandButton);
    midEnabledAttachment = std::make_unique<ButtonAttachment> (
        parameters, "resonanceMidEnabled", midBandButton);
    highEnabledAttachment = std::make_unique<ButtonAttachment> (
        parameters, "resonanceHighEnabled", highBandButton);

    fetInputAttachment = std::make_unique<SliderAttachment> (
        parameters, "fetInput", fetInputSlider);
    fetAttackAttachment = std::make_unique<SliderAttachment> (
        parameters, "fetAttack", fetAttackSlider);
    fetReleaseAttachment = std::make_unique<SliderAttachment> (
        parameters, "fetRelease", fetReleaseSlider);
    fetOutputAttachment = std::make_unique<SliderAttachment> (
        parameters, "fetOutput", fetOutputSlider);

    eqLowFrequencyAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqLowFrequency", eqLowFrequencySlider);
    eqLowGainAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqLowGain", eqLowGainSlider);
    eqMidFrequencyAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqMidFrequency", eqMidFrequencySlider);
    eqMidGainAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqMidGain", eqMidGainSlider);
    eqMidQAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqMidQ", eqMidQSlider);
    eqHighFrequencyAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqHighFrequency", eqHighFrequencySlider);
    eqHighGainAttachment = std::make_unique<SliderAttachment> (
        parameters, "eqHighGain", eqHighGainSlider);

    saturationDriveAttachment = std::make_unique<SliderAttachment> (
        parameters, "saturationDrive", saturationDriveSlider);
    saturationToneAttachment = std::make_unique<SliderAttachment> (
        parameters, "saturationTone", saturationToneSlider);
    saturationMixAttachment = std::make_unique<SliderAttachment> (
        parameters, "saturationMix", saturationMixSlider);
    saturationOutputAttachment = std::make_unique<SliderAttachment> (
        parameters, "saturationOutput", saturationOutputSlider);

    transientLowAttackAttachment = std::make_unique<SliderAttachment> (
        parameters, "transientLowAttack", transientLowAttackSlider);
    transientLowSustainAttachment = std::make_unique<SliderAttachment> (
        parameters, "transientLowSustain", transientLowSustainSlider);
    transientHighAttackAttachment = std::make_unique<SliderAttachment> (
        parameters, "transientHighAttack", transientHighAttackSlider);
    transientHighSustainAttachment = std::make_unique<SliderAttachment> (
        parameters, "transientHighSustain", transientHighSustainSlider);
    transientCrossoverAttachment = std::make_unique<SliderAttachment> (
        parameters, "transientCrossover", transientCrossoverSlider);

    transientEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "transientEnabled", transientEnableButton);
    coreMixAttachment = std::make_unique<SliderAttachment> (
        parameters, "coreEnabled", coreMixSlider);

    tubeModeAttachment = std::make_unique<ButtonAttachment> (
        parameters, "saturationTube", tubeModeButton);
    tapeModeAttachment = std::make_unique<ButtonAttachment> (
        parameters, "saturationTape", tapeModeButton);
    saturationEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "saturationEnabled", saturationEnableButton);

    // Re-apply after APVTS attachments so the saved/default timing references
    // remain at 12 o'clock while the value boxes show the actual milliseconds.
    fetAttackSlider.setSkewFactorFromMidPoint (0.30);
    fetReleaseSlider.setSkewFactorFromMidPoint (120.0);

    deEsserShFrequencySlider.setSkewFactorFromMidPoint (4500.0);
    deEsserSFrequencySlider.setSkewFactorFromMidPoint (7000.0);
    deEsserShThresholdSlider.setSkewFactorFromMidPoint (-30.0);
    deEsserSThresholdSlider.setSkewFactorFromMidPoint (-32.0);

    eqLowFrequencySlider.setSkewFactorFromMidPoint (100.0);
    eqMidFrequencySlider.setSkewFactorFromMidPoint (1200.0);
    eqHighFrequencySlider.setSkewFactorFromMidPoint (8000.0);

    ratio4Attachment = std::make_unique<ButtonAttachment> (
        parameters, "fetRatio4", ratio4Button);
    ratio8Attachment = std::make_unique<ButtonAttachment> (
        parameters, "fetRatio8", ratio8Button);
    ratio12Attachment = std::make_unique<ButtonAttachment> (
        parameters, "fetRatio12", ratio12Button);
    ratio20Attachment = std::make_unique<ButtonAttachment> (
        parameters, "fetRatio20", ratio20Button);

    deEsserEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "deEsserEnabled", deEsserEnableButton);
    compressorEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "fetEnabled", compressorEnableButton);
    equalizerEnableAttachment = std::make_unique<ButtonAttachment> (
        parameters, "analogEqEnabled", equalizerEnableButton);


    showPage (Page::suppressor);
    resized(); // Apply the final sidebar/content layout after all controls have been created.
}

VOX_COREAudioProcessorEditor::~VOX_COREAudioProcessorEditor()
{
    stopTimer();
    coreMixSlider.setLookAndFeel (nullptr);
    lowCutFrequencySlider.setLookAndFeel (nullptr);
    lowAmountSlider.setLookAndFeel (nullptr);
    midAmountSlider.setLookAndFeel (nullptr);
    highAmountSlider.setLookAndFeel (nullptr);
    sensitivitySlider.setLookAndFeel (nullptr);

    deEsserShFrequencySlider.setLookAndFeel (nullptr);
    deEsserShThresholdSlider.setLookAndFeel (nullptr);
    deEsserShRangeSlider.setLookAndFeel (nullptr);
    deEsserSFrequencySlider.setLookAndFeel (nullptr);
    deEsserSThresholdSlider.setLookAndFeel (nullptr);
    deEsserSRangeSlider.setLookAndFeel (nullptr);

    fetInputSlider.setLookAndFeel (nullptr);
    fetAttackSlider.setLookAndFeel (nullptr);
    fetReleaseSlider.setLookAndFeel (nullptr);
    fetOutputSlider.setLookAndFeel (nullptr);

    eqLowFrequencySlider.setLookAndFeel (nullptr);
    eqLowGainSlider.setLookAndFeel (nullptr);
    eqMidFrequencySlider.setLookAndFeel (nullptr);
    eqMidGainSlider.setLookAndFeel (nullptr);
    eqMidQSlider.setLookAndFeel (nullptr);
    eqHighFrequencySlider.setLookAndFeel (nullptr);
    eqHighGainSlider.setLookAndFeel (nullptr);

    saturationDriveSlider.setLookAndFeel (nullptr);
    saturationToneSlider.setLookAndFeel (nullptr);
    saturationMixSlider.setLookAndFeel (nullptr);
    saturationOutputSlider.setLookAndFeel (nullptr);
    transientLowAttackSlider.setLookAndFeel (nullptr);
    transientLowSustainSlider.setLookAndFeel (nullptr);
    transientHighAttackSlider.setLookAndFeel (nullptr);
    transientHighSustainSlider.setLookAndFeel (nullptr);
    transientCrossoverSlider.setLookAndFeel (nullptr);
}

void VOX_COREAudioProcessorEditor::timerCallback()
{
    const auto learnText = audioProcessor.isMouthLearning() ? "LEARNING..." : "LEARN";
    if (mouthLearnButton.getButtonText() != learnText)
        mouthLearnButton.setButtonText (learnText);
    static constexpr const char* parameterIDs[] = {
        "resonanceEnabled", "deEsserEnabled", "fetEnabled",
        "analogEqEnabled", "saturationEnabled", "transientEnabled"
    };

    bool needsRepaint = false;
    auto& state = audioProcessor.getParameters();
    for (size_t i = 0; i < moduleVisualFade.size(); ++i)
    {
        const auto* raw = state.getRawParameterValue (parameterIDs[i]);
        const float rawValue = raw != nullptr ? raw->load (std::memory_order_relaxed) : 1.0f;
        const float target = rawValue > 0.5f ? 1.0f : 0.0f;
        auto& current = moduleVisualFade[i];
        const float next = current + (target - current) * 0.22f;
        if (std::abs (target - next) > 0.001f)
            needsRepaint = true;
        else
            current = target;
        if (std::abs (current - next) > 0.0001f)
            needsRepaint = true;
        current = next;
    }

    suppressorEnableButton.setAlpha (0.56f + 0.44f * moduleVisualFade[0]);
    deEsserEnableButton.setAlpha (0.56f + 0.44f * moduleVisualFade[1]);
    compressorEnableButton.setAlpha (0.56f + 0.44f * moduleVisualFade[2]);
    equalizerEnableButton.setAlpha (0.56f + 0.44f * moduleVisualFade[3]);
    saturationEnableButton.setAlpha (0.56f + 0.44f * moduleVisualFade[4]);
    transientEnableButton.setAlpha (0.56f + 0.44f * moduleVisualFade[5]);

    if (needsRepaint)
        repaint();
}

void VOX_COREAudioProcessorEditor::configureKnob (
    juce::Slider& slider,
    double minimum,
    double maximum,
    double interval,
    const juce::String& suffix,
    int decimals,
    double defaultValue)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    slider.setRange (minimum, maximum, interval);
    slider.setRotaryParameters (
        juce::MathConstants<float>::pi * 0.75f,
        juce::MathConstants<float>::pi * 2.25f,
        true);

    // One predictable, non-accelerated gesture for every control in every module.
    // The full 270-degree sweep and 360 px mouse travel are shared by all rotary sliders.
    slider.setVelocityBasedMode (false);
    slider.setMouseDragSensitivity (300);
    slider.setScrollWheelEnabled (false);
    slider.setDoubleClickReturnValue (true, defaultValue);
    slider.setNumDecimalPlacesToDisplay (decimals);
    slider.setTooltip ("Drag to adjust. Double-click to reset.");
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffc5f0ef));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff070e14));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff435762));

    const bool fractionalPercent = (suffix == "%" && maximum <= 1.0);
    const bool bipolar = minimum < 0.0 && maximum > 0.0;
    slider.textFromValueFunction = [suffix, decimals, fractionalPercent, bipolar] (double value)
    {
        const double displayed = fractionalPercent ? value * 100.0 : value;
        const juce::String sign = (bipolar && displayed > 0.0) ? "+" : "";
        return sign + juce::String (displayed, decimals) + " " + suffix;
    };
    slider.valueFromTextFunction = [fractionalPercent] (const juce::String& text)
    {
        const double parsed = text.getDoubleValue();
        return fractionalPercent ? parsed / 100.0 : parsed;
    };

    slider.setLookAndFeel (&knobLookAndFeel);
    if (minimum < 0.0 && maximum > 0.0)
    {
        const double snapRadius = juce::jmax (interval * 1.5, (maximum - minimum) * 0.004);
        slider.onValueChange = [&slider, snapRadius]
        {
            if (std::abs (slider.getValue()) <= snapRadius && std::abs (slider.getValue()) > 1.0e-9)
                slider.setValue (0.0, juce::sendNotificationSync);
        };
    }
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff111a1f));
    slider.setColour (juce::Slider::textBoxOutlineColourId,
                      juce::Colour (0xffaeb9bd).withAlpha (0.38f));
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffedf5f5));
    slider.setColour (juce::Slider::textBoxHighlightColourId, accentDim);
    addAndMakeVisible (slider);
}

void VOX_COREAudioProcessorEditor::showPage (Page page)
{
    juce::ignoreUnused (page);
    currentPage = Page::suppressor;

    // All processing stages are shown simultaneously on the main surface.
    for (auto* tab : { &lowCutTab, &suppressorTab, &deEsserTab, &compressorTab,
                       &equalizerTab, &saturationTab, &transientTab })
    {
        tab->setToggleState (false, juce::dontSendNotification);
        tab->setVisible (false);
    }

    spectrumDisplay.setVisible (true);
    spectrumDisplay.setSuppressorOverlayVisible (true);
    spectrumDisplay.setDeEsserOverlayVisible (true);
    spectrumDisplay.setEqualizerOverlayVisible (true);
    spectrumDisplay.setLowCutOverlayVisible (true);

    lowCutEnableButton.setVisible (true);
    lowCutFrequencyLabel.setVisible (true);
    lowCutFrequencySlider.setVisible (false);
    lowCutSlopeBox.setVisible (false);

    suppressorEnableButton.setVisible (true);
    lowBandLabel.setVisible (true);
    midBandLabel.setVisible (true);
    highBandLabel.setVisible (true);
    sensitivityLabel.setVisible (true);
    lowBandButton.setVisible (true);
    midBandButton.setVisible (true);
    highBandButton.setVisible (true);
    lowAmountSlider.setVisible (true);
    midAmountSlider.setVisible (true);
    highAmountSlider.setVisible (true);
    sensitivitySlider.setVisible (true);

    deEsserEnableButton.setVisible (true);
    for (auto* label : { &deEsserShFrequencyLabel, &deEsserShThresholdLabel, &deEsserShRangeLabel,
                         &deEsserSFrequencyLabel, &deEsserSThresholdLabel, &deEsserSRangeLabel })
        label->setVisible (true);
    for (auto* slider : { &deEsserShFrequencySlider, &deEsserShThresholdSlider, &deEsserShRangeSlider,
                          &deEsserSFrequencySlider, &deEsserSThresholdSlider, &deEsserSRangeSlider })
        slider->setVisible (true);

    compressorEnableButton.setVisible (true);
    for (auto* label : { &fetInputLabel, &fetOutputLabel, &fetAttackLabel, &fetReleaseLabel })
        label->setVisible (true);
    for (auto* slider : { &fetInputSlider, &fetOutputSlider, &fetAttackSlider, &fetReleaseSlider })
        slider->setVisible (true);
    for (auto* button : { &ratio4Button, &ratio8Button, &ratio12Button, &ratio20Button })
        button->setVisible (true);
    compressorMeter.setVisible (true);

    equalizerEnableButton.setVisible (true);
    for (auto* label : { &eqLowFrequencyLabel, &eqLowGainLabel, &eqMidFrequencyLabel,
                         &eqMidGainLabel, &eqMidQLabel, &eqHighFrequencyLabel, &eqHighGainLabel })
        label->setVisible (true);
    for (auto* slider : { &eqLowFrequencySlider, &eqLowGainSlider, &eqMidFrequencySlider,
                          &eqMidGainSlider, &eqMidQSlider, &eqHighFrequencySlider, &eqHighGainSlider })
        slider->setVisible (true);

    saturationEnableButton.setVisible (true);
    tubeModeButton.setVisible (true);
    tapeModeButton.setVisible (true);
    for (auto* label : { &saturationDriveLabel, &saturationToneLabel, &saturationMixLabel, &saturationOutputLabel })
        label->setVisible (true);
    for (auto* slider : { &saturationDriveSlider, &saturationToneSlider, &saturationMixSlider, &saturationOutputSlider })
        slider->setVisible (true);

    transientEnableButton.setVisible (true);
    for (auto* label : { &transientLowAttackLabel, &transientLowSustainLabel,
                         &transientHighAttackLabel, &transientHighSustainLabel })
        label->setVisible (true);
    for (auto* slider : { &transientLowAttackSlider, &transientLowSustainSlider,
                          &transientHighAttackSlider, &transientHighSustainSlider })
        slider->setVisible (true);
    transientCrossoverLabel.setVisible (false);
    transientCrossoverSlider.setVisible (false);

    repaint();
}


// ============================================================
// EDITOR BACKGROUND
// ============================================================

void VOX_COREAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    juce::ColourGradient bg (juce::Colour (0xff050a12), 0.0f, 0.0f,
                             juce::Colour (0xff010309), bounds.getRight(), bounds.getBottom(), false);
    g.setGradientFill (bg);
    g.fillAll();

    // A restrained cold glow behind the glass panels, not a bright neon wallpaper.
    juce::ColourGradient halo (juce::Colour (0xff1a6078).withAlpha (0.11f),
                               bounds.getCentreX(), 135.0f,
                               juce::Colour (0xff1a6078).withAlpha (0.0f),
                               bounds.getCentreX(), 520.0f, true);
    g.setGradientFill (halo);
    g.fillRect (bounds);

    // Fine chassis grain creates material texture while keeping all controls readable.
    for (int y = 2; y < getHeight(); y += 4)
    {
        g.setColour (juce::Colour (0xffa7c0cd).withAlpha ((y % 12 == 0) ? 0.014f : 0.006f));
        g.drawHorizontalLine (y, 0.0f, bounds.getRight());
    }

    // Subsurface PCB traces: asymmetric, low-contrast geometry gives the chassis depth.
    g.saveState();
    g.reduceClipRegion (getLocalBounds());
    const auto trace = juce::Colour (0xff4fc4ce);
    for (int side = 0; side < 2; ++side)
    {
        const float sx = side == 0 ? 8.0f : bounds.getRight() - 8.0f;
        for (int lane = 0; lane < 5; ++lane)
        {
            const float y = 104.0f + static_cast<float> (lane) * 142.0f;
            juce::Path circuit;
            circuit.startNewSubPath (sx, y);
            circuit.lineTo (side == 0 ? 42.0f : bounds.getRight() - 42.0f, y);
            circuit.lineTo (side == 0 ? 54.0f : bounds.getRight() - 54.0f, y + 12.0f);
            circuit.lineTo (side == 0 ? 54.0f : bounds.getRight() - 54.0f, y + 46.0f);
            g.setColour (trace.withAlpha (0.055f));
            g.strokePath (circuit, juce::PathStrokeType (0.8f));
            g.setColour (trace.withAlpha (0.11f));
            g.fillEllipse ((side == 0 ? 50.0f : bounds.getRight() - 58.0f), y + 42.0f, 5.0f, 5.0f);
        }
    }
    for (int x = 270; x < 1450; x += 196)
    {
        g.setColour (juce::Colour (0xff7acbd1).withAlpha (0.035f));
        g.drawVerticalLine (x, 286.0f, 862.0f);
        g.fillEllipse (static_cast<float> (x) - 1.5f, 280.0f, 3.0f, 3.0f);
    }
    g.restoreState();

    // Main header rail.
    drawBrushedMetalPlate (g, { 16.0f, 12.0f, 1468.0f, 52.0f },
                           juce::Colour (0xff172733), juce::Colour (0xff050a11), 12.0f, false);
    juce::Path headerEnergy;
    headerEnergy.startNewSubPath (24.0f, 54.0f);
    headerEnergy.cubicTo (220.0f, 48.0f, 280.0f, 62.0f, 420.0f, 54.0f);
    headerEnergy.cubicTo (620.0f, 42.0f, 760.0f, 62.0f, 930.0f, 53.0f);
    headerEnergy.cubicTo (1120.0f, 44.0f, 1280.0f, 60.0f, 1470.0f, 52.0f);
    strokeNeonPath (g, headerEnergy, juce::Colour (0xff36dce8).withAlpha (0.48f), 0.65f);
    g.setColour (juce::Colour (0xffa1d9e6).withAlpha (0.18f));
    g.drawLine (28.0f, 57.0f, 1470.0f, 57.0f, 0.8f);
    g.setColour (accent.withAlpha (0.75f));
    g.fillRoundedRectangle (28.0f, 57.0f, 118.0f, 1.8f, 0.9f);
    // Keep the header intentionally quiet: the product name is the only headline.

    // Compact adaptive Mouth Cleanup tile sits before the shared analyzer.
    drawBrushedMetalPlate (g, { 220.0f, 74.0f, 200.0f, 218.0f },
                           juce::Colour (0xff14212c), juce::Colour (0xff03080f), 12.0f, false);
    drawControlDeck (g, { 224.0f, 78.0f, 192.0f, 210.0f }, juce::Colour (0xff59c4cf), 10.0f);
    g.setColour (juce::Colour (0xffb7dce0));
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("MOUTH CLEANUP", 232, 83, 176, 18, juce::Justification::centred);

    // Shared live analyzer: signal, Suppressor reduction, De-Esser thresholds and EQ curve.
    drawBrushedMetalPlate (g, { 16.0f, 74.0f, 1468.0f, 198.0f },
                           juce::Colour (0xff14212c), juce::Colour (0xff03080f), 12.0f, false);

    // Six simultaneous processing cards.
    const float cardY = 284.0f;
    const float cardH = 584.0f;
    const struct Card { float x, w; juce::Colour colour; int fadeIndex; } cards[] = {
        { 16.0f, 216.0f, suppressorAccent, 0 },
        { 240.0f, 236.0f, deEsserAccent, 1 },
        { 484.0f, 260.0f, compressorAccent, 2 },
        { 752.0f, 240.0f, eqAccent, 3 },
        { 1000.0f, 216.0f, saturationAccent, 4 },
        { 1224.0f, 260.0f, transientAccent, 5 }
    };
    for (const auto& card : cards)
    {
        drawBrushedMetalPlate (g, { card.x, cardY, card.w, cardH },
                               juce::Colour (0xff17242e), juce::Colour (0xff03070d), 13.0f, false);
        drawControlDeck (g, { card.x + 1.5f, cardY + 1.5f, card.w - 3.0f, 50.0f },
                         card.colour, 11.0f);
        // A quiet machined perimeter replaces the full neon outline.
        g.setColour (juce::Colour (0xffa8bac2).withAlpha (0.11f));
        g.drawRoundedRectangle (juce::Rectangle<float> (card.x + 1.0f, cardY + 1.0f,
                                  card.w - 2.0f, cardH - 2.0f), 13.0f, 0.75f);
        g.setColour (card.colour.withAlpha (0.22f * moduleVisualFade[static_cast<size_t> (card.fadeIndex)]));
        g.fillRoundedRectangle (card.x + 14.0f, cardY + 48.0f, 34.0f, 1.2f, 0.6f);
        const float darken = 0.48f * (1.0f - moduleVisualFade[static_cast<size_t> (card.fadeIndex)]);
        if (darken > 0.001f)
        {
            g.setColour (juce::Colours::black.withAlpha (darken));
            g.fillRoundedRectangle (card.x, cardY, card.w, cardH, 13.0f);
        }
    }

    const auto title = [&] (float x, float width, const juce::String& text, int fadeIndex)
    {
        g.setColour (textMain.withAlpha (0.58f + 0.42f * moduleVisualFade[static_cast<size_t> (fadeIndex)]));
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (text, juce::Rectangle<float> (x + 13.0f, cardY + 11.0f, width - 68.0f, 26.0f),
                    juce::Justification::centredLeft, true);
    };
    title (16.0f, 216.0f, "SUPPRESSOR", 0);
    title (240.0f, 236.0f, "DE-ESSER", 1);
    title (484.0f, 260.0f, "FET COMPRESSOR", 2);
    title (752.0f, 240.0f, "ANALOG EQ", 3);
    title (1000.0f, 216.0f, "SATURATION", 4);
    title (1224.0f, 260.0f, "TRANSIENT SHAPER", 5);

    // CORE is the visual anchor: a dedicated ignition chamber with restrained energy traces.
    drawBrushedMetalPlate (g, { 16.0f, 66.0f, 190.0f, 226.0f },
                           juce::Colour (0xff10212a), juce::Colour (0xff03080e), 16.0f, false);
    drawControlDeck (g, { 20.0f, 70.0f, 182.0f, 218.0f }, juce::Colour (0xff8a9ba2), 13.0f);
    const float coreAmount = static_cast<float> (coreMixSlider.getValue()) * 0.01f;
    const auto coreHeat = coreHeatColour (coreAmount);
    const float coreGlow = 0.025f + 0.30f * coreAmount;
    juce::ColourGradient coreAtmosphere (coreHeat.withAlpha (coreGlow), 111.0f, 184.0f,
                                         coreHeat.withAlpha (0.0f), 111.0f, 292.0f, true);
    g.setGradientFill (coreAtmosphere);
    g.fillEllipse (35.0f, 104.0f, 150.0f, 170.0f);
    g.setColour (textMain);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText ("CORE", 34, 91, 154, 24, juce::Justification::centred);
    g.setColour (textMuted);
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawText ("0", 37, 238, 20, 12, juce::Justification::centredLeft);
    g.drawText ("100", 164, 238, 30, 12, juce::Justification::centredRight);
    g.setColour (coreHeat.withAlpha (0.24f + 0.72f * coreAmount));
    g.fillRoundedRectangle (77.0f, 121.0f, 68.0f, 1.4f, 0.7f);
    g.setColour (juce::Colour (0xffa4cbd0).withAlpha (0.16f));
    juce::Path coreGuideArc;
    coreGuideArc.addArc (46.0f, 115.0f, 130.0f, 130.0f,
                         juce::MathConstants<float>::pi * 0.78f,
                         juce::MathConstants<float>::pi * 2.22f,
                         true);
    g.strokePath (coreGuideArc, juce::PathStrokeType (0.8f));
    g.setColour (coreHeat.withAlpha (0.06f + 0.22f * coreAmount));
    g.drawLine (31.0f, 266.0f, 191.0f, 266.0f, 0.7f);

    // Suppressor: enabled band selectors and clear LOW / MID / HIGH / SENS controls.
    for (int i = 0; i < 3; ++i)
    {
        const float bx = 30.0f + static_cast<float> (i) * 63.0f;
        g.setColour (textMuted);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (i == 0 ? "LOW" : (i == 1 ? "MID" : "HIGH"),
                    juce::Rectangle<float> (bx - 2.0f, 337.0f, 56.0f, 12.0f),
                    juce::Justification::centred);
    }
    drawControlDeck (g, { 27.0f, 355.0f, 194.0f, 493.0f }, suppressorAccent, 10.0f);

    // De-Esser: two separate detector lanes with individual controls.
    drawControlDeck (g, { 248.0f, 342.0f, 220.0f, 238.0f }, shBandAccent, 9.0f);
    drawControlDeck (g, { 248.0f, 590.0f, 220.0f, 258.0f }, sBandAccent, 9.0f);
    g.setColour (shBandAccent);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (juce::String::fromUTF8 ("\xD0\xA8"), 260, 348, 28, 18, juce::Justification::centredLeft);
    g.setColour (sBandAccent);
    g.drawText (juce::String::fromUTF8 ("\xD0\xA1"), 260, 596, 28, 18, juce::Justification::centredLeft);

    // Compressor: a correctly proportioned horizontal GR instrument and four controls on one baseline.
    drawControlDeck (g, { 494.0f, 342.0f, 240.0f, 210.0f }, compressorAccent, 10.0f);
    drawControlDeck (g, { 494.0f, 559.0f, 240.0f, 152.0f }, compressorAccent, 10.0f);
    drawControlDeck (g, { 494.0f, 728.0f, 240.0f, 55.0f }, compressorAccent, 10.0f);
    g.setColour (textMuted);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("RATIO", 499, 733, 46, 16, juce::Justification::centredLeft);

    // EQ: three compact but distinct band groups; full live response remains in the analyzer above.
    drawControlDeck (g, { 760.0f, 342.0f, 224.0f, 151.0f }, accent, 9.0f);
    drawControlDeck (g, { 760.0f, 502.0f, 224.0f, 168.0f }, compressorAccent, 9.0f);
    drawControlDeck (g, { 760.0f, 679.0f, 224.0f, 169.0f }, eqAccent, 9.0f);
    g.setColour (accent);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText ("LOW", 770, 347, 44, 16, juce::Justification::centredLeft);
    g.setColour (compressorAccent);
    g.drawText ("MID", 770, 507, 44, 16, juce::Justification::centredLeft);
    g.setColour (eqAccent);
    g.drawText ("HIGH", 770, 684, 50, 16, juce::Justification::centredLeft);

    // Saturation: clickable tube / cassette illustrations remain the actual mode selectors.
    drawControlDeck (g, { 1010.0f, 343.0f, 94.0f, 126.0f }, saturationAccent, 9.0f);
    drawControlDeck (g, { 1110.0f, 343.0f, 94.0f, 126.0f }, lowCutAccent, 9.0f);
    drawTubeIllustration (g, { 1010.0f, 343.0f, 94.0f, 126.0f }, saturationAccent,
                          tubeModeButton.getToggleState());
    drawCassetteIllustration (g, { 1110.0f, 343.0f, 94.0f, 126.0f }, lowCutAccent,
                              tapeModeButton.getToggleState());
    g.setColour (tubeModeButton.getToggleState() ? accent : textSoft);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText ("TUBE", 1010, 452, 94, 15, juce::Justification::centred);
    g.setColour (tapeModeButton.getToggleState() ? accent : textSoft);
    g.drawText ("TAPE", 1110, 452, 94, 15, juce::Justification::centred);
    drawControlDeck (g, { 1008.0f, 482.0f, 200.0f, 366.0f }, saturationAccent, 10.0f);

    // Transient Shaper: LOW / HIGH bipolar controls with neutral zero clearly marked on every knob.
    drawControlDeck (g, { 1232.0f, 342.0f, 244.0f, 244.0f }, transientAccent, 10.0f);
    drawControlDeck (g, { 1232.0f, 594.0f, 244.0f, 254.0f }, transientAccent, 10.0f);
    g.setColour (transientAccent);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText ("LOW BAND", 1244, 348, 100, 18, juce::Justification::centredLeft);
    g.drawText ("HIGH BAND", 1244, 600, 110, 18, juce::Justification::centredLeft);

    // A quiet signal-flow hairline closes the control surface without a redundant text footer.
    g.setColour (accent.withAlpha (0.18f));
    g.drawLine (24.0f, 876.0f, 1476.0f, 876.0f, 0.8f);
}


void VOX_COREAudioProcessorEditor::resized()
{
    // All modules stay visible at once. The shared analyzer is above the control row.
    brandLabel.setBounds (30, 18, 170, 38);
    lowCutFrequencyLabel.setBounds (1350, 22, 76, 26);
    lowCutEnableButton.setBounds (1426, 20, 42, 30);
    lowCutFrequencySlider.setBounds (0, 0, 0, 0);
    lowCutSlopeBox.setBounds (0, 0, 0, 0);

    for (auto* tab : { &lowCutTab, &suppressorTab, &deEsserTab, &compressorTab,
                       &equalizerTab, &saturationTab, &transientTab })
        tab->setBounds (0, 0, 0, 0);

    // One analyzer reader feeds a unified full-range display with all module overlays.
    spectrumDisplay.setBounds (430, 74, 1054, 218);

    mouthClickLabel.setBounds (228, 105, 88, 16);
    mouthBreathLabel.setBounds (324, 105, 88, 16);
    mouthClickSlider.setBounds (226, 123, 92, 112);
    mouthBreathSlider.setBounds (322, 123, 92, 112);
    mouthLearnButton.setBounds (270, 250, 100, 28);

    // Power switches align in the module title bars.
    suppressorEnableButton.setBounds (184, 296, 36, 27);
    deEsserEnableButton.setBounds (440, 296, 36, 27);
    compressorEnableButton.setBounds (702, 296, 36, 27);
    equalizerEnableButton.setBounds (946, 296, 36, 27);
    saturationEnableButton.setBounds (1164, 296, 36, 27);
    transientEnableButton.setBounds (1440, 296, 36, 27);
    coreMixSlider.setBounds (48, 126, 126, 132);

    // Suppressor band toggles and four balanced controls.
    lowBandButton.setBounds (32, 351, 52, 23);
    midBandButton.setBounds (95, 351, 52, 23);
    highBandButton.setBounds (158, 351, 52, 23);
    lowAmountSlider.setBounds (30, 386, 90, 132);
    midAmountSlider.setBounds (126, 386, 90, 132);
    lowBandLabel.setBounds (29, 520, 92, 22);
    midBandLabel.setBounds (125, 520, 92, 22);
    highAmountSlider.setBounds (30, 582, 90, 132);
    sensitivitySlider.setBounds (126, 582, 90, 132);
    highBandLabel.setBounds (29, 716, 92, 22);
    sensitivityLabel.setBounds (125, 716, 92, 22);

    // De-Esser: SH and S zones, three matched controls each.
    juce::Slider* shSliders[] = { &deEsserShFrequencySlider, &deEsserShThresholdSlider, &deEsserShRangeSlider };
    juce::Label* shLabels[] = { &deEsserShFrequencyLabel, &deEsserShThresholdLabel, &deEsserShRangeLabel };
    juce::Slider* sSliders[] = { &deEsserSFrequencySlider, &deEsserSThresholdSlider, &deEsserSRangeSlider };
    juce::Label* sLabels[] = { &deEsserSFrequencyLabel, &deEsserSThresholdLabel, &deEsserSRangeLabel };
    for (int i = 0; i < 3; ++i)
    {
        const int x = 250 + i * 72;
        shSliders[i]->setBounds (x, 375, 70, 126);
        shLabels[i]->setBounds (x - 1, 502, 72, 22);
        sSliders[i]->setBounds (x, 623, 70, 126);
        sLabels[i]->setBounds (x - 1, 750, 72, 22);
    }

    // CLA-style compressor: wide analog meter first, four knobs on one baseline, ratio keys below.
    compressorMeter.setBounds (494, 342, 240, 210);
    juce::Slider* fetSliders[] = { &fetInputSlider, &fetOutputSlider, &fetAttackSlider, &fetReleaseSlider };
    juce::Label* fetLabels[] = { &fetInputLabel, &fetOutputLabel, &fetAttackLabel, &fetReleaseLabel };
    for (int i = 0; i < 4; ++i)
    {
        const int x = 496 + i * 60;
        fetSliders[i]->setBounds (x, 562, 58, 124);
        fetLabels[i]->setBounds (x - 1, 687, 60, 22);
    }
    const int ratioX = 497;
    const int ratioY = 742;
    const int ratioW = 56;
    const int ratioH = 34;
    const int ratioGap = 2;
    ratio4Button.setBounds (ratioX, ratioY, ratioW, ratioH);
    ratio8Button.setBounds (ratioX + ratioW + ratioGap, ratioY, ratioW, ratioH);
    ratio12Button.setBounds (ratioX + 2 * (ratioW + ratioGap), ratioY, ratioW, ratioH);
    ratio20Button.setBounds (ratioX + 3 * (ratioW + ratioGap), ratioY, ratioW, ratioH);

    // EQ: low shelf, mid bell and high shelf form three stacked, readable groups.
    eqLowFrequencySlider.setBounds (765, 365, 101, 105);
    eqLowGainSlider.setBounds (872, 365, 101, 105);
    eqLowFrequencyLabel.setBounds (764, 470, 103, 20);
    eqLowGainLabel.setBounds (871, 470, 103, 20);

    eqMidFrequencySlider.setBounds (763, 527, 72, 112);
    eqMidGainSlider.setBounds (837, 527, 72, 112);
    eqMidQSlider.setBounds (911, 527, 72, 112);
    eqMidFrequencyLabel.setBounds (762, 640, 74, 20);
    eqMidGainLabel.setBounds (836, 640, 74, 20);
    eqMidQLabel.setBounds (910, 640, 74, 20);

    eqHighFrequencySlider.setBounds (765, 702, 101, 112);
    eqHighGainSlider.setBounds (872, 702, 101, 112);
    eqHighFrequencyLabel.setBounds (764, 815, 103, 20);
    eqHighGainLabel.setBounds (871, 815, 103, 20);

    // Saturation: image tiles remain the click targets for Tube and Tape.
    tubeModeButton.setBounds (1010, 343, 94, 126);
    tapeModeButton.setBounds (1110, 343, 94, 126);
    saturationDriveSlider.setBounds (1012, 500, 94, 126);
    saturationToneSlider.setBounds (1110, 500, 94, 126);
    saturationDriveLabel.setBounds (1011, 627, 96, 20);
    saturationToneLabel.setBounds (1109, 627, 96, 20);
    saturationMixSlider.setBounds (1012, 672, 94, 126);
    saturationOutputSlider.setBounds (1110, 672, 94, 126);
    saturationMixLabel.setBounds (1011, 799, 96, 20);
    saturationOutputLabel.setBounds (1109, 799, 96, 20);

    // Transient Shaper is bipolar around zero; no crossover control is exposed.
    transientLowAttackSlider.setBounds (1240, 374, 108, 132);
    transientLowSustainSlider.setBounds (1354, 374, 108, 132);
    transientLowAttackLabel.setBounds (1239, 507, 110, 22);
    transientLowSustainLabel.setBounds (1353, 507, 110, 22);
    transientHighAttackSlider.setBounds (1240, 632, 108, 132);
    transientHighSustainSlider.setBounds (1354, 632, 108, 132);
    transientHighAttackLabel.setBounds (1239, 765, 110, 22);
    transientHighSustainLabel.setBounds (1353, 765, 110, 22);
    transientCrossoverSlider.setBounds (0, 0, 0, 0);
    transientCrossoverLabel.setBounds (0, 0, 0, 0);
}


