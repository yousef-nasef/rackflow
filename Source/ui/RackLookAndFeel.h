#pragma once

#include <JuceHeader.h>

namespace rackflow
{

namespace Colors
{
    inline const juce::Colour canvas        { 0xFF0F1116 };
    inline const juce::Colour headerBg      { 0xFF141821 };
    inline const juce::Colour sidebarBg     { 0xFF131720 };
    inline const juce::Colour cardBg        { 0xFF1A1E29 };
    inline const juce::Colour cardHover     { 0xFF1F2533 };
    inline const juce::Colour cardBypassed  { 0xFF151821 };
    inline const juce::Colour border        { 0xFF282F40 };
    inline const juce::Colour borderActive  { 0xFF38BDF8 };

    inline const juce::Colour textPrimary   { 0xFFF1F5F9 };
    inline const juce::Colour textSecondary { 0xFF94A3B8 };
    inline const juce::Colour textMuted     { 0xFF64748B };

    inline const juce::Colour accent        { 0xFF38BDF8 }; // Cyan
    inline const juce::Colour accentDim     { 0xFF0E3A4D };
    inline const juce::Colour soloAmber     { 0xFFF59E0B };
    inline const juce::Colour muteRed       { 0xFFEF4444 };
    inline const juce::Colour meterGreen    { 0xFF22C55E };
    inline const juce::Colour meterAmber    { 0xFFF59E0B };
    inline const juce::Colour meterRed      { 0xFFEF4444 };
    inline const juce::Colour trackBg       { 0xFF0B0D12 };
}

inline juce::Font makeFont (float height, int styleFlags = juce::Font::plain)
{
    return juce::Font (juce::FontOptions (height, styleFlags));
}

class RackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, Colors::canvas);
        setColour (juce::PopupMenu::backgroundColourId, Colors::cardBg);
        setColour (juce::PopupMenu::textColourId, Colors::textPrimary);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Colors::accentDim);
        setColour (juce::PopupMenu::highlightedTextColourId, Colors::textPrimary);
        setColour (juce::ComboBox::backgroundColourId, Colors::trackBg);
        setColour (juce::ComboBox::textColourId, Colors::textPrimary);
        setColour (juce::ComboBox::outlineColourId, Colors::border);
        setColour (juce::ComboBox::arrowColourId, Colors::textSecondary);
        setColour (juce::TextEditor::backgroundColourId, Colors::trackBg);
        setColour (juce::TextEditor::textColourId, Colors::textPrimary);
        setColour (juce::TextEditor::outlineColourId, Colors::border);
        setColour (juce::TextEditor::focusedOutlineColourId, Colors::accent);
        setColour (juce::TextEditor::highlightColourId, Colors::accentDim);
        setColour (juce::ListBox::backgroundColourId, Colors::sidebarBg);
        setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xFF334155));
        setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
        setColour (juce::AlertWindow::backgroundColourId, Colors::cardBg);
        setColour (juce::AlertWindow::textColourId, Colors::textPrimary);
        setColour (juce::AlertWindow::outlineColourId, Colors::border);
    }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPos,
                           const float rotaryStartAngle,
                           const float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        const float diameter = static_cast<float> (juce::jmin (width, height)) - 4.0f;
        const float radius = diameter * 0.5f;
        const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
        const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const bool enabled = slider.isEnabled();
        const bool isBipolar = slider.getProperties().getWithDefault ("bipolar", false);

        const float arcThickness = 2.6f;

        // Track background arc
        juce::Path track;
        track.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (Colors::trackBg.brighter (0.14f));
        g.strokePath (track, juce::PathStrokeType (arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active value arc
        const auto accentCol = enabled ? juce::Colour::fromString (
                                   slider.getProperties().getWithDefault ("accent", Colors::accent.toString()).toString())
                                       : Colors::textMuted.withAlpha (0.45f);

        juce::Path valueArc;
        if (isBipolar)
        {
            const float midAngle = (rotaryStartAngle + rotaryEndAngle) * 0.5f;
            if (std::abs (angle - midAngle) > 0.02f)
                valueArc.addCentredArc (cx, cy, radius, radius, 0.0f,
                                        juce::jmin (midAngle, angle),
                                        juce::jmax (midAngle, angle), true);
        }
        else if (sliderPos > 0.005f)
        {
            valueArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        }

        if (! valueArc.isEmpty())
        {
            g.setColour (accentCol);
            g.strokePath (valueArc, juce::PathStrokeType (arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Inner dial body
        const float innerR = radius - 3.6f;
        juce::ColourGradient grad (juce::Colour (0xFF283042), cx, cy - innerR,
                                   juce::Colour (0xFF151923), cx, cy + innerR, false);
        g.setGradientFill (grad);
        g.fillEllipse (cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);

        g.setColour (Colors::border.brighter (0.15f));
        g.drawEllipse (cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.0f);

        // Pointer notch
        juce::Path p;
        const float pLen = innerR * 0.62f;
        const float pW = 2.0f;
        p.addRoundedRectangle (-pW * 0.5f, -innerR + 2.0f, pW, pLen, 1.0f);
        p.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
        g.setColour (enabled ? Colors::textPrimary : Colors::textMuted);
        g.fillPath (p);
    }

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto base = backgroundColour;

        if (button.getToggleState())
            base = button.findColour (juce::TextButton::buttonOnColourId);
        else if (shouldDrawButtonAsDown)
            base = base.brighter (0.18f);
        else if (shouldDrawButtonAsHighlighted)
            base = base.brighter (0.1f);

        if (! button.isEnabled())
            base = base.withAlpha (0.45f);

        g.setColour (base);
        g.fillRoundedRectangle (bounds, 5.0f);

        const auto outline = button.getToggleState()
                                 ? base.brighter (0.35f)
                                 : (shouldDrawButtonAsHighlighted ? Colors::border.brighter (0.3f) : Colors::border);
        g.setColour (outline);
        g.drawRoundedRectangle (bounds, 5.0f, 1.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool,
                       int, int, int, int, juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        g.setColour (Colors::trackBg);
        g.fillRoundedRectangle (bounds, 5.0f);
        g.setColour (box.hasKeyboardFocus (true) ? Colors::accent : Colors::border);
        g.drawRoundedRectangle (bounds, 5.0f, 1.0f);

        // Chevron arrow
        const float arrowX = static_cast<float> (width) - 16.0f;
        const float arrowY = static_cast<float> (height) * 0.5f;
        juce::Path p;
        p.startNewSubPath (arrowX - 4.0f, arrowY - 2.0f);
        p.lineTo (arrowX, arrowY + 2.5f);
        p.lineTo (arrowX + 4.0f, arrowY - 2.0f);
        g.setColour (Colors::textSecondary);
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return makeFont (juce::jmin (12.5f, static_cast<float> (buttonHeight) * 0.52f), juce::Font::bold);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return makeFont (12.0f);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override
    {
        if (thumbSize <= 0)
            return;

        juce::Rectangle<int> thumbBounds;
        if (isScrollbarVertical)
            thumbBounds = { x + 2, thumbStartPosition, width - 4, thumbSize };
        else
            thumbBounds = { thumbStartPosition, y + 2, thumbSize, height - 4 };

        auto col = Colors::border.brighter (isMouseDown ? 0.55f : (isMouseOver ? 0.35f : 0.15f));
        g.setColour (col);
        g.fillRoundedRectangle (thumbBounds.toFloat(), 3.0f);
    }
};

} // namespace rackflow
