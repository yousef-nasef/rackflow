#pragma once

#include <JuceHeader.h>
#include "ui/RackLookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace rackflow
{

class LevelMeterComponent : public juce::Component
{
public:
    LevelMeterComponent() = default;

    void updateLevels (float newPeakL, float newPeakR) noexcept
    {
        const float decay = 0.84f;
        const float clampedL = juce::jlimit (0.0f, 1.5f, std::isfinite (newPeakL) ? newPeakL : 0.0f);
        const float clampedR = juce::jlimit (0.0f, 1.5f, std::isfinite (newPeakR) ? newPeakR : 0.0f);

        const float prevL = levelL;
        const float prevR = levelR;

        levelL = (clampedL > levelL) ? clampedL : (levelL * decay);
        levelR = (clampedR > levelR) ? clampedR : (levelR * decay);

        if (levelL < 0.002f) levelL = 0.0f;
        if (levelR < 0.002f) levelR = 0.0f;

        if (clampedL >= 0.999f || clampedR >= 0.999f)
            clipHoldFrames = 36;
        else if (clipHoldFrames > 0)
            --clipHoldFrames;

        if (std::abs (prevL - levelL) > 0.002f || std::abs (prevR - levelR) > 0.002f || clipHoldFrames > 0)
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const float gap = 2.0f;
        const float barW = (bounds.getWidth() - gap) * 0.5f;
        const float clipH = 3.0f;
        const float barH = juce::jmax (4.0f, bounds.getHeight() - clipH - 2.0f);
        const float topY = bounds.getY() + clipH + 2.0f;

        // Clip LED strip at top
        g.setColour (clipHoldFrames > 0 ? Colors::meterRed : Colors::trackBg);
        g.fillRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), clipH, 1.0f);

        drawChannel (g, { bounds.getX(), topY, barW, barH }, levelL);
        drawChannel (g, { bounds.getX() + barW + gap, topY, barW, barH }, levelR);
    }

private:
    static float linearToMeterNorm (float linear) noexcept
    {
        if (linear <= 0.0005f)
            return 0.0f;
        const float db = juce::Decibels::gainToDecibels (linear, -60.0f);
        return juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f);
    }

    static void drawChannel (juce::Graphics& g, juce::Rectangle<float> r, float level)
    {
        g.setColour (Colors::trackBg);
        g.fillRoundedRectangle (r, 1.5f);

        const float norm = linearToMeterNorm (level);
        if (norm <= 0.001f)
            return;

        const float fillH = r.getHeight() * norm;
        juce::Rectangle<float> fillRect (r.getX(), r.getBottom() - fillH, r.getWidth(), fillH);

        juce::ColourGradient grad (Colors::meterRed, r.getX(), r.getY(),
                                   Colors::meterGreen, r.getX(), r.getBottom(), false);
        grad.addColour (0.28, Colors::meterAmber);
        grad.addColour (0.55, Colors::meterGreen);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (fillRect, 1.5f);
    }

    float levelL = 0.0f;
    float levelR = 0.0f;
    int clipHoldFrames = 0;
};

} // namespace rackflow
