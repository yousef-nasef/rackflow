#pragma once

#include <JuceHeader.h>
#include "model/RackTypes.h"
#include "engine/DryDelayLine.h"
#include "engine/RackSlot.h"
#include "engine/PluginCatalog.h"
#include "engine/HostedWindowManager.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

class RackFlowAudioProcessor : public juce::AudioProcessor,
                               private juce::Timer
{
public:
    RackFlowAudioProcessor();
    ~RackFlowAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // RackFlow public API (message thread)
    rackflow::PluginCatalog& getCatalog() noexcept { return catalog; }
    const rackflow::PluginCatalog& getCatalog() const noexcept { return catalog; }

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    rackflow::HostedWindowManager& getWindowManager() noexcept { return windowManager; }

    uint64_t addPluginSlot (const juce::PluginDescription& desc,
                            int insertIndex = -1,
                            juce::String* errorOut = nullptr);

    uint64_t addCustomInstanceSlot (std::unique_ptr<juce::AudioPluginInstance> instance,
                                    const juce::PluginDescription& desc,
                                    int insertIndex = -1);

    uint64_t duplicateSlot (uint64_t slotId, juce::String* errorOut = nullptr);
    bool removeSlot (uint64_t slotId);
    bool moveSlot (int fromIndex, int toIndex);
    void clearAllSlots();
    bool toggleSlotWindow (uint64_t slotId);

    // Per-slot parameter setters (thread-safe via slot atomics)
    void setSlotBypassed (uint64_t slotId, bool bypassed);
    void setSlotMuted (uint64_t slotId, bool muted);
    void setSlotSoloed (uint64_t slotId, bool soloed);
    void setSlotMix (uint64_t slotId, float mix01);
    void setSlotInputGainDb (uint64_t slotId, float db);
    void setSlotOutputGainDb (uint64_t slotId, float db);

    // UI snapshot & meters
    std::vector<rackflow::SlotSnapshotInfo> getSlotSnapshots() const;
    std::shared_ptr<rackflow::RackSlot> findSlot (uint64_t slotId) const;
    int getSlotCount() const noexcept { return static_cast<int> (messageThreadSlots.size()); }
    int getReportedLatencySamples() const noexcept { return lastReportedLatency.load (std::memory_order_relaxed); }
    double getCurrentSampleRateSafe() const noexcept { return currentSampleRate; }
    int getCurrentBlockSizeSafe() const noexcept { return currentBlockSize; }

    rackflow::SlotMeterSnapshot consumeMasterMeters() noexcept;

    uint64_t getStructureRevision() const noexcept { return structureRevision.load (std::memory_order_relaxed); }
    void updateTotalLatency();

    // Preset save/load (.rfchain XML)
    bool saveChainPresetToFile (const juce::File& file, juce::String* errorOut = nullptr);
    bool loadChainPresetFromFile (const juce::File& file, juce::String* errorOut = nullptr);
    static juce::File getPresetsDirectory();

    juce::String getCurrentPresetName() const { return currentPresetName; }
    void setCurrentPresetName (const juce::String& name) { currentPresetName = name; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Flush retired snapshots when safe (mostly automatic on timer, callable from tests)
    void collectRetiredSnapshots();

private:
    struct ChainSnapshot
    {
        std::vector<std::shared_ptr<rackflow::RackSlot>> slots;
    };

    void timerCallback() override;
    void publishSnapshot();
    std::unique_ptr<juce::XmlElement> serializeStateToXml (bool includeMasterParams);
    bool restoreStateFromXml (const juce::XmlElement& root, bool restoreMasterParams, juce::String* errorOut);
    void updateMasterPeakPair (const juce::AudioBuffer<float>& buf,
                               std::atomic<float>& peakL,
                               std::atomic<float>& peakR) noexcept;

    // CRITICAL DESTRUCTION ORDER (top destroyed LAST, bottom destroyed FIRST):
    // 1. catalog (holds AudioPluginFormatManager / VST3 DLL handles)
    // 2. apvts
    // 3. messageThreadSlots / snapshots (hold AudioPluginInstance objects)
    // 4. windowManager (holds hosted editors) — also explicitly closed first in destructor!
    rackflow::PluginCatalog catalog;
    juce::AudioProcessorValueTreeState apvts;

    std::atomic<float>* masterInParam = nullptr;
    std::atomic<float>* masterOutParam = nullptr;
    std::atomic<float>* masterMixParam = nullptr;
    std::atomic<float>* masterBypassParam = nullptr;

    std::vector<std::shared_ptr<rackflow::RackSlot>> messageThreadSlots;
    juce::SpinLock snapshotLock;
    std::shared_ptr<const ChainSnapshot> activeSnapshot;
    std::vector<std::shared_ptr<const ChainSnapshot>> retiredSnapshots;

    uint64_t nextSlotId = 1;
    std::atomic<uint64_t> structureRevision { 1 };
    std::atomic<int> lastReportedLatency { 0 };
    juce::String currentPresetName;

    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;
    bool isPrepared = false;

    // Pre-allocated audio-thread scratch buffers
    juce::AudioBuffer<float> masterDryScratch;
    juce::AudioBuffer<float> slotDryScratch;
    juce::AudioBuffer<float> pluginWorkScratch;
    rackflow::DryDelayLine masterDryDelay;

    juce::SmoothedValue<float> masterInSmoothed;
    juce::SmoothedValue<float> masterOutSmoothed;
    juce::SmoothedValue<float> masterMixSmoothed;

    std::atomic<float> masterInPeakL { 0.0f };
    std::atomic<float> masterInPeakR { 0.0f };
    std::atomic<float> masterOutPeakL { 0.0f };
    std::atomic<float> masterOutPeakR { 0.0f };

    rackflow::HostedWindowManager windowManager;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackFlowAudioProcessor)
};
