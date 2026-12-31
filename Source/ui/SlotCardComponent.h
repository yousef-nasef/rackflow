#pragma once

#include <JuceHeader.h>
#include "model/RackTypes.h"
#include "ui/RackLookAndFeel.h"
#include "ui/LevelMeterComponent.h"
#include <cstdint>
#include <functional>

namespace rackflow
{

class SlotCardComponent : public juce::Component
{
public:
    SlotCardComponent (uint64_t slotIdIn, int indexIn);
    ~SlotCardComponent() override = default;

    uint64_t getSlotId() const noexcept { return slotId; }
    int getSlotIndex() const noexcept { return slotIndex; }
    void setSlotIndex (int idx);

    void applySnapshot (const SlotSnapshotInfo& info);
    void updateMeters (const SlotMeterSnapshot& m);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    std::function<void (uint64_t)> onToggleWindow;
    std::function<void (uint64_t, bool)> onBypassChanged;
    std::function<void (uint64_t, bool)> onMuteChanged;
    std::function<void (uint64_t, bool)> onSoloChanged;
    std::function<void (uint64_t, float)> onMixChanged;
    std::function<void (uint64_t, float)> onInputGainChanged;
    std::function<void (uint64_t, float)> onOutputGainChanged;
    std::function<void (uint64_t)> onRemove;
    std::function<void (uint64_t)> onDuplicate;
    std::function<void (int, int)> onMoveRelative;

private:
    void configureKnob (juce::Slider& slider, juce::Label& label,
                        const juce::String& name, bool bipolar, double defaultVal);
    void showContextMenu();

    uint64_t slotId = 0;
    int slotIndex = 0;
    SlotSnapshotInfo currentInfo;
    bool isHovered = false;
    bool draggingHandle = false;

    juce::TextButton bypassBtn;
    juce::TextButton uiBtn { "UI" };
    LevelMeterComponent inMeter;
    LevelMeterComponent outMeter;

    juce::Slider inGainSlider;
    juce::Slider mixSlider;
    juce::Slider outGainSlider;
    juce::Label inGainLabel;
    juce::Label mixLabel;
    juce::Label outGainLabel;

    juce::TextButton muteBtn { "M" };
    juce::TextButton soloBtn { "S" };
    juce::TextButton removeBtn { juce::CharPointer_UTF8 ("\xc3\x97") }; // ×

    juce::Rectangle<int> handleBounds;
    juce::Rectangle<int> titleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlotCardComponent)
};

} // namespace rackflow
