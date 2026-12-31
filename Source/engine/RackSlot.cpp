#include "engine/RackSlot.h"
#include <algorithm>
#include <cmath>

namespace rackflow
{

RackSlot::RackSlot (uint64_t id,
                    juce::PluginDescription desc,
                    std::unique_ptr<juce::AudioPluginInstance> pluginInstance,
                    bool isMissing)
    : slotId (id),
      description (std::move (desc)),
      instance (std::move (pluginInstance)),
      missingPlugin (isMissing || instance == nullptr)
{
    inGainSmoothed.setCurrentAndTargetValue (1.0f);
    outGainSmoothed.setCurrentAndTargetValue (1.0f);
    mixSmoothed.setCurrentAndTargetValue (Params::kDefaultMix);
}

RackSlot::~RackSlot()
{
    if (instance != nullptr)
    {
        if (prepared)
            instance->releaseResources();
        instance.reset();
    }
}

bool RackSlot::configureStereoBusLayout (juce::AudioPluginInstance& plugin)
{
    juce::AudioProcessor::BusesLayout layout = plugin.getBusesLayout();

    if (layout.inputBuses.size() > 0)
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (layout.outputBuses.size() > 0)
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();

    if (plugin.checkBusesLayoutSupported (layout))
        return plugin.setBusesLayout (layout);

    // Fallback: enable main stereo/mono buses via helper
    plugin.setPlayConfigDetails (
        juce::jlimit (0, 2, plugin.getTotalNumInputChannels()),
        juce::jlimit (0, 2, plugin.getTotalNumOutputChannels()),
        plugin.getSampleRate() > 0.0 ? plugin.getSampleRate() : 44100.0,
        plugin.getBlockSize() > 0 ? plugin.getBlockSize() : 512);
    return true;
}

void RackSlot::prepare (double sampleRate, int maxBlockSize)
{
    currentSampleRate = (sampleRate > 0.0) ? sampleRate : 44100.0;
    currentBlockSize = std::max (16, maxBlockSize);

    const double rampSeconds = 0.015;
    inGainSmoothed.reset (currentSampleRate, rampSeconds);
    outGainSmoothed.reset (currentSampleRate, rampSeconds);
    mixSmoothed.reset (currentSampleRate, rampSeconds);
    snapSmoothersToTargets();

    dryDelay.prepare (Params::kMaxDryDelaySamples);

    if (instance != nullptr)
    {
        configureStereoBusLayout (*instance);
        instance->setRateAndBufferSizeDetails (currentSampleRate, currentBlockSize);
        instance->prepareToPlay (currentSampleRate, currentBlockSize);
        prepared = true;
    }
    else
    {
        prepared = false;
    }

    wasEffectivelyBypassed = false;
}

void RackSlot::releaseResources()
{
    if (instance != nullptr && prepared)
    {
        instance->releaseResources();
        prepared = false;
    }
}

void RackSlot::resetDspState() noexcept
{
    dryDelay.reset();
    if (instance != nullptr)
        instance->reset();
    snapSmoothersToTargets();
}

void RackSlot::snapSmoothersToTargets() noexcept
{
    inGainSmoothed.setCurrentAndTargetValue (dbToLinearFast (inputGainDb.load (std::memory_order_relaxed)));
    outGainSmoothed.setCurrentAndTargetValue (dbToLinearFast (outputGainDb.load (std::memory_order_relaxed)));
    mixSmoothed.setCurrentAndTargetValue (mix.load (std::memory_order_relaxed));
}

int RackSlot::getPluginLatencySamples() const noexcept
{
    if (instance == nullptr || missingPlugin)
        return 0;
    return std::max (0, instance->getLatencySamples());
}

bool RackSlot::isEffectivelyActive (bool anySoloActive) const noexcept
{
    if (instance == nullptr || missingPlugin)
        return false;
    if (bypassed.load (std::memory_order_relaxed))
        return false;
    if (anySoloActive && ! soloed.load (std::memory_order_relaxed))
        return false;
    return true;
}

SlotMeterSnapshot RackSlot::consumeMeters() noexcept
{
    SlotMeterSnapshot snap;
    snap.inL  = atomicExchangeZero (inPeakL);
    snap.inR  = atomicExchangeZero (inPeakR);
    snap.outL = atomicExchangeZero (outPeakL);
    snap.outR = atomicExchangeZero (outPeakR);
    return snap;
}

void RackSlot::getPluginState (juce::MemoryBlock& dest) const
{
    if (instance != nullptr)
    {
        instance->getStateInformation (dest);
    }
    else if (preservedMissingState.getSize() > 0)
    {
        dest = preservedMissingState;
    }
}

void RackSlot::setPluginState (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    if (instance != nullptr)
    {
        instance->setStateInformation (data, sizeInBytes);
    }
    else
    {
        preservedMissingState.replaceAll (data, static_cast<size_t> (sizeInBytes));
    }
}

void RackSlot::updatePeakPair (const juce::AudioBuffer<float>& buf,
                               std::atomic<float>& peakL,
                               std::atomic<float>& peakR) noexcept
{
    const int numSamples = buf.getNumSamples();
    const int numChannels = buf.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    float maxL = buf.getMagnitude (0, 0, numSamples);
    float maxR = (numChannels > 1) ? buf.getMagnitude (1, 0, numSamples) : maxL;

    if (! std::isfinite (maxL)) maxL = 0.0f;
    if (! std::isfinite (maxR)) maxR = 0.0f;

    atomicStoreMax (peakL, maxL);
    atomicStoreMax (peakR, maxR);
}

void RackSlot::processSlot (juce::AudioBuffer<float>& mainBuf,
                            juce::MidiBuffer& midi,
                            juce::AudioBuffer<float>& dryScratch,
                            juce::AudioBuffer<float>& pluginScratch,
                            juce::AudioPlayHead* playHead,
                            bool anySoloActive)
{
    const int numSamples = mainBuf.getNumSamples();
    const int numMainChannels = std::min (2, mainBuf.getNumChannels());
    if (numSamples <= 0 || numMainChannels <= 0)
        return;

    updatePeakPair (mainBuf, inPeakL, inPeakR);

    const bool isByp = bypassed.load (std::memory_order_relaxed);
    const bool isSolo = soloed.load (std::memory_order_relaxed);
    const bool isMute = muted.load (std::memory_order_relaxed);
    const bool effectivelyBypassed = isByp || (anySoloActive && ! isSolo);

    // If this slot is explicitly muted (and not bypassed by another slot being soloed), silence it.
    if (isMute && ! (anySoloActive && ! isSolo) && ! isByp)
    {
        mainBuf.clear();
        wasEffectivelyBypassed = true;
        return;
    }

    if (effectivelyBypassed || instance == nullptr || missingPlugin || ! prepared)
    {
        wasEffectivelyBypassed = true;
        updatePeakPair (mainBuf, outPeakL, outPeakR);
        return;
    }

    if (wasEffectivelyBypassed)
    {
        // Clear stale delay buffer when re-engaging a bypassed slot.
        dryDelay.reset();
        snapSmoothersToTargets();
        wasEffectivelyBypassed = false;
    }

    // 1. Capture dry stereo signal BEFORE input gain
    for (int ch = 0; ch < numMainChannels; ++ch)
        dryScratch.copyFrom (ch, 0, mainBuf, ch, 0, numSamples);
    if (numMainChannels == 1)
        dryScratch.copyFrom (1, 0, mainBuf, 0, 0, numSamples);

    // 2. Apply smoothed input gain to wet feed
    const float targetInLin  = dbToLinearFast (inputGainDb.load (std::memory_order_relaxed));
    const float targetOutLin = dbToLinearFast (outputGainDb.load (std::memory_order_relaxed));
    const float targetMix    = mix.load (std::memory_order_relaxed);

    inGainSmoothed.setTargetValue (targetInLin);
    outGainSmoothed.setTargetValue (targetOutLin);
    mixSmoothed.setTargetValue (targetMix);

    float* mainL = mainBuf.getWritePointer (0);
    float* mainR = (numMainChannels > 1) ? mainBuf.getWritePointer (1) : nullptr;

    if (inGainSmoothed.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = inGainSmoothed.getNextValue();
            mainL[i] *= g;
            if (mainR != nullptr)
                mainR[i] *= g;
        }
    }
    else
    {
        const float g = inGainSmoothed.getCurrentValue();
        if (std::abs (g - 1.0f) > 1.0e-6f)
        {
            juce::FloatVectorOperations::multiply (mainL, g, numSamples);
            if (mainR != nullptr)
                juce::FloatVectorOperations::multiply (mainR, g, numSamples);
        }
    }

    // 3. Copy into pre-allocated multi-channel plugin scratch buffer
    const int requiredCh = std::max (2, std::max (instance->getTotalNumInputChannels(),
                                                  instance->getTotalNumOutputChannels()));
    const int workCh = std::min (requiredCh, pluginScratch.getNumChannels());

    if (numSamples <= pluginScratch.getNumSamples() && workCh >= 1)
    {
        for (int ch = 0; ch < workCh; ++ch)
        {
            if (ch < numMainChannels)
                pluginScratch.copyFrom (ch, 0, mainBuf, ch, 0, numSamples);
            else
                pluginScratch.clear (ch, 0, numSamples);
        }

        // Alias view over pluginScratch without heap allocation
        juce::AudioBuffer<float> workView (pluginScratch.getArrayOfWritePointers(), workCh, numSamples);

        instance->setPlayHead (playHead);
        instance->processBlock (workView, midi);

        // Copy stereo output back into mainBuf, sanitizing NaNs/Infs
        const int outChToCopy = std::min (numMainChannels, workCh);
        for (int ch = 0; ch < outChToCopy; ++ch)
        {
            const float* src = workView.getReadPointer (ch);
            float* dst = mainBuf.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                dst[i] = std::isfinite (src[i]) ? src[i] : 0.0f;
        }

        // Handle mono-out plugin inside stereo rack gracefully
        if (numMainChannels == 2 && instance->getTotalNumOutputChannels() == 1)
        {
            mainBuf.copyFrom (1, 0, mainBuf, 0, 0, numSamples);
        }
    }

    // 4. Phase-align dry signal by plugin's reported latency
    const int latencySamples = std::max (0, instance->getLatencySamples());
    juce::AudioBuffer<float> dryView (dryScratch.getArrayOfWritePointers(), 2, numSamples);
    dryDelay.processBlock (dryView, latencySamples);

    // 5. Apply smoothed output gain to wet and blend Dry/Wet
    const float* dryL = dryView.getReadPointer (0);
    const float* dryR = dryView.getReadPointer (1);

    if (outGainSmoothed.isSmoothing() || mixSmoothed.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float outG = outGainSmoothed.getNextValue();
            const float m = mixSmoothed.getNextValue();
            const float invM = 1.0f - m;

            mainL[i] = dryL[i] * invM + (mainL[i] * outG) * m;
            if (mainR != nullptr)
                mainR[i] = dryR[i] * invM + (mainR[i] * outG) * m;
        }
    }
    else
    {
        const float outG = outGainSmoothed.getCurrentValue();
        const float m = mixSmoothed.getCurrentValue();
        const float invM = 1.0f - m;

        if (m >= 0.9999f && std::abs (outG - 1.0f) <= 1.0e-6f)
        {
            // Pure 100% wet at unity output gain — already in mainBuf
        }
        else if (m <= 0.0001f)
        {
            mainBuf.copyFrom (0, 0, dryL, numSamples);
            if (mainR != nullptr)
                mainBuf.copyFrom (1, 0, dryR, numSamples);
        }
        else
        {
            for (int i = 0; i < numSamples; ++i)
            {
                mainL[i] = dryL[i] * invM + (mainL[i] * outG) * m;
                if (mainR != nullptr)
                    mainR[i] = dryR[i] * invM + (mainR[i] * outG) * m;
            }
        }
    }

    updatePeakPair (mainBuf, outPeakL, outPeakR);
}

} // namespace rackflow
