#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cstring>

namespace rackflow
{

/**
    Allocation-free stereo circular delay line used to phase-align the dry path
    with latency-inducing plugins during Dry/Wet blending.
*/
class DryDelayLine
{
public:
    DryDelayLine() = default;

    void prepare (int maxDelaySamples)
    {
        const int requiredSize = std::max (1, maxDelaySamples + 1);
        buffer.setSize (2, requiredSize, false, true, true);
        capacity = requiredSize;
        writePos = 0;
        lastDelaySamples = 0;
    }

    void reset() noexcept
    {
        buffer.clear();
        writePos = 0;
        lastDelaySamples = 0;
    }

    void processBlock (juce::AudioBuffer<float>& dryBuffer, int delaySamples) noexcept
    {
        const int numSamples = dryBuffer.getNumSamples();
        const int numChannels = std::min (2, dryBuffer.getNumChannels());

        if (numSamples <= 0 || numChannels <= 0 || capacity <= 1)
            return;

        const int clampedDelay = std::clamp (delaySamples, 0, capacity - 1);

        if (clampedDelay != lastDelaySamples)
        {
            if (lastDelaySamples == 0 || clampedDelay == 0)
            {
                // Avoid playing stale history when delay transitions from 0 or back to 0.
                buffer.clear();
            }
            lastDelaySamples = clampedDelay;
        }

        if (clampedDelay == 0)
            return;

        float* chL = dryBuffer.getWritePointer (0);
        float* chR = (numChannels > 1) ? dryBuffer.getWritePointer (1) : nullptr;
        float* delayL = buffer.getWritePointer (0);
        float* delayR = buffer.getWritePointer (1);

        int wp = writePos;
        const int cap = capacity;

        for (int i = 0; i < numSamples; ++i)
        {
            int rp = wp - clampedDelay;
            if (rp < 0)
                rp += cap;

            const float inL = chL[i];
            const float outL = delayL[rp];
            delayL[wp] = inL;
            chL[i] = outL;

            if (chR != nullptr)
            {
                const float inR = chR[i];
                const float outR = delayR[rp];
                delayR[wp] = inR;
                chR[i] = outR;
            }

            if (++wp >= cap)
                wp = 0;
        }

        writePos = wp;
    }

    int getCapacity() const noexcept { return std::max (0, capacity - 1); }

private:
    juce::AudioBuffer<float> buffer;
    int capacity = 0;
    int writePos = 0;
    int lastDelaySamples = 0;
};

} // namespace rackflow
