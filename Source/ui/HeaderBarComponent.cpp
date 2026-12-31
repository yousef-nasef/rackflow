#include "ui/HeaderBarComponent.h"

namespace rackflow
{

HeaderBarComponent::HeaderBarComponent (RackFlowAudioProcessor& proc)
    : processor (proc)
{
    presetBox.setTextWhenNothingSelected ("Rack Presets...");
    presetBox.onChange = [this] { handlePresetSelection(); };
    addAndMakeVisible (presetBox);

    auto styleHeaderBtn = [] (juce::TextButton& b, juce::Colour bg, juce::Colour onBg)
    {
        b.setColour (juce::TextButton::buttonColourId, bg);
        b.setColour (juce::TextButton::buttonOnColourId, onBg);
        b.setColour (juce::TextButton::textColourOffId, Colors::textPrimary);
        b.setColour (juce::TextButton::textColourOnId, Colors::textPrimary);
    };

    styleHeaderBtn (savePresetBtn, Colors::cardBg, Colors::accentDim);
    styleHeaderBtn (loadPresetBtn, Colors::cardBg, Colors::accentDim);
    styleHeaderBtn (clearBtn, Colors::cardBg, Colors::muteRed.withAlpha (0.4f));
    styleHeaderBtn (masterBypassBtn, Colors::cardBg, Colors::muteRed);
    styleHeaderBtn (browserToggleBtn, Colors::cardBg, Colors::accentDim);

    masterBypassBtn.setClickingTogglesState (true);
    browserToggleBtn.setClickingTogglesState (true);
    browserToggleBtn.setToggleState (true, juce::dontSendNotification);

    savePresetBtn.onClick = [this] { handleSavePreset(); };
    loadPresetBtn.onClick = [this] { handleLoadPresetFile(); };
    clearBtn.onClick = [this]
    {
        processor.clearAllSlots();
        presetBox.setSelectedId (0, juce::dontSendNotification);
        if (onToast) onToast ("Rack cleared", false);
    };
    browserToggleBtn.onClick = [this]
    {
        if (onBrowserToggled) onBrowserToggled();
    };

    addAndMakeVisible (savePresetBtn);
    addAndMakeVisible (loadPresetBtn);
    addAndMakeVisible (clearBtn);
    addAndMakeVisible (masterBypassBtn);
    addAndMakeVisible (browserToggleBtn);

    configureMiniKnob (masterInSlider, masterInLabel, "IN", true, " dB");
    configureMiniKnob (masterMixSlider, masterMixLabel, "MIX", false, "%");
    configureMiniKnob (masterOutSlider, masterOutLabel, "OUT", true, " dB");

    masterMixSlider.textFromValueFunction = [] (double v)
    {
        return juce::String (juce::roundToInt (v * 100.0)) + "%";
    };
    masterMixSlider.valueFromTextFunction = [] (const juce::String& t)
    {
        return t.trim().upToFirstOccurrenceOf ("%", false, false).getDoubleValue() / 100.0;
    };

    addAndMakeVisible (masterInMeter);
    addAndMakeVisible (masterOutMeter);

    inMeterLabel.setText ("I", juce::dontSendNotification);
    inMeterLabel.setFont (makeFont (9.0f, juce::Font::bold));
    inMeterLabel.setJustificationType (juce::Justification::centred);
    inMeterLabel.setColour (juce::Label::textColourId, Colors::textMuted);
    addAndMakeVisible (inMeterLabel);

    outMeterLabel.setText ("O", juce::dontSendNotification);
    outMeterLabel.setFont (makeFont (9.0f, juce::Font::bold));
    outMeterLabel.setJustificationType (juce::Justification::centred);
    outMeterLabel.setColour (juce::Label::textColourId, Colors::textMuted);
    addAndMakeVisible (outMeterLabel);

    auto& apvts = processor.getAPVTS();
    masterInAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, Params::kMasterInId, masterInSlider);
    masterMixAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, Params::kMasterMixId, masterMixSlider);
    masterOutAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, Params::kMasterOutId, masterOutSlider);
    masterBypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, Params::kMasterBypassId, masterBypassBtn);

    refreshPresetsDropdown();
}

void HeaderBarComponent::configureMiniKnob (juce::Slider& slider, juce::Label& label,
                                            const juce::String& text, bool isBipolar,
                                            const juce::String& suffix)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setPopupDisplayEnabled (true, true, this);
    slider.setTextValueSuffix (suffix);
    slider.setDoubleClickReturnValue (true, isBipolar ? 0.0 : 1.0);
    slider.getProperties().set ("bipolar", isBipolar);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setFont (makeFont (9.5f, juce::Font::bold));
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, Colors::textSecondary);
    addAndMakeVisible (label);
}

void HeaderBarComponent::paint (juce::Graphics& g)
{
    g.fillAll (Colors::headerBg);

    // Bottom hairline
    g.setColour (Colors::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, static_cast<float> (getWidth()));

    // Wordmark
    g.setColour (Colors::accent);
    g.fillRoundedRectangle (14.0f, 17.0f, 5.0f, 26.0f, 2.5f);

    g.setColour (Colors::textPrimary);
    g.setFont (makeFont (19.0f, juce::Font::bold));
    g.drawText ("RACKFLOW", 26, 11, 120, 24, juce::Justification::centredLeft);

    // Compact badge: slot count & latency
    const double latMs = (displayedSampleRate > 0.0)
                             ? (static_cast<double> (displayedLatencySamples) * 1000.0 / displayedSampleRate)
                             : 0.0;
    const juce::String stats = juce::String (displayedSlotCount)
                             + (displayedSlotCount == 1 ? " SLOT" : " SLOTS")
                             + "  •  "
                             + juce::String (latMs, 1) + " ms";
    g.setColour (Colors::textMuted);
    g.setFont (makeFont (10.5f, juce::Font::plain));
    g.drawText (stats, 26, 33, 140, 16, juce::Justification::centredLeft);
}

void HeaderBarComponent::resized()
{
    const int h = getHeight();
    const int midY = h / 2;

    // Right side: Browser toggle + Master meters + Master knobs + Master BYP
    int rx = getWidth() - 12;

    rx -= 72;
    browserToggleBtn.setBounds (rx, midY - 14, 72, 28);
    rx -= 12;

    rx -= 12;
    masterOutMeter.setBounds (rx, 10, 12, h - 28);
    outMeterLabel.setBounds (rx - 2, h - 17, 16, 13);
    rx -= 6;

    rx -= 12;
    masterInMeter.setBounds (rx, 10, 12, h - 28);
    inMeterLabel.setBounds (rx - 2, h - 17, 16, 13);
    rx -= 10;

    auto placeKnob = [&] (juce::Slider& s, juce::Label& l)
    {
        const int kw = 38;
        rx -= kw;
        s.setBounds (rx, 6, kw, 36);
        l.setBounds (rx, 41, kw, 13);
        rx -= 4;
    };

    placeKnob (masterOutSlider, masterOutLabel);
    placeKnob (masterMixSlider, masterMixLabel);
    placeKnob (masterInSlider, masterInLabel);

    rx -= 4;
    rx -= 42;
    masterBypassBtn.setBounds (rx, midY - 13, 42, 26);
    rx -= 14;

    // Center-left preset controls
    int lx = 172;
    const int rightLimit = juce::jmax (lx + 160, rx);
    const int avail = rightLimit - lx;

    const int btnW = 46;
    const int gap = 6;
    const int comboW = juce::jlimit (110, 220, avail - (btnW * 3 + gap * 3));

    presetBox.setBounds (lx, midY - 14, comboW, 28);
    lx += comboW + gap;
    savePresetBtn.setBounds (lx, midY - 14, btnW, 28);
    lx += btnW + gap;
    loadPresetBtn.setBounds (lx, midY - 14, btnW, 28);
    lx += btnW + gap;
    clearBtn.setBounds (lx, midY - 14, btnW, 28);
}

void HeaderBarComponent::refreshPresetsDropdown()
{
    presetBox.clear (juce::dontSendNotification);
    presetFiles.clear();

    auto dir = RackFlowAudioProcessor::getPresetsDirectory();
    auto files = dir.findChildFiles (juce::File::findFiles, false, "*.rfchain");
    files.sort();

    int selectedId = 0;
    const juce::String activeName = processor.getCurrentPresetName();

    for (int i = 0; i < files.size(); ++i)
    {
        presetFiles.add (files[i]);
        const int itemId = i + 1;
        const juce::String name = files[i].getFileNameWithoutExtension();
        presetBox.addItem (name, itemId);
        if (activeName.isNotEmpty() && name == activeName)
            selectedId = itemId;
    }

    if (selectedId > 0)
        presetBox.setSelectedId (selectedId, juce::dontSendNotification);
}

void HeaderBarComponent::updateStatus (int slotCount, int latencySamples, double sampleRate)
{
    if (displayedSlotCount != slotCount
        || displayedLatencySamples != latencySamples
        || std::abs (displayedSampleRate - sampleRate) > 1.0)
    {
        displayedSlotCount = slotCount;
        displayedLatencySamples = latencySamples;
        displayedSampleRate = sampleRate;
        repaint (0, 0, 175, getHeight());
    }
}

void HeaderBarComponent::updateMeters (const SlotMeterSnapshot& m)
{
    masterInMeter.updateLevels (m.inL, m.inR);
    masterOutMeter.updateLevels (m.outL, m.outR);
}

void HeaderBarComponent::setBrowserToggleState (bool isOpen)
{
    browserToggleBtn.setToggleState (isOpen, juce::dontSendNotification);
}

void HeaderBarComponent::handlePresetSelection()
{
    const int idx = presetBox.getSelectedId() - 1;
    if (! juce::isPositiveAndBelow (idx, presetFiles.size()))
        return;

    juce::String err;
    const bool ok = processor.loadChainPresetFromFile (presetFiles[idx], &err);
    if (onToast)
    {
        if (ok && err.isEmpty())
            onToast ("Loaded preset: " + presetFiles[idx].getFileNameWithoutExtension(), false);
        else if (ok)
            onToast (err, true);
        else
            onToast (err.isNotEmpty() ? err : "Failed to load preset", true);
    }
}

void HeaderBarComponent::handleSavePreset()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Save RackFlow Chain Preset",
        RackFlowAudioProcessor::getPresetsDirectory().getChildFile (
            processor.getCurrentPresetName().isNotEmpty() ? processor.getCurrentPresetName() + ".rfchain" : "MyChain.rfchain"),
        "*.rfchain");

    fileChooser->launchAsync (
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& chooser)
        {
            auto target = chooser.getResult();
            if (target == juce::File())
                return;

            juce::String err;
            if (processor.saveChainPresetToFile (target, &err))
            {
                processor.setCurrentPresetName (target.getFileNameWithoutExtension());
                refreshPresetsDropdown();
                if (onToast) onToast ("Saved preset: " + target.getFileNameWithoutExtension(), false);
            }
            else if (onToast)
            {
                onToast (err.isNotEmpty() ? err : "Save failed", true);
            }
        });
}

void HeaderBarComponent::handleLoadPresetFile()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load RackFlow Chain Preset",
        RackFlowAudioProcessor::getPresetsDirectory(),
        "*.rfchain");

    fileChooser->launchAsync (
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& chooser)
        {
            auto target = chooser.getResult();
            if (target == juce::File())
                return;

            juce::String err;
            if (processor.loadChainPresetFromFile (target, &err))
            {
                refreshPresetsDropdown();
                if (onToast)
                    onToast (err.isNotEmpty() ? err : ("Loaded preset: " + target.getFileNameWithoutExtension()),
                             err.isNotEmpty());
            }
            else if (onToast)
            {
                onToast (err.isNotEmpty() ? err : "Load failed", true);
            }
        });
}

} // namespace rackflow
