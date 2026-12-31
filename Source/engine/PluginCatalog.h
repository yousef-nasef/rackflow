#pragma once

#include <JuceHeader.h>
#include "model/RackTypes.h"
#include <functional>
#include <memory>

namespace rackflow
{

class PluginCatalog : public juce::ChangeBroadcaster,
                      private juce::Timer
{
public:
    PluginCatalog();
    ~PluginCatalog() override;

    juce::AudioPluginFormatManager& getFormatManager() noexcept { return formatManager; }
    juce::KnownPluginList& getKnownPlugins() noexcept { return knownPlugins; }
    const juce::KnownPluginList& getKnownPlugins() const noexcept { return knownPlugins; }

    // Self-hosting prevention guards
    static bool isSelfPluginFile (const juce::String& fileOrIdentifier);
    static bool isSelfPlugin (const juce::PluginDescription& desc);

    // Search folder management
    juce::FileSearchPath getEffectiveSearchPaths() const;
    static juce::StringArray getDefaultSearchFolders();
    const juce::StringArray& getCustomSearchFolders() const noexcept { return customSearchFolders; }
    void addCustomSearchFolder (const juce::String& folderPath);
    void removeCustomSearchFolder (int index);

    // Favorites
    bool isFavorite (const juce::String& identifierString) const;
    void toggleFavorite (const juce::String& identifierString);

    // Filtering
    juce::Array<juce::PluginDescription> getFilteredPlugins (const juce::String& searchText,
                                                             bool favoritesOnly,
                                                             bool fxOnly) const;

    // Instantiation
    std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription& desc,
                                                               double sampleRate,
                                                               int blockSize,
                                                               juce::String& errorOut) const;

    std::unique_ptr<juce::PluginDescription> findByIdentifier (const juce::String& identifierString) const;

    // Drag-and-drop single file scan (from Windows Explorer)
    bool scanSingleFile (const juce::String& filePath, juce::OwnedArray<juce::PluginDescription>& found);

    // Non-blocking message-thread timer scanner (COM-safe for Windows VST3 plugins)
    void startScan (bool fullRescan = false);
    void cancelScan();
    bool isScanning() const noexcept { return scanner != nullptr; }
    float getScanProgress() const noexcept { return scanProgress; }
    juce::String getCurrentScanPluginName() const { return currentScanName; }
    int getLastScanFailedCount() const noexcept { return lastFailedCount; }

    std::function<void (bool completed, int foundCount, int failedCount)> onScanFinished;

    void saveCatalog();
    void loadCatalog();
    void saveSettings();
    void loadSettings();

private:
    void timerCallback() override;
    juce::File getCatalogFile() const;
    juce::File getSettingsFile() const;
    juce::File getDeadMansPedalFile() const;

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

    juce::StringArray customSearchFolders;
    juce::StringArray favoriteIds;

    std::unique_ptr<juce::PluginDirectoryScanner> scanner;
    bool scanFullRescan = false;
    float scanProgress = 0.0f;
    juce::String currentScanName;
    int lastFailedCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginCatalog)
};

} // namespace rackflow
