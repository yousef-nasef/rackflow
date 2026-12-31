#pragma once

#include <JuceHeader.h>
#include "model/RackTypes.h"
#include "engine/DryDelayLine.h"
#include <atomic>
#include <cstdint>
#include <memory>

namespace rackflow
{

class RackSlot
{
public:
    RackSlot (uint64_t id,
              juce::PluginDescription desc,
              std::unique_ptr<juce::AudioPluginInstance> pluginInstance,
              bool isMissing = false);

    ~RackSlot();

    uint64_t getSlotId() const noexcept { return slotId; }
    const juce::PluginDescription& getDescription() const noexcept { return description; }
    juce::AudioPluginInstance* getInstance() const noexcept { return instance.get(); }
    bool isMissingPlugin() const noexcept { return missingPlugin; }

    void setPreservedMissingState (const juce::MemoryBlock& state) { preservedMissingState = state; }
    const juce::MemoryBlock& getPreservedMissingState() const noexcept { return preservedMissingState; }

    void prepare (double sampleRate, int maxBlockSize);
    void releaseResources();
    void resetDspState() noexcept;

    /**
        Runs this slot in series on mainBuf (expected stereo, <= maxBlockSize).
        dryScratch must have >= 2 channels and >= mainBuf.getNumSamples().
        pluginScratch must have >= Params::kPluginScratchChannels channels and >= mainBuf.getNumSamples().
        No heap allocations occur on the audio thread.
    */
    void processSlot (juce::AudioBuffer<float>& mainBuf,
                      juce::MidiBuffer& midi,
                      juce::AudioBuffer<float>& dryScratch,
                      juce::AudioBuffer<float>& pluginScratch,
                      juce::AudioPlayHead* playHead,
                      bool anySoloActive);

    // Thread-safe parameter controls
    void setBypassed (bool b) noexcept        { bypassed.store (b, std::memory_order_relaxed); }
    bool isBypassed() const noexcept          { return bypassed.load (std::memory_order_relaxed); }

    void setMuted (bool m) noexcept           { muted.store (m, std::memory_order_relaxed); }
    bool isMuted() const noexcept             { return muted.load (std::memory_order_relaxed); }

    void setSoloed (bool s) noexcept          { soloed.store (s, std::memory_order_relaxed); }
    bool isSoloed() const noexcept            { return soloed.load (std::memory_order_relaxed); }

    void setMix (float value) noexcept        { mix.store (juce::jlimit (Params::kMinMix, Params::kMaxMix, value), std::memory_order_relaxed); }
    float getMix() const noexcept             { return mix.load (std::memory_order_relaxed); }

    void setInputGainDb (float db) noexcept   { inputGainDb.store (juce::jlimit (Params::kMinGainDb, Params::kMaxGainDb, db), std::memory_order_relaxed); }
    float getInputGainDb() const noexcept     { return inputGainDb.load (std::memory_order_relaxed); }

    void setOutputGainDb (float db) noexcept  { outputGainDb.store (juce::jlimit (Params::kMinGainDb, Params::kMaxGainDb, db), std::memory_order_relaxed); }
    float getOutputGainDb() const noexcept    { return outputGainDb.load (std::memory_order_relaxed); }

    void snapSmoothersToTargets() noexcept;

    int getPluginLatencySamples() const noexcept;
    bool isEffectivelyActive (bool anySoloActive) const noexcept;

    SlotMeterSnapshot consumeMeters() noexcept;

    // Serialization helpers (message thread)
    void getPluginState (juce::MemoryBlock& dest) const;
    void setPluginState (const void* data, int sizeInBytes);

    static bool configureStereoBusLayout (juce::AudioPluginInstance& plugin);

private:
    static void updatePeakPair (const juce::AudioBuffer<float>& buf,
                                std::atomic<float>& peakL,
                                std::atomic<float>& peakR) noexcept;

    uint64_t slotId = 0;
    juce::PluginDescription description;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    bool missingPlugin = false;
    juce::MemoryBlock preservedMissingState;

    std::atomic<bool> bypassed { false };
    std::atomic<bool> muted { false };
    std::atomic<bool> soloed { false };
    std::atomic<float> mix { Params::kDefaultMix };
    std::atomic<float> inputGainDb { Params::kDefaultGainDb };
    std::atomic<float> outputGainDb { Params::kDefaultGainDb };

    std::atomic<float> inPeakL { 0.0f };
    std::atomic<float> inPeakR { 0.0f };
    std::atomic<float> outPeakL { 0.0f };
    std::atomic<float> outPeakR { 0.0f };

    juce::SmoothedValue<float> inGainSmoothed;
    juce::SmoothedValue<float> outGainSmoothed;
    juce::SmoothedValue<float> mixSmoothed;

    DryDelayLine dryDelay;
    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;
    bool prepared = false;
    bool wasEffectivelyBypassed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackSlot)
};

} // namespace rackflow
