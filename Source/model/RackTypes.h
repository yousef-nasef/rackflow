#pragma once

#include <JuceHeader.h>
#include <cstdint>

namespace rackflow
{

namespace Params
{
    inline constexpr float kMinGainDb = -24.0f;
    inline constexpr float kMaxGainDb =  24.0f;
    inline constexpr float kDefaultGainDb = 0.0f;

    inline constexpr float kMinMix = 0.0f;
    inline constexpr float kMaxMix = 1.0f;
    inline constexpr float kDefaultMix = 1.0f;

    inline constexpr int kMaxDryDelaySamples = 65536;
    inline constexpr int kPluginScratchChannels = 16;

    inline constexpr const char* kMasterInId     = "masterInDb";
    inline constexpr const char* kMasterOutId    = "masterOutDb";
    inline constexpr const char* kMasterMixId    = "masterMix";
    inline constexpr const char* kMasterBypassId = "masterBypass";
}

struct SlotMeterSnapshot
{
    float inL = 0.0f;
    float inR = 0.0f;
    float outL = 0.0f;
    float outR = 0.0f;
};

struct SlotSnapshotInfo
{
    uint64_t slotId = 0;
    juce::String name;
    juce::String manufacturer;
    juce::String identifierString;
    bool isMissing = false;
    int latencySamples = 0;
    bool bypassed = false;
    bool muted = false;
    bool soloed = false;
    bool effectivelyBypassed = false;
    float mix = Params::kDefaultMix;
    float inputGainDb = Params::kDefaultGainDb;
    float outputGainDb = Params::kDefaultGainDb;
    bool hasOpenWindow = false;
    bool isEditorOpen = false;
};

inline juce::File getRackFlowAppDataDir()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("RackFlow");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

inline juce::File getRackFlowPresetsDir()
{
    auto dir = getRackFlowAppDataDir().getChildFile ("Presets");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

inline float dbToLinearFast (float db) noexcept
{
    return (db <= -60.0f) ? 0.0f : juce::Decibels::decibelsToGain (db);
}

inline void atomicStoreMax (std::atomic<float>& target, float value) noexcept
{
    float prev = target.load (std::memory_order_relaxed);
    while (value > prev && ! target.compare_exchange_weak (prev, value, std::memory_order_relaxed))
    {
    }
}

inline float atomicExchangeZero (std::atomic<float>& target) noexcept
{
    return target.exchange (0.0f, std::memory_order_relaxed);
}

} // namespace rackflow
