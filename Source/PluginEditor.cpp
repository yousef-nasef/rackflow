#include "PluginEditor.h"

RackFlowAudioProcessorEditor::RackFlowAudioProcessorEditor (RackFlowAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      headerBar (p),
      browser (p.getCatalog()),
      rackList (p)
{
    setLookAndFeel (&lookAndFeel);
    setWantsKeyboardFocus (true);

    headerBar.onBrowserToggled = [this]
    {
        browserVisible = ! browserVisible;
        headerBar.setBrowserToggleState (browserVisible);
        browser.setVisible (browserVisible);
        resized();
    };
    headerBar.onToast = [this] (const juce::String& msg, bool err) { showToast (msg, err); };
    addAndMakeVisible (headerBar);

    browser.onAddPlugin = [this] (const juce::PluginDescription& desc)
    {
        juce::String err;
        const uint64_t newId = audioProcessor.addPluginSlot (desc, -1, &err);
        if (newId == 0)
            showToast (err.isNotEmpty() ? err : ("Failed to load " + desc.name), true);
        else
            showToast ("Added " + desc.name, false);

        rackList.syncWithProcessor (true);
    };
    addAndMakeVisible (browser);

    rackList.onToast = [this] (const juce::String& msg, bool err) { showToast (msg, err); };
    addAndMakeVisible (rackList);

    audioProcessor.getCatalog().onScanFinished = [this] (bool completed, int foundCount, int failedCount)
    {
        if (completed)
        {
            juce::String msg = "Scan complete: " + juce::String (foundCount) + " VST3 plugin(s) found";
            if (failedCount > 0)
                msg += " (" + juce::String (failedCount) + " skipped/failed)";
            showToast (msg, failedCount > 0 && foundCount == 0);
        }
    };

    setResizable (true, true);
    setResizeLimits (820, 500, 1800, 1200);
    setSize (1040, 640);

    headerBar.updateStatus (audioProcessor.getSlotCount(),
                            audioProcessor.getReportedLatencySamples(),
                            audioProcessor.getCurrentSampleRateSafe());

    startTimerHz (30);
}

RackFlowAudioProcessorEditor::~RackFlowAudioProcessorEditor()
{
    stopTimer();
    audioProcessor.getCatalog().onScanFinished = nullptr;
    setLookAndFeel (nullptr);
}

void RackFlowAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (rackflow::Colors::canvas);
}

void RackFlowAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (toastFramesRemaining > 0 && toastMessage.isNotEmpty())
    {
        const float alpha = juce::jlimit (0.0f, 1.0f, static_cast<float> (toastFramesRemaining) / 18.0f);
        const int maxW = juce::jmin (480, getWidth() - 40);
        auto font = rackflow::makeFont (12.0f, juce::Font::bold);
        const int textW = juce::GlyphArrangement::getStringWidthInt (font, toastMessage);
        const int pillW = juce::jlimit (140, maxW, textW + 34);
        const int pillH = 30;
        const int px = (getWidth() - pillW) / 2;
        const int py = getHeight() - pillH - 14;

        juce::Rectangle<float> pill (static_cast<float> (px), static_cast<float> (py),
                                     static_cast<float> (pillW), static_cast<float> (pillH));

        const auto bg = toastIsError ? rackflow::Colors::muteRed.darker (0.65f) : rackflow::Colors::cardBg.brighter (0.08f);
        const auto border = toastIsError ? rackflow::Colors::muteRed : rackflow::Colors::accent;

        g.setColour (bg.withAlpha (0.95f * alpha));
        g.fillRoundedRectangle (pill, 15.0f);
        g.setColour (border.withAlpha (0.9f * alpha));
        g.drawRoundedRectangle (pill, 15.0f, 1.2f);

        g.setColour (rackflow::Colors::textPrimary.withAlpha (alpha));
        g.setFont (font);
        g.drawText (toastMessage, px + 14, py, pillW - 28, pillH, juce::Justification::centred, true);
    }
}

void RackFlowAudioProcessorEditor::resized()
{
    headerBar.setBounds (0, 0, getWidth(), kHeaderHeight);

    const int bodyY = kHeaderHeight;
    const int bodyH = juce::jmax (100, getHeight() - kHeaderHeight);

    if (browserVisible)
    {
        browser.setBounds (0, bodyY, kBrowserWidth, bodyH);
        rackList.setBounds (kBrowserWidth, bodyY, getWidth() - kBrowserWidth, bodyH);
    }
    else
    {
        rackList.setBounds (0, bodyY, getWidth(), bodyH);
    }
}

bool RackFlowAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'F' || key.getKeyCode() == 'f'))
    {
        if (! browserVisible)
        {
            browserVisible = true;
            headerBar.setBrowserToggleState (true);
            browser.setVisible (true);
            resized();
        }
        browser.focusSearchBox();
        return true;
    }

    return juce::AudioProcessorEditor::keyPressed (key);
}

void RackFlowAudioProcessorEditor::showToast (const juce::String& message, bool isError)
{
    toastMessage = message;
    toastIsError = isError;
    toastFramesRemaining = isError ? 110 : 75;
    repaint();
}

void RackFlowAudioProcessorEditor::timerCallback()
{
    headerBar.updateStatus (audioProcessor.getSlotCount(),
                            audioProcessor.getReportedLatencySamples(),
                            audioProcessor.getCurrentSampleRateSafe());
    headerBar.updateMeters (audioProcessor.consumeMasterMeters());

    rackList.syncWithProcessor (false);
    rackList.updateMeters();

    if (toastFramesRemaining > 0)
    {
        --toastFramesRemaining;
        if (toastFramesRemaining < 18 || toastFramesRemaining == 0)
            repaint (0, getHeight() - 56, getWidth(), 56);
    }
}
