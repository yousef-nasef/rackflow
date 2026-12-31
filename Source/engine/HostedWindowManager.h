#pragma once

#include <JuceHeader.h>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>

namespace rackflow
{

class HostedPluginWindow : public juce::DocumentWindow
{
public:
    HostedPluginWindow (uint64_t slotIdIn,
                        const juce::String& title,
                        std::unique_ptr<juce::AudioProcessorEditor> editor,
                        std::function<void (uint64_t, juce::Point<int>)> onClose);
    ~HostedPluginWindow() override;

    void closeButtonPressed() override;
    void moved() override;

    uint64_t getSlotId() const noexcept { return slotId; }

private:
    uint64_t slotId = 0;
    std::function<void (uint64_t, juce::Point<int>)> onCloseCallback;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HostedPluginWindow)
};

class HostedWindowManager
{
public:
    HostedWindowManager() = default;
    ~HostedWindowManager();

    bool openOrFocusWindow (uint64_t slotId,
                            const juce::String& title,
                            juce::AudioPluginInstance* instance);

    void closeWindow (uint64_t slotId);
    void closeAllWindows();
    bool isWindowOpen (uint64_t slotId) const;

    std::function<void()> onWindowStateChanged;

private:
    std::map<uint64_t, std::unique_ptr<HostedPluginWindow>> openWindows;
    std::map<uint64_t, juce::Point<int>> lastPositions;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HostedWindowManager)
};

} // namespace rackflow
