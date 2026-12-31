#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/RackLookAndFeel.h"
#include "ui/LevelMeterComponent.h"
#include <functional>

namespace rackflow
{

class HeaderBarComponent : public juce::Component
{
public:
    explicit HeaderBarComponent (RackFlowAudioProcessor& proc);
    ~HeaderBarComponent() override = default;

    void paint (juce::Graphics& g) override;
    void resized() override;

    void refreshPresetsDropdown();
    void updateStatus (int slotCount, int latencySamples, double sampleRate);
    void updateMeters (const SlotMeterSnapshot& m);
    void setBrowserToggleState (bool isOpen);

    std::function<void()> onBrowserToggled;
    std::function<void (const juce::String& message, bool isError)> onToast;

private:
    void configureMiniKnob (juce::Slider& slider, juce::Label& label,
                            const juce::String& text, bool isBipolar, const juce::String& suffix);
    void handleSavePreset();
    void handleLoadPresetFile();
    void handlePresetSelection();

    RackFlowAudioProcessor& processor;

    juce::ComboBox presetBox;
    juce::TextButton savePresetBtn { "Save" };
    juce::TextButton loadPresetBtn { "Load" };
    juce::TextButton clearBtn { "Clear" };

    juce::TextButton masterBypassBtn { "BYP" };
    juce::Slider masterInSlider;
    juce::Slider masterMixSlider;
    juce::Slider masterOutSlider;
    juce::Label masterInLabel;
    juce::Label masterMixLabel;
    juce::Label masterOutLabel;

    LevelMeterComponent masterInMeter;
    LevelMeterComponent masterOutMeter;
    juce::Label inMeterLabel;
    juce::Label outMeterLabel;

    juce::TextButton browserToggleBtn { "Browser" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterInAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterMixAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterOutAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> masterBypassAtt;

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::Array<juce::File> presetFiles;

    int displayedSlotCount = 0;
    int displayedLatencySamples = 0;
    double displayedSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeaderBarComponent)
};

} // namespace rackflow
