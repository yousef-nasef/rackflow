#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "engine/PluginCatalog.h"
#include "model/RackTypes.h"
#include <cmath>
#include <iostream>
#include <vector>

namespace
{

int gFailures = 0;

void check (bool condition, const juce::String& label)
{
    if (condition)
    {
        std::cout << "[PASS] " << label << std::endl;
    }
    else
    {
        std::cout << "[FAIL] " << label << std::endl;
        ++gFailures;
    }
}

bool approx (float a, float b, float eps = 1.0e-3f)
{
    return std::abs (a - b) <= eps;
}

bool bufferIsFinite (const juce::AudioBuffer<float>& buf)
{
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const float* d = buf.getReadPointer (ch);
        for (int i = 0; i < buf.getNumSamples(); ++i)
            if (! std::isfinite (d[i]))
                return false;
    }
    return true;
}

juce::PluginDescription makeMockDesc (const juce::String& name, int uid)
{
    juce::PluginDescription d;
    d.name = name;
    d.descriptiveName = name;
    d.pluginFormatName = "Mock";
    d.category = "Effect";
    d.manufacturerName = "RackFlow Test";
    d.version = "1.0.0";
    d.fileOrIdentifier = "mock://" + name;
    d.uniqueId = uid;
    d.isInstrument = false;
    d.numInputChannels = 2;
    d.numOutputChannels = 2;
    return d;
}

class MockGainPlugin : public juce::AudioPluginInstance
{
public:
    MockGainPlugin (juce::String nameIn, float gainIn, int latencyIn = 0)
        : AudioPluginInstance (BusesProperties()
                                   .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                   .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          pluginName (std::move (nameIn)),
          gain (gainIn),
          latency (latencyIn)
    {
        setLatencySamples (latency);
    }

    const juce::String getName() const override { return pluginName; }
    void fillInPluginDescription (juce::PluginDescription& d) const override
    {
        d = makeMockDesc (pluginName, pluginName.hashCode());
    }

    void prepareToPlay (double, int) override
    {
        if (latency > 0)
        {
            delayBuf.setSize (2, latency + 1, false, true, true);
            delayBuf.clear();
            wp = 0;
        }
    }

    void releaseResources() override {}
    void reset() override { delayBuf.clear(); wp = 0; }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        const int n = buffer.getNumSamples();
        const int chs = std::min (2, buffer.getNumChannels());

        if (latency > 0 && delayBuf.getNumSamples() > latency)
        {
            const int cap = delayBuf.getNumSamples();
            for (int i = 0; i < n; ++i)
            {
                int rp = wp - latency;
                if (rp < 0) rp += cap;

                for (int ch = 0; ch < chs; ++ch)
                {
                    float* sig = buffer.getWritePointer (ch);
                    float* del = delayBuf.getWritePointer (ch);
                    const float in = sig[i];
                    sig[i] = del[rp] * gain;
                    del[wp] = in;
                }
                if (++wp >= cap) wp = 0;
            }
        }
        else
        {
            buffer.applyGain (gain);
        }
    }

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    juce::String pluginName;
    float gain = 1.0f;
    int latency = 0;
    juce::AudioBuffer<float> delayBuf;
    int wp = 0;
};

void runSelfHostingGuardTests()
{
    std::cout << "\n--- Self-Hosting Guard Tests ---" << std::endl;
    check (rackflow::PluginCatalog::isSelfPluginFile ("C:\\Program Files\\Common Files\\VST3\\RackFlow.vst3"),
           "Blocks system RackFlow.vst3 path");
    check (rackflow::PluginCatalog::isSelfPluginFile ("C:\\Users\\foo\\AppData\\Local\\Programs\\Common\\VST3\\RackFlow.vst3"),
           "Blocks user RackFlow.vst3 path");
    check (! rackflow::PluginCatalog::isSelfPluginFile ("C:\\Program Files\\Common Files\\VST3\\Lulz Chorus.vst3"),
           "Allows normal VST3 plugin path");

    juce::PluginDescription selfDesc = makeMockDesc ("RackFlow", static_cast<int> ('Rkf1'));
    selfDesc.manufacturerName = "RackFlow Audio";
    check (rackflow::PluginCatalog::isSelfPlugin (selfDesc), "Blocks RackFlow PluginDescription");
    check (! rackflow::PluginCatalog::isSelfPlugin (makeMockDesc ("Effectiz", 1234)), "Allows Effectiz PluginDescription");
}

void runTwelveSlotSeriesTest()
{
    std::cout << "\n--- 12-Slot Serial Chain Test (Beyond FL's 10 Slots) ---" << std::endl;
    RackFlowAudioProcessor proc;
    proc.prepareToPlay (48000.0, 256);

    // 12 slots each applying gain 1.05 -> total = 1.05^12 ≈ 1.795856
    const float perSlotGain = 1.05f;
    for (int i = 0; i < 12; ++i)
    {
        auto inst = std::make_unique<MockGainPlugin> ("Gain" + juce::String (i + 1), perSlotGain);
        proc.addCustomInstanceSlot (std::move (inst), makeMockDesc ("Gain" + juce::String (i + 1), 100 + i));
    }

    check (proc.getSlotCount() == 12, "Rack holds 12 slots in series");

    juce::AudioBuffer<float> buf (2, 256);
    buf.clear();
    for (int i = 0; i < 256; ++i)
    {
        buf.setSample (0, i, 0.25f);
        buf.setSample (1, i, 0.25f);
    }

    juce::MidiBuffer midi;
    proc.processBlock (buf, midi);

    const float expected = 0.25f * std::pow (perSlotGain, 12.0f);
    check (bufferIsFinite (buf), "12-slot output is finite (no NaN/Inf)");
    check (approx (buf.getSample (0, 200), expected, 0.005f),
           "12-slot exact gain match (" + juce::String (buf.getSample (0, 200), 4)
               + " vs " + juce::String (expected, 4) + ")");
}

void runBypassMuteSoloMixGainTests()
{
    std::cout << "\n--- Bypass / Mute / Solo / Mix / Gain Tests ---" << std::endl;
    RackFlowAudioProcessor proc;
    proc.prepareToPlay (48000.0, 256);

    const uint64_t id1 = proc.addCustomInstanceSlot (
        std::make_unique<MockGainPlugin> ("S1_2x", 2.0f), makeMockDesc ("S1_2x", 1));
    const uint64_t id2 = proc.addCustomInstanceSlot (
        std::make_unique<MockGainPlugin> ("S2_3x", 3.0f), makeMockDesc ("S2_3x", 2));
    const uint64_t id3 = proc.addCustomInstanceSlot (
        std::make_unique<MockGainPlugin> ("S3_neg", -1.0f), makeMockDesc ("S3_neg", 3));

    auto runConst = [&] (float val) -> float
    {
        juce::AudioBuffer<float> buf (2, 256);
        for (int i = 0; i < 256; ++i)
        {
            buf.setSample (0, i, val);
            buf.setSample (1, i, val);
        }
        juce::MidiBuffer midi;
        // Run two blocks so smoothers settle
        proc.processBlock (buf, midi);
        for (int i = 0; i < 256; ++i)
        {
            buf.setSample (0, i, val);
            buf.setSample (1, i, val);
        }
        proc.processBlock (buf, midi);
        return buf.getSample (0, 250);
    };

    // Normal: 0.1 * 2 * 3 * (-1) = -0.6
    check (approx (runConst (0.1f), -0.6f, 0.005f), "Serial chain 2x * 3x * (-1) = -0.6");

    // Bypass slot 3 -> 0.1 * 2 * 3 = 0.6
    proc.setSlotBypassed (id3, true);
    check (approx (runConst (0.1f), 0.6f, 0.005f), "Bypass slot 3 produces +0.6");
    proc.setSlotBypassed (id3, false);

    // Solo slot 2 -> bypasses slot 1 and slot 3 -> 0.1 * 3 = 0.3
    proc.setSlotSoloed (id2, true);
    check (approx (runConst (0.1f), 0.3f, 0.005f), "Solo slot 2 bypasses slots 1 & 3 -> 0.3");
    proc.setSlotSoloed (id2, false);

    // Mute slot 2 -> silences chain
    proc.setSlotMuted (id2, true);
    check (approx (runConst (0.1f), 0.0f, 0.001f), "Mute slot 2 silences output");
    proc.setSlotMuted (id2, false);

    // Dry/Wet Mix test on single slot
    proc.removeSlot (id2);
    proc.removeSlot (id3);
    proc.findSlot (id1)->snapSmoothersToTargets();

    proc.setSlotMix (id1, 0.0f);
    proc.findSlot (id1)->snapSmoothersToTargets();
    check (approx (runConst (0.25f), 0.25f, 0.002f), "Mix 0% = exact dry (0.25)");

    proc.setSlotMix (id1, 1.0f);
    proc.findSlot (id1)->snapSmoothersToTargets();
    check (approx (runConst (0.25f), 0.50f, 0.002f), "Mix 100% = exact wet (0.50)");

    proc.setSlotMix (id1, 0.5f);
    proc.findSlot (id1)->snapSmoothersToTargets();
    check (approx (runConst (0.25f), 0.375f, 0.002f), "Mix 50% = exact average (0.375)");

    // Input & Output Gain test (+6.02 dB ≈ 2x)
    proc.setSlotMix (id1, 1.0f);
    proc.setSlotInputGainDb (id1, 6.0206f);
    proc.setSlotOutputGainDb (id1, -6.0206f);
    proc.findSlot (id1)->snapSmoothersToTargets();
    check (approx (runConst (0.25f), 0.50f, 0.01f), "Input +6dB and Output -6dB cancel cleanly around 2x plugin");
}

void runLatencyCompensationAndReorderTests()
{
    std::cout << "\n--- Latency-Compensated Dry/Wet & Reorder Tests ---" << std::endl;
    RackFlowAudioProcessor proc;
    proc.prepareToPlay (48000.0, 256);

    constexpr int kLat = 64;
    const uint64_t latId = proc.addCustomInstanceSlot (
        std::make_unique<MockGainPlugin> ("Lat64_2x", 2.0f, kLat),
        makeMockDesc ("Lat64_2x", 500));

    check (proc.getLatencySamples() == kLat, "Total reported latency equals active slot latency (64)");

    proc.setSlotBypassed (latId, true);
    check (proc.getLatencySamples() == 0, "Reported latency drops to 0 when latency slot is bypassed");
    proc.setSlotBypassed (latId, false);
    check (proc.getLatencySamples() == kLat, "Reported latency returns to 64 when re-enabled");

    // Set 50% Dry/Wet: dry (1.0) and wet (2.0) must both land on sample index 64!
    proc.setSlotMix (latId, 0.5f);
    proc.findSlot (latId)->snapSmoothersToTargets();

    juce::AudioBuffer<float> buf (2, 256);
    buf.clear();
    buf.setSample (0, 0, 1.0f);
    buf.setSample (1, 0, 1.0f);

    juce::MidiBuffer midi;
    proc.processBlock (buf, midi);

    const float atZero = buf.getSample (0, 0);
    const float atLat  = buf.getSample (0, kLat);
    float maxOther = 0.0f;
    for (int i = 0; i < 256; ++i)
        if (i != kLat)
            maxOther = std::max (maxOther, std::abs (buf.getSample (0, i)));

    check (approx (atZero, 0.0f, 1.0e-5f), "Dry impulse is NOT leaked at sample 0");
    check (approx (atLat, 1.5f, 1.0e-3f),
           "Aligned dry(1.0)+wet(2.0) impulse at 50% mix lands on sample 64 with value 1.5 (got "
               + juce::String (atLat, 4) + ")");
    check (maxOther < 1.0e-5f, "Zero comb-filter / double-impulse residue on all other samples");

    // Reorder test
    proc.addCustomInstanceSlot (std::make_unique<MockGainPlugin> ("Second", 1.0f), makeMockDesc ("Second", 501));
    check (proc.moveSlot (1, 0), "moveSlot(1, 0) succeeds");
    auto snaps = proc.getSlotSnapshots();
    check (snaps.size() == 2 && snaps[0].name == "Second" && snaps[1].name == "Lat64_2x",
           "moveSlot updated serial chain order accurately");
    proc.removeSlot (latId);
    proc.collectRetiredSnapshots();
    check (proc.getSlotCount() == 1, "removeSlot leaves 1 slot");
}

void runRealVst3HostingAndPersistenceTests()
{
    std::cout << "\n--- Real External VST3 Hosting & State Persistence Tests ---" << std::endl;

    juce::File userVst3Dir (juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", {}) + "\\Programs\\Common\\VST3");
    if (! userVst3Dir.isDirectory())
    {
        std::cout << "[INFO] No user VST3 folder found; skipping real VST3 test." << std::endl;
        return;
    }

    RackFlowAudioProcessor proc;
    proc.prepareToPlay (48000.0, 512);

    auto vst3Files = userVst3Dir.findChildFiles (juce::File::findDirectories, false, "*.vst3");
    juce::OwnedArray<juce::PluginDescription> loadedDescs;

    for (const auto& f : vst3Files)
    {
        if (rackflow::PluginCatalog::isSelfPluginFile (f.getFullPathName()))
            continue;

        juce::OwnedArray<juce::PluginDescription> found;
        if (proc.getCatalog().scanSingleFile (f.getFullPathName(), found))
        {
            for (auto* d : found)
            {
                if (! d->isInstrument)
                    loadedDescs.add (new juce::PluginDescription (*d));
            }
        }
    }

    std::cout << "Found " << loadedDescs.size() << " external VST3 FX plugin(s) in user folder." << std::endl;
    check (loadedDescs.size() >= 1, "Scanner discovered real external VST3 plugin(s)");
    if (loadedDescs.isEmpty())
        return;

    const int toLoad = std::min (2, loadedDescs.size());
    juce::StringArray loadedNames;
    for (int i = 0; i < toLoad; ++i)
    {
        juce::String err;
        const uint64_t id = proc.addPluginSlot (*loadedDescs[i], -1, &err);
        std::cout << "  Load [" << loadedDescs[i]->name << "] -> id=" << id
                  << (err.isNotEmpty() ? (" err=" + err) : "") << std::endl;
        check (id != 0, "Loaded real VST3: " + loadedDescs[i]->name);
        if (id != 0)
            loadedNames.add (loadedDescs[i]->name);
    }

    // Feed a 440Hz sine wave through real hosted VST3 rack
    auto processSine = [] (RackFlowAudioProcessor& p) -> float
    {
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        double phase = 0.0;
        const double inc = 2.0 * juce::MathConstants<double>::pi * 440.0 / 48000.0;
        float maxOut = 0.0f;

        for (int block = 0; block < 6; ++block)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float s = 0.35f * static_cast<float> (std::sin (phase));
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
                phase += inc;
            }
            p.processBlock (buf, midi);
            if (! bufferIsFinite (buf))
                return -1.0f;
            maxOut = std::max (maxOut, buf.getMagnitude (0, 0, 512));
        }
        return maxOut;
    };

    const float peakBefore = processSine (proc);
    check (peakBefore > 0.001f && std::isfinite (peakBefore),
           "Real VST3 chain outputs valid finite audio (peak=" + juce::String (peakBefore, 4) + ")");

    // Save state -> restore into a brand new processor
    auto firstSlotId = proc.getSlotSnapshots().front().slotId;
    proc.setSlotMix (firstSlotId, 0.72f);
    proc.setSlotInputGainDb (firstSlotId, 3.5f);

    juce::MemoryBlock stateData;
    proc.getStateInformation (stateData);
    check (stateData.getSize() > 0, "getStateInformation serialized non-empty state");

    RackFlowAudioProcessor restored;
    restored.prepareToPlay (48000.0, 512);
    restored.setStateInformation (stateData.getData(), static_cast<int> (stateData.getSize()));

    auto restoredSnaps = restored.getSlotSnapshots();
    check (static_cast<int> (restoredSnaps.size()) == loadedNames.size(),
           "Restored processor has matching slot count (" + juce::String (restoredSnaps.size()) + ")");
    if (! restoredSnaps.empty())
    {
        check (restoredSnaps[0].name == loadedNames[0], "Restored slot 0 name matches");
        check (approx (restoredSnaps[0].mix, 0.72f, 0.01f), "Restored slot 0 mix matches (0.72)");
        check (approx (restoredSnaps[0].inputGainDb, 3.5f, 0.05f), "Restored slot 0 inputGainDb matches (3.5)");
    }

    const float peakAfter = processSine (restored);
    check (peakAfter > 0.001f && std::isfinite (peakAfter),
           "Restored real VST3 chain outputs valid finite audio (peak=" + juce::String (peakAfter, 4) + ")");

    // Preset .rfchain save/load round-trip
    juce::File tempPreset = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("rackflow_selftest.rfchain");
    juce::String pErr;
    check (proc.saveChainPresetToFile (tempPreset, &pErr), "Saved .rfchain preset file");

    RackFlowAudioProcessor fromPreset;
    fromPreset.prepareToPlay (48000.0, 512);
    check (fromPreset.loadChainPresetFromFile (tempPreset, &pErr), "Loaded .rfchain preset file");
    check (fromPreset.getSlotCount() == loadedNames.size(), "Preset reload slot count matches");
    tempPreset.deleteFile();
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    std::cout << "=========================================" << std::endl;
    std::cout << " RackFlow Automated Verification Suite" << std::endl;
    std::cout << "=========================================" << std::endl;

    runSelfHostingGuardTests();
    runTwelveSlotSeriesTest();
    runBypassMuteSoloMixGainTests();
    runLatencyCompensationAndReorderTests();
    runRealVst3HostingAndPersistenceTests();

    std::cout << "\n=========================================" << std::endl;
    if (gFailures == 0)
        std::cout << " RESULT: ALL TESTS PASSED (0 failures)" << std::endl;
    else
        std::cout << " RESULT: FAILED (" << gFailures << " failure(s))" << std::endl;
    std::cout << "=========================================" << std::endl;

    return gFailures == 0 ? 0 : 1;
}
