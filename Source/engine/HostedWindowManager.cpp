#include "engine/HostedWindowManager.h"

namespace rackflow
{

HostedPluginWindow::HostedPluginWindow (uint64_t slotIdIn,
                                        const juce::String& title,
                                        std::unique_ptr<juce::AudioProcessorEditor> editor,
                                        std::function<void (uint64_t, juce::Point<int>)> onClose)
    : juce::DocumentWindow (title,
                            juce::Colour (0xFF151821),
                            juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton),
      slotId (slotIdIn),
      onCloseCallback (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    setAlwaysOnTop (true);

    if (editor != nullptr)
    {
        const bool isEdResizable = editor->isResizable();
        setResizable (isEdResizable, isEdResizable);
        setContentOwned (editor.release(), true);
    }

    setVisible (true);
}

HostedPluginWindow::~HostedPluginWindow()
{
    clearContentComponent();
}

void HostedPluginWindow::closeButtonPressed()
{
    auto cb = onCloseCallback;
    const auto id = slotId;
    const auto pos = getPosition();
    if (cb)
        cb (id, pos);
}

void HostedPluginWindow::moved()
{
    juce::DocumentWindow::moved();
}

HostedWindowManager::~HostedWindowManager()
{
    *alive = false;
    closeAllWindows();
}

bool HostedWindowManager::openOrFocusWindow (uint64_t slotId,
                                             const juce::String& title,
                                             juce::AudioPluginInstance* instance)
{
    if (instance == nullptr)
        return false;

    auto it = openWindows.find (slotId);
    if (it != openWindows.end() && it->second != nullptr)
    {
        it->second->toFront (true);
        return true;
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor;
    if (instance->hasEditor())
        editor.reset (instance->createEditorAndMakeActive());

    if (editor == nullptr)
        editor = std::make_unique<juce::GenericAudioProcessorEditor> (*instance);

    auto window = std::make_unique<HostedPluginWindow> (
        slotId,
        title,
        std::move (editor),
        [this, aliveToken = alive] (uint64_t closedId, juce::Point<int> lastPos)
        {
            if (! *aliveToken)
                return;
            lastPositions[closedId] = lastPos;
            // Defer deletion cleanly outside closeButtonPressed stack frame.
            juce::MessageManager::callAsync ([this, aliveToken, closedId]()
            {
                if (*aliveToken)
                    closeWindow (closedId);
            });
        });

    auto posIt = lastPositions.find (slotId);
    if (posIt != lastPositions.end())
    {
        window->setTopLeftPosition (posIt->second);
    }
    else
    {
        const int offset = static_cast<int> ((openWindows.size() % 6) * 28);
        window->centreWithSize (window->getWidth(), window->getHeight());
        window->setTopLeftPosition (window->getX() + offset, window->getY() + offset);
    }

    window->toFront (true);
    openWindows[slotId] = std::move (window);

    if (onWindowStateChanged)
        onWindowStateChanged();

    return true;
}

void HostedWindowManager::closeWindow (uint64_t slotId)
{
    auto it = openWindows.find (slotId);
    if (it != openWindows.end())
    {
        if (it->second != nullptr)
            lastPositions[slotId] = it->second->getPosition();
        openWindows.erase (it);

        if (onWindowStateChanged)
            onWindowStateChanged();
    }
}

void HostedWindowManager::closeAllWindows()
{
    if (! openWindows.empty())
    {
        for (const auto& kv : openWindows)
        {
            if (kv.second != nullptr)
                lastPositions[kv.first] = kv.second->getPosition();
        }
        openWindows.clear();

        if (onWindowStateChanged)
            onWindowStateChanged();
    }
}

bool HostedWindowManager::isWindowOpen (uint64_t slotId) const
{
    return openWindows.find (slotId) != openWindows.end();
}

} // namespace rackflow
