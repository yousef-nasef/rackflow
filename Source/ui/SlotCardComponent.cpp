#include "ui/SlotCardComponent.h"

namespace rackflow
{

SlotCardComponent::SlotCardComponent (uint64_t slotIdIn, int indexIn)
    : slotId (slotIdIn), slotIndex (indexIn)
{
    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setButtonText (juce::CharPointer_UTF8 ("\xe2\x8f\xbb")); // ⏻
    bypassBtn.setColour (juce::TextButton::buttonColourId, Colors::accentDim);
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, Colors::cardBypassed);
    bypassBtn.setColour (juce::TextButton::textColourOffId, Colors::accent);
    bypassBtn.setColour (juce::TextButton::textColourOnId, Colors::textMuted);
    bypassBtn.setTooltip ("Power / Bypass slot");
    bypassBtn.onClick = [this]
    {
        if (onBypassChanged)
            onBypassChanged (slotId, bypassBtn.getToggleState());
    };
    addAndMakeVisible (bypassBtn);

    uiBtn.setColour (juce::TextButton::buttonColourId, Colors::trackBg);
    uiBtn.setColour (juce::TextButton::buttonOnColourId, Colors::accentDim);
    uiBtn.setColour (juce::TextButton::textColourOffId, Colors::textSecondary);
    uiBtn.setColour (juce::TextButton::textColourOnId, Colors::accent);
    uiBtn.setTooltip ("Open / focus plugin UI window");
    uiBtn.onClick = [this]
    {
        if (onToggleWindow)
            onToggleWindow (slotId);
    };
    addAndMakeVisible (uiBtn);

    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);

    configureKnob (inGainSlider, inGainLabel, "IN", true, 0.0);
    configureKnob (mixSlider, mixLabel, "MIX", false, 1.0);
    configureKnob (outGainSlider, outGainLabel, "OUT", true, 0.0);

    inGainSlider.setRange (Params::kMinGainDb, Params::kMaxGainDb, 0.1);
    inGainSlider.setTextValueSuffix (" dB");
    inGainSlider.onValueChange = [this]
    {
        if (onInputGainChanged)
            onInputGainChanged (slotId, static_cast<float> (inGainSlider.getValue()));
    };

    mixSlider.setRange (Params::kMinMix, Params::kMaxMix, 0.005);
    mixSlider.textFromValueFunction = [] (double v)
    {
        return juce::String (juce::roundToInt (v * 100.0)) + "%";
    };
    mixSlider.valueFromTextFunction = [] (const juce::String& t)
    {
        return t.trim().upToFirstOccurrenceOf ("%", false, false).getDoubleValue() / 100.0;
    };
    mixSlider.onValueChange = [this]
    {
        if (onMixChanged)
            onMixChanged (slotId, static_cast<float> (mixSlider.getValue()));
    };

    outGainSlider.setRange (Params::kMinGainDb, Params::kMaxGainDb, 0.1);
    outGainSlider.setTextValueSuffix (" dB");
    outGainSlider.onValueChange = [this]
    {
        if (onOutputGainChanged)
            onOutputGainChanged (slotId, static_cast<float> (outGainSlider.getValue()));
    };

    muteBtn.setClickingTogglesState (true);
    muteBtn.setColour (juce::TextButton::buttonColourId, Colors::trackBg);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, Colors::muteRed);
    muteBtn.setColour (juce::TextButton::textColourOffId, Colors::textSecondary);
    muteBtn.setColour (juce::TextButton::textColourOnId, Colors::textPrimary);
    muteBtn.setTooltip ("Mute slot");
    muteBtn.onClick = [this]
    {
        if (onMuteChanged)
            onMuteChanged (slotId, muteBtn.getToggleState());
    };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setColour (juce::TextButton::buttonColourId, Colors::trackBg);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, Colors::soloAmber);
    soloBtn.setColour (juce::TextButton::textColourOffId, Colors::textSecondary);
    soloBtn.setColour (juce::TextButton::textColourOnId, Colors::canvas);
    soloBtn.setTooltip ("Solo slot (temporarily bypasses non-soloed slots)");
    soloBtn.onClick = [this]
    {
        if (onSoloChanged)
            onSoloChanged (slotId, soloBtn.getToggleState());
    };
    addAndMakeVisible (soloBtn);

    removeBtn.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    removeBtn.setColour (juce::TextButton::textColourOffId, Colors::textMuted);
    removeBtn.setTooltip ("Remove slot");
    removeBtn.onClick = [this]
    {
        if (onRemove)
            onRemove (slotId);
    };
    addAndMakeVisible (removeBtn);
}

void SlotCardComponent::configureKnob (juce::Slider& slider, juce::Label& label,
                                       const juce::String& name, bool bipolar, double defaultVal)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setPopupDisplayEnabled (true, true, getTopLevelComponent());
    slider.setDoubleClickReturnValue (true, defaultVal);
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);

    label.setText (name, juce::dontSendNotification);
    label.setFont (makeFont (9.5f, juce::Font::bold));
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, Colors::textMuted);
    addAndMakeVisible (label);
}

void SlotCardComponent::setSlotIndex (int idx)
{
    if (slotIndex != idx)
    {
        slotIndex = idx;
        repaint();
    }
}

void SlotCardComponent::applySnapshot (const SlotSnapshotInfo& info)
{
    const bool needsRepaint = (currentInfo.name != info.name
                               || currentInfo.manufacturer != info.manufacturer
                               || currentInfo.isMissing != info.isMissing
                               || currentInfo.bypassed != info.bypassed
                               || currentInfo.muted != info.muted
                               || currentInfo.soloed != info.soloed
                               || currentInfo.effectivelyBypassed != info.effectivelyBypassed
                               || currentInfo.hasOpenWindow != info.hasOpenWindow
                               || currentInfo.latencySamples != info.latencySamples);

    currentInfo = info;

    bypassBtn.setToggleState (info.bypassed, juce::dontSendNotification);
    muteBtn.setToggleState (info.muted, juce::dontSendNotification);
    soloBtn.setToggleState (info.soloed, juce::dontSendNotification);
    uiBtn.setToggleState (info.hasOpenWindow, juce::dontSendNotification);
    uiBtn.setEnabled (! info.isMissing);

    if (! inGainSlider.isMouseButtonDown())
        inGainSlider.setValue (info.inputGainDb, juce::dontSendNotification);
    if (! mixSlider.isMouseButtonDown())
        mixSlider.setValue (info.mix, juce::dontSendNotification);
    if (! outGainSlider.isMouseButtonDown())
        outGainSlider.setValue (info.outputGainDb, juce::dontSendNotification);

    if (needsRepaint)
        repaint();
}

void SlotCardComponent::updateMeters (const SlotMeterSnapshot& m)
{
    inMeter.updateLevels (m.inL, m.inR);
    outMeter.updateLevels (m.outL, m.outR);
}

void SlotCardComponent::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (0.5f, 1.0f);

    const bool dimmed = currentInfo.effectivelyBypassed || currentInfo.isMissing;
    auto bg = dimmed ? Colors::cardBypassed : (isHovered ? Colors::cardHover : Colors::cardBg);
    g.setColour (bg);
    g.fillRoundedRectangle (bounds, 8.0f);

    auto borderCol = Colors::border;
    if (currentInfo.isMissing)
        borderCol = Colors::muteRed.withAlpha (0.65f);
    else if (currentInfo.soloed)
        borderCol = Colors::soloAmber.withAlpha (0.85f);
    else if (currentInfo.hasOpenWindow)
        borderCol = Colors::accent.withAlpha (0.8f);
    else if (isHovered)
        borderCol = Colors::border.brighter (0.25f);

    g.setColour (borderCol);
    g.drawRoundedRectangle (bounds, 8.0f, currentInfo.soloed || currentInfo.hasOpenWindow ? 1.4f : 1.0f);

    // Active left accent bar
    if (! dimmed && ! currentInfo.muted)
    {
        g.setColour (currentInfo.soloed ? Colors::soloAmber : Colors::accent);
        g.fillRoundedRectangle (bounds.getX() + 1.5f, bounds.getY() + 12.0f, 3.0f, bounds.getHeight() - 24.0f, 1.5f);
    }

    // Drag handle grip dots (6 dots)
    const int hx = handleBounds.getX() + 8;
    const int hy = handleBounds.getCentreY() - 9;
    g.setColour (isHovered ? Colors::textSecondary : Colors::textMuted);
    for (int row = 0; row < 3; ++row)
    {
        for (int col = 0; col < 2; ++col)
            g.fillEllipse (static_cast<float> (hx + col * 5), static_cast<float> (hy + row * 7), 2.8f, 2.8f);
    }

    // Slot index number
    const juce::String idxText = juce::String (slotIndex + 1).paddedLeft ('0', 2);
    g.setColour (dimmed ? Colors::textMuted : Colors::textSecondary);
    g.setFont (makeFont (11.5f, juce::Font::bold));
    g.drawText (idxText, 26, 0, 24, getHeight(), juce::Justification::centred);

    // Plugin Title & Manufacturer
    if (! titleBounds.isEmpty())
    {
        const int ty = getHeight() / 2;
        g.setColour (currentInfo.isMissing ? Colors::muteRed : (dimmed ? Colors::textSecondary : Colors::textPrimary));
        g.setFont (makeFont (14.0f, juce::Font::bold));
        g.drawText (currentInfo.name, titleBounds.getX(), ty - 19, titleBounds.getWidth(), 20,
                    juce::Justification::centredLeft, true);

        juce::String sub;
        if (currentInfo.isMissing)
        {
            sub = "MISSING PLUGIN  •  State Preserved";
        }
        else
        {
            sub = currentInfo.manufacturer;
            if (currentInfo.latencySamples > 0)
                sub += (sub.isNotEmpty() ? "  •  " : "") + juce::String (currentInfo.latencySamples) + " spls";
        }
        g.setColour (currentInfo.isMissing ? Colors::muteRed.withAlpha (0.85f) : Colors::textMuted);
        g.setFont (makeFont (11.0f));
        g.drawText (sub, titleBounds.getX(), ty + 2, titleBounds.getWidth(), 16,
                    juce::Justification::centredLeft, true);
    }
}

void SlotCardComponent::resized()
{
    const int h = getHeight();
    const int cy = h / 2;

    handleBounds = { 4, 0, 22, h };

    int lx = 54;
    bypassBtn.setBounds (lx, cy - 14, 28, 28);
    lx += 36;

    // Right-to-left layout for fixed-width controls
    int rx = getWidth() - 8;

    rx -= 24;
    removeBtn.setBounds (rx, cy - 12, 24, 24);
    rx -= 6;

    rx -= 26;
    soloBtn.setBounds (rx, cy - 13, 26, 26);
    rx -= 4;

    rx -= 26;
    muteBtn.setBounds (rx, cy - 13, 26, 26);
    rx -= 10;

    auto placeKnob = [&] (juce::Slider& s, juce::Label& l)
    {
        const int kw = 44;
        rx -= kw;
        s.setBounds (rx, 8, kw, 42);
        l.setBounds (rx, 50, kw, 14);
        rx -= 4;
    };

    placeKnob (outGainSlider, outGainLabel);
    placeKnob (mixSlider, mixLabel);
    placeKnob (inGainSlider, inGainLabel);

    rx -= 8;
    rx -= 11;
    outMeter.setBounds (rx, 14, 11, h - 28);
    rx -= 5;
    rx -= 11;
    inMeter.setBounds (rx, 14, 11, h - 28);
    rx -= 12;

    rx -= 34;
    uiBtn.setBounds (rx, cy - 13, 34, 26);
    rx -= 10;

    titleBounds = { lx, 6, juce::jmax (40, rx - lx), h - 12 };
}

void SlotCardComponent::mouseEnter (const juce::MouseEvent&)
{
    isHovered = true;
    repaint();
}

void SlotCardComponent::mouseExit (const juce::MouseEvent&)
{
    isHovered = false;
    repaint();
}

void SlotCardComponent::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }

    draggingHandle = handleBounds.contains (e.getPosition());

    if (! draggingHandle && titleBounds.contains (e.getPosition()) && ! currentInfo.isMissing)
    {
        if (onToggleWindow)
            onToggleWindow (slotId);
    }
}

void SlotCardComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingHandle || e.getDistanceFromDragStart() < 5)
        return;

    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        if (! container->isDragAndDropActive())
            container->startDragging ("MOVE_SLOT:" + juce::String (slotIndex), this);
    }
}

void SlotCardComponent::showContextMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, currentInfo.hasOpenWindow ? "Close Plugin UI" : "Open Plugin UI", ! currentInfo.isMissing);
    menu.addItem (2, "Duplicate Slot", ! currentInfo.isMissing);
    menu.addSeparator();
    menu.addItem (3, "Move Up", slotIndex > 0);
    menu.addItem (4, "Move Down");
    menu.addSeparator();
    menu.addItem (5, "Remove Slot");

    menu.showMenuAsync (juce::PopupMenu::Options(),
                        [this] (int res)
                        {
                            if (res == 1 && onToggleWindow) onToggleWindow (slotId);
                            else if (res == 2 && onDuplicate) onDuplicate (slotId);
                            else if (res == 3 && onMoveRelative) onMoveRelative (slotIndex, slotIndex - 1);
                            else if (res == 4 && onMoveRelative) onMoveRelative (slotIndex, slotIndex + 2);
                            else if (res == 5 && onRemove) onRemove (slotId);
                        });
}

} // namespace rackflow
