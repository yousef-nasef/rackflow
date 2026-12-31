#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/RackLookAndFeel.h"
#include "ui/HeaderBarComponent.h"
#include "ui/PluginBrowserComponent.h"
#include "ui/RackListComponent.h"

class RackFlowAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     public juce::DragAndDropContainer,
                                     private juce::Timer
{
public:
    explicit RackFlowAudioProcessorEditor (RackFlowAudioProcessor&);
    ~RackFlowAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    void timerCallback() override;
    void showToast (const juce::String& message, bool isError);

    RackFlowAudioProcessor& audioProcessor;
    rackflow::RackLookAndFeel lookAndFeel;

    rackflow::HeaderBarComponent headerBar;
    rackflow::PluginBrowserComponent browser;
    rackflow::RackListComponent rackList;

    bool browserVisible = true;

    juce::String toastMessage;
    bool toastIsError = false;
    int toastFramesRemaining = 0;

    static constexpr int kHeaderHeight = 62;
    static constexpr int kBrowserWidth = 264;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackFlowAudioProcessorEditor)
};
