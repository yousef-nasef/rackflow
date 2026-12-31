#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

RackFlowAudioProcessor::RackFlowAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MasterParams", createParameterLayout())
{
    masterInParam     = apvts.getRawParameterValue (rackflow::Params::kMasterInId);
    masterOutParam    = apvts.getRawParameterValue (rackflow::Params::kMasterOutId);
    masterMixParam    = apvts.getRawParameterValue (rackflow::Params::kMasterMixId);
    masterBypassParam = apvts.getRawParameterValue (rackflow::Params::kMasterBypassId);

    masterInSmoothed.setCurrentAndTargetValue (1.0f);
    masterOutSmoothed.setCurrentAndTargetValue (1.0f);
    masterMixSmoothed.setCurrentAndTargetValue (1.0f);

    activeSnapshot = std::make_shared<const ChainSnapshot>();

    // Periodically release retired snapshots on the message thread (never on the audio thread).
    startTimer (200);
}

RackFlowAudioProcessor::~RackFlowAudioProcessor()
{
    stopTimer();

    // STRICT teardown order: editors -> snapshots/instances -> format manager (member dtor).
    windowManager.closeAllWindows();

    {
        const juce::SpinLock::ScopedLockType lock (snapshotLock);
        activeSnapshot.reset();
    }

    retiredSnapshots.clear();
    messageThreadSlots.clear();
}

juce::AudioProcessorValueTreeState::ParameterLayout RackFlowAudioProcessor::createParameterLayout()
{
    using namespace rackflow::Params;

    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kMasterInId, 1 },
        "Master Input",
        juce::NormalisableRange<float> (kMinGainDb, kMaxGainDb, 0.1f),
        kDefaultGainDb,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kMasterOutId, 1 },
        "Master Output",
        juce::NormalisableRange<float> (kMinGainDb, kMaxGainDb, 0.1f),
        kDefaultGainDb,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kMasterMixId, 1 },
        "Master Mix",
        juce::NormalisableRange<float> (kMinMix, kMaxMix, 0.001f),
        kDefaultMix,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { kMasterBypassId, 1 },
        "Master Bypass",
        false));

    return { params.begin(), params.end() };
}

const juce::String RackFlowAudioProcessor::getName() const
{
   #ifdef JucePlugin_Name
    return JucePlugin_Name;
   #else
    return "RackFlow";
   #endif
}
bool RackFlowAudioProcessor::acceptsMidi() const { return true; }
bool RackFlowAudioProcessor::producesMidi() const { return false; }
bool RackFlowAudioProcessor::isMidiEffect() const { return false; }
double RackFlowAudioProcessor::getTailLengthSeconds() const { return 2.0; }

int RackFlowAudioProcessor::getNumPrograms() { return 1; }
int RackFlowAudioProcessor::getCurrentProgram() { return 0; }
void RackFlowAudioProcessor::setCurrentProgram (int) {}
const juce::String RackFlowAudioProcessor::getProgramName (int) { return {}; }
void RackFlowAudioProcessor::changeProgramName (int, const juce::String&) {}

bool RackFlowAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    if (outSet != layouts.getMainInputChannelSet())
        return false;

    return true;
}

void RackFlowAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = (sampleRate > 0.0) ? sampleRate : 44100.0;
    currentBlockSize  = std::max (16, samplesPerBlock);
    isPrepared = true;

    const int scratchSamples = std::max (currentBlockSize, 4096);
    masterDryScratch.setSize (2, scratchSamples, false, true, true);
    slotDryScratch.setSize (2, scratchSamples, false, true, true);
    pluginWorkScratch.setSize (rackflow::Params::kPluginScratchChannels, scratchSamples, false, true, true);

    masterDryDelay.prepare (rackflow::Params::kMaxDryDelaySamples);

    const double rampSeconds = 0.015;
    masterInSmoothed.reset (currentSampleRate, rampSeconds);
    masterOutSmoothed.reset (currentSampleRate, rampSeconds);
    masterMixSmoothed.reset (currentSampleRate, rampSeconds);

    masterInSmoothed.setCurrentAndTargetValue (rackflow::dbToLinearFast (masterInParam->load()));
    masterOutSmoothed.setCurrentAndTargetValue (rackflow::dbToLinearFast (masterOutParam->load()));
    masterMixSmoothed.setCurrentAndTargetValue (masterMixParam->load());

    for (auto& slot : messageThreadSlots)
        slot->prepare (currentSampleRate, currentBlockSize);

    updateTotalLatency();
}

void RackFlowAudioProcessor::releaseResources()
{
    for (auto& slot : messageThreadSlots)
        slot->releaseResources();
    masterDryDelay.reset();
    isPrepared = false;
}

void RackFlowAudioProcessor::updateMasterPeakPair (const juce::AudioBuffer<float>& buf,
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

    rackflow::atomicStoreMax (peakL, maxL);
    rackflow::atomicStoreMax (peakR, maxR);
}

void RackFlowAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (numSamples <= 0 || totalNumOutputChannels <= 0)
        return;

    // Ensure our scratch buffers are always big enough if host sends an unexpected oversized block.
    if (numSamples > masterDryScratch.getNumSamples()
        || numSamples > slotDryScratch.getNumSamples()
        || numSamples > pluginWorkScratch.getNumSamples())
    {
        return; // Safety guard: avoid allocating on audio thread.
    }

    updateMasterPeakPair (buffer, masterInPeakL, masterInPeakR);

    const bool masterBypassed = (masterBypassParam != nullptr && masterBypassParam->load() > 0.5f);
    if (masterBypassed)
    {
        updateMasterPeakPair (buffer, masterOutPeakL, masterOutPeakR);
        return;
    }

    std::shared_ptr<const ChainSnapshot> snapshot;
    {
        const juce::SpinLock::ScopedTryLockType lock (snapshotLock);
        if (lock.isLocked())
            snapshot = activeSnapshot;
    }

    if (snapshot == nullptr)
    {
        updateMasterPeakPair (buffer, masterOutPeakL, masterOutPeakR);
        return;
    }

    const int mainCh = std::min (2, buffer.getNumChannels());

    // Capture master dry signal before input gain
    for (int ch = 0; ch < mainCh; ++ch)
        masterDryScratch.copyFrom (ch, 0, buffer, ch, 0, numSamples);
    if (mainCh == 1)
        masterDryScratch.copyFrom (1, 0, buffer, 0, 0, numSamples);

    // Master Input Gain
    masterInSmoothed.setTargetValue (rackflow::dbToLinearFast (masterInParam->load()));
    masterOutSmoothed.setTargetValue (rackflow::dbToLinearFast (masterOutParam->load()));
    masterMixSmoothed.setTargetValue (masterMixParam->load());

    float* outL = buffer.getWritePointer (0);
    float* outR = (mainCh > 1) ? buffer.getWritePointer (1) : nullptr;

    if (masterInSmoothed.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = masterInSmoothed.getNextValue();
            outL[i] *= g;
            if (outR != nullptr) outR[i] *= g;
        }
    }
    else
    {
        const float g = masterInSmoothed.getCurrentValue();
        if (std::abs (g - 1.0f) > 1.0e-6f)
        {
            juce::FloatVectorOperations::multiply (outL, g, numSamples);
            if (outR != nullptr)
                juce::FloatVectorOperations::multiply (outR, g, numSamples);
        }
    }

    // Determine whether any slot is soloed in the chain
    bool anySoloActive = false;
    for (const auto& slot : snapshot->slots)
    {
        if (slot != nullptr && slot->isSoloed())
        {
            anySoloActive = true;
            break;
        }
    }

    // Process each slot sequentially in series
    int totalChainLatency = 0;
    auto* ph = getPlayHead();

    for (const auto& slot : snapshot->slots)
    {
        if (slot == nullptr)
            continue;

        if (slot->isEffectivelyActive (anySoloActive))
            totalChainLatency += slot->getPluginLatencySamples();

        slot->processSlot (buffer, midiMessages, slotDryScratch, pluginWorkScratch, ph, anySoloActive);
    }

    // Phase-align master dry signal with the active serial chain's latency
    juce::AudioBuffer<float> masterDryView (masterDryScratch.getArrayOfWritePointers(), 2, numSamples);
    masterDryDelay.processBlock (masterDryView, totalChainLatency);

    // Master Output Gain + Dry/Wet Mix
    const float* dryL = masterDryView.getReadPointer (0);
    const float* dryR = masterDryView.getReadPointer (1);

    if (masterOutSmoothed.isSmoothing() || masterMixSmoothed.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float outG = masterOutSmoothed.getNextValue();
            const float m = masterMixSmoothed.getNextValue();
            const float invM = 1.0f - m;

            outL[i] = dryL[i] * invM + (outL[i] * outG) * m;
            if (outR != nullptr)
                outR[i] = dryR[i] * invM + (outR[i] * outG) * m;
        }
    }
    else
    {
        const float outG = masterOutSmoothed.getCurrentValue();
        const float m = masterMixSmoothed.getCurrentValue();
        const float invM = 1.0f - m;

        if (m >= 0.9999f && std::abs (outG - 1.0f) <= 1.0e-6f)
        {
            // Already unity 100% wet
        }
        else if (m <= 0.0001f)
        {
            buffer.copyFrom (0, 0, dryL, numSamples);
            if (outR != nullptr)
                buffer.copyFrom (1, 0, dryR, numSamples);
        }
        else
        {
            for (int i = 0; i < numSamples; ++i)
            {
                outL[i] = dryL[i] * invM + (outL[i] * outG) * m;
                if (outR != nullptr)
                    outR[i] = dryR[i] * invM + (outR[i] * outG) * m;
            }
        }
    }

    updateMasterPeakPair (buffer, masterOutPeakL, masterOutPeakR);
}

bool RackFlowAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* RackFlowAudioProcessor::createEditor()
{
    return new RackFlowAudioProcessorEditor (*this);
}

void RackFlowAudioProcessor::timerCallback()
{
    collectRetiredSnapshots();
}

void RackFlowAudioProcessor::collectRetiredSnapshots()
{
    retiredSnapshots.erase (
        std::remove_if (retiredSnapshots.begin(),
                        retiredSnapshots.end(),
                        [] (const std::shared_ptr<const ChainSnapshot>& snap)
                        {
                            return snap.use_count() == 1;
                        }),
        retiredSnapshots.end());
}

void RackFlowAudioProcessor::publishSnapshot()
{
    auto next = std::make_shared<ChainSnapshot>();
    next->slots = messageThreadSlots;

    std::shared_ptr<const ChainSnapshot> old;
    {
        const juce::SpinLock::ScopedLockType lock (snapshotLock);
        old = std::move (activeSnapshot);
        activeSnapshot = std::move (next);
    }

    if (old != nullptr)
        retiredSnapshots.push_back (std::move (old));

    updateTotalLatency();
    structureRevision.fetch_add (1, std::memory_order_relaxed);
}

void RackFlowAudioProcessor::updateTotalLatency()
{
    bool anySolo = false;
    for (const auto& s : messageThreadSlots)
    {
        if (s != nullptr && s->isSoloed())
        {
            anySolo = true;
            break;
        }
    }

    int total = 0;
    for (const auto& s : messageThreadSlots)
    {
        if (s != nullptr && s->isEffectivelyActive (anySolo))
            total += s->getPluginLatencySamples();
    }

    lastReportedLatency.store (total, std::memory_order_relaxed);
    setLatencySamples (total);
}

uint64_t RackFlowAudioProcessor::addPluginSlot (const juce::PluginDescription& desc,
                                                int insertIndex,
                                                juce::String* errorOut)
{
    juce::String err;
    auto instance = catalog.createInstance (desc, currentSampleRate, currentBlockSize, err);
    if (instance == nullptr)
    {
        if (errorOut != nullptr)
            *errorOut = err.isNotEmpty() ? err : ("Failed to load " + desc.name);
        return 0;
    }

    return addCustomInstanceSlot (std::move (instance), desc, insertIndex);
}

uint64_t RackFlowAudioProcessor::addCustomInstanceSlot (std::unique_ptr<juce::AudioPluginInstance> instance,
                                                        const juce::PluginDescription& desc,
                                                        int insertIndex)
{
    if (instance == nullptr)
        return 0;

    const uint64_t id = nextSlotId++;
    auto slot = std::make_shared<rackflow::RackSlot> (id, desc, std::move (instance), false);
    slot->prepare (currentSampleRate, currentBlockSize);

    if (insertIndex < 0 || insertIndex >= static_cast<int> (messageThreadSlots.size()))
        messageThreadSlots.push_back (slot);
    else
        messageThreadSlots.insert (messageThreadSlots.begin() + insertIndex, slot);

    publishSnapshot();
    return id;
}

uint64_t RackFlowAudioProcessor::duplicateSlot (uint64_t slotId, juce::String* errorOut)
{
    int foundIdx = -1;
    std::shared_ptr<rackflow::RackSlot> original;
    for (size_t i = 0; i < messageThreadSlots.size(); ++i)
    {
        if (messageThreadSlots[i]->getSlotId() == slotId)
        {
            foundIdx = static_cast<int> (i);
            original = messageThreadSlots[i];
            break;
        }
    }

    if (original == nullptr || original->isMissingPlugin())
    {
        if (errorOut != nullptr)
            *errorOut = "Cannot duplicate a missing plugin slot.";
        return 0;
    }

    juce::String err;
    auto instance = catalog.createInstance (original->getDescription(), currentSampleRate, currentBlockSize, err);
    if (instance == nullptr)
    {
        if (errorOut != nullptr)
            *errorOut = err.isNotEmpty() ? err : ("Failed to duplicate " + original->getDescription().name);
        return 0;
    }

    juce::MemoryBlock state;
    original->getPluginState (state);

    const uint64_t newId = nextSlotId++;
    auto copySlot = std::make_shared<rackflow::RackSlot> (newId, original->getDescription(), std::move (instance), false);
    copySlot->prepare (currentSampleRate, currentBlockSize);
    if (state.getSize() > 0)
        copySlot->setPluginState (state.getData(), static_cast<int> (state.getSize()));

    copySlot->setBypassed (original->isBypassed());
    copySlot->setMuted (original->isMuted());
    copySlot->setSoloed (original->isSoloed());
    copySlot->setMix (original->getMix());
    copySlot->setInputGainDb (original->getInputGainDb());
    copySlot->setOutputGainDb (original->getOutputGainDb());
    copySlot->snapSmoothersToTargets();

    messageThreadSlots.insert (messageThreadSlots.begin() + foundIdx + 1, copySlot);
    publishSnapshot();
    return newId;
}

bool RackFlowAudioProcessor::removeSlot (uint64_t slotId)
{
    auto it = std::find_if (messageThreadSlots.begin(),
                            messageThreadSlots.end(),
                            [slotId] (const std::shared_ptr<rackflow::RackSlot>& s)
                            {
                                return s->getSlotId() == slotId;
                            });
    if (it == messageThreadSlots.end())
        return false;

    // Close plugin UI window BEFORE removing the slot instance!
    windowManager.closeWindow (slotId);

    messageThreadSlots.erase (it);
    publishSnapshot();
    return true;
}

bool RackFlowAudioProcessor::moveSlot (int fromIndex, int toIndex)
{
    const int n = static_cast<int> (messageThreadSlots.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex > n)
        return false;

    int target = toIndex;
    if (fromIndex < target)
        --target;
    target = std::clamp (target, 0, n - 1);

    if (fromIndex == target)
        return false;

    auto item = std::move (messageThreadSlots[static_cast<size_t> (fromIndex)]);
    messageThreadSlots.erase (messageThreadSlots.begin() + fromIndex);
    messageThreadSlots.insert (messageThreadSlots.begin() + target, std::move (item));

    publishSnapshot();
    return true;
}

void RackFlowAudioProcessor::clearAllSlots()
{
    windowManager.closeAllWindows();
    messageThreadSlots.clear();
    currentPresetName.clear();
    publishSnapshot();
}

bool RackFlowAudioProcessor::toggleSlotWindow (uint64_t slotId)
{
    if (windowManager.isWindowOpen (slotId))
    {
        windowManager.closeWindow (slotId);
        return false;
    }

    auto slot = findSlot (slotId);
    if (slot == nullptr || slot->isMissingPlugin() || slot->getInstance() == nullptr)
        return false;

    const juce::String title = slot->getDescription().name + "  —  RackFlow";
    return windowManager.openOrFocusWindow (slotId, title, slot->getInstance());
}

std::shared_ptr<rackflow::RackSlot> RackFlowAudioProcessor::findSlot (uint64_t slotId) const
{
    for (const auto& s : messageThreadSlots)
    {
        if (s != nullptr && s->getSlotId() == slotId)
            return s;
    }
    return nullptr;
}

void RackFlowAudioProcessor::setSlotBypassed (uint64_t slotId, bool bypassed)
{
    if (auto s = findSlot (slotId))
    {
        s->setBypassed (bypassed);
        updateTotalLatency();
    }
}

void RackFlowAudioProcessor::setSlotMuted (uint64_t slotId, bool muted)
{
    if (auto s = findSlot (slotId))
        s->setMuted (muted);
}

void RackFlowAudioProcessor::setSlotSoloed (uint64_t slotId, bool soloed)
{
    if (auto s = findSlot (slotId))
    {
        s->setSoloed (soloed);
        updateTotalLatency();
    }
}

void RackFlowAudioProcessor::setSlotMix (uint64_t slotId, float mix01)
{
    if (auto s = findSlot (slotId))
        s->setMix (mix01);
}

void RackFlowAudioProcessor::setSlotInputGainDb (uint64_t slotId, float db)
{
    if (auto s = findSlot (slotId))
        s->setInputGainDb (db);
}

void RackFlowAudioProcessor::setSlotOutputGainDb (uint64_t slotId, float db)
{
    if (auto s = findSlot (slotId))
        s->setOutputGainDb (db);
}

std::vector<rackflow::SlotSnapshotInfo> RackFlowAudioProcessor::getSlotSnapshots() const
{
    bool anySolo = false;
    for (const auto& s : messageThreadSlots)
    {
        if (s != nullptr && s->isSoloed())
        {
            anySolo = true;
            break;
        }
    }

    std::vector<rackflow::SlotSnapshotInfo> out;
    out.reserve (messageThreadSlots.size());

    for (const auto& s : messageThreadSlots)
    {
        if (s == nullptr)
            continue;

        rackflow::SlotSnapshotInfo info;
        info.slotId = s->getSlotId();
        info.name = s->getDescription().name.isNotEmpty() ? s->getDescription().name : "Unknown VST3";
        info.manufacturer = s->getDescription().manufacturerName;
        info.identifierString = s->getDescription().createIdentifierString();
        info.isMissing = s->isMissingPlugin();
        info.latencySamples = s->getPluginLatencySamples();
        info.bypassed = s->isBypassed();
        info.muted = s->isMuted();
        info.soloed = s->isSoloed();
        info.effectivelyBypassed = info.bypassed || (anySolo && ! info.soloed);
        info.mix = s->getMix();
        info.inputGainDb = s->getInputGainDb();
        info.outputGainDb = s->getOutputGainDb();
        info.hasOpenWindow = windowManager.isWindowOpen (info.slotId);
        info.isEditorOpen = info.hasOpenWindow;
        out.push_back (std::move (info));
    }

    return out;
}

rackflow::SlotMeterSnapshot RackFlowAudioProcessor::consumeMasterMeters() noexcept
{
    rackflow::SlotMeterSnapshot m;
    m.inL  = rackflow::atomicExchangeZero (masterInPeakL);
    m.inR  = rackflow::atomicExchangeZero (masterInPeakR);
    m.outL = rackflow::atomicExchangeZero (masterOutPeakL);
    m.outR = rackflow::atomicExchangeZero (masterOutPeakR);
    return m;
}

std::unique_ptr<juce::XmlElement> RackFlowAudioProcessor::serializeStateToXml (bool includeMasterParams)
{
    auto root = std::make_unique<juce::XmlElement> ("RackFlowState");
    root->setAttribute ("version", 1);
    if (currentPresetName.isNotEmpty())
        root->setAttribute ("presetName", currentPresetName);

    if (includeMasterParams)
    {
        auto masterState = apvts.copyState();
        if (auto masterXml = masterState.createXml())
            root->addChildElement (masterXml.release());
    }

    auto* slotsEl = root->createNewChildElement ("Slots");
    for (const auto& slot : messageThreadSlots)
    {
        if (slot == nullptr)
            continue;

        auto* slotEl = slotsEl->createNewChildElement ("Slot");
        slotEl->setAttribute ("bypassed", slot->isBypassed());
        slotEl->setAttribute ("muted", slot->isMuted());
        slotEl->setAttribute ("soloed", slot->isSoloed());
        slotEl->setAttribute ("mix", static_cast<double> (slot->getMix()));
        slotEl->setAttribute ("inputGainDb", static_cast<double> (slot->getInputGainDb()));
        slotEl->setAttribute ("outputGainDb", static_cast<double> (slot->getOutputGainDb()));

        if (auto descXml = slot->getDescription().createXml())
            slotEl->addChildElement (descXml.release());

        juce::MemoryBlock pluginState;
        slot->getPluginState (pluginState);
        if (pluginState.getSize() > 0)
        {
            auto* stateEl = slotEl->createNewChildElement ("PluginState");
            stateEl->addTextElement (pluginState.toBase64Encoding());
        }
    }

    return root;
}

bool RackFlowAudioProcessor::restoreStateFromXml (const juce::XmlElement& root,
                                                  bool restoreMasterParams,
                                                  juce::String* errorOut)
{
    if (! root.hasTagName ("RackFlowState"))
    {
        if (errorOut != nullptr)
            *errorOut = "Invalid RackFlow state/preset file.";
        return false;
    }

    windowManager.closeAllWindows();

    if (restoreMasterParams)
    {
        if (auto* masterXml = root.getChildByName (apvts.state.getType().toString()))
            apvts.replaceState (juce::ValueTree::fromXml (*masterXml));
    }

    currentPresetName = root.getStringAttribute ("presetName");

    std::vector<std::shared_ptr<rackflow::RackSlot>> restoredSlots;
    int missingCount = 0;

    if (auto* slotsEl = root.getChildByName ("Slots"))
    {
        for (auto* slotEl : slotsEl->getChildWithTagNameIterator ("Slot"))
        {
            juce::PluginDescription desc;
            bool descOk = false;
            if (auto* descXml = slotEl->getChildByName ("PLUGIN"))
                descOk = desc.loadFromXml (*descXml);

            if (! descOk)
                continue;

            juce::MemoryBlock stateBlock;
            if (auto* stateEl = slotEl->getChildByName ("PluginState"))
                stateBlock.fromBase64Encoding (stateEl->getAllSubText().trim());

            juce::String loadErr;
            std::unique_ptr<juce::AudioPluginInstance> instance;
            bool isMissing = false;

            if (! rackflow::PluginCatalog::isSelfPlugin (desc))
            {
                instance = catalog.createInstance (desc, currentSampleRate, currentBlockSize, loadErr);
            }

            if (instance == nullptr)
            {
                isMissing = true;
                ++missingCount;
            }

            const uint64_t id = nextSlotId++;
            auto slot = std::make_shared<rackflow::RackSlot> (id, desc, std::move (instance), isMissing);
            slot->prepare (currentSampleRate, currentBlockSize);

            slot->setBypassed (slotEl->getBoolAttribute ("bypassed", false));
            slot->setMuted (slotEl->getBoolAttribute ("muted", false));
            slot->setSoloed (slotEl->getBoolAttribute ("soloed", false));
            slot->setMix (static_cast<float> (slotEl->getDoubleAttribute ("mix", 1.0)));
            slot->setInputGainDb (static_cast<float> (slotEl->getDoubleAttribute ("inputGainDb", 0.0)));
            slot->setOutputGainDb (static_cast<float> (slotEl->getDoubleAttribute ("outputGainDb", 0.0)));
            slot->snapSmoothersToTargets();

            if (stateBlock.getSize() > 0)
                slot->setPluginState (stateBlock.getData(), static_cast<int> (stateBlock.getSize()));

            restoredSlots.push_back (std::move (slot));
        }
    }

    messageThreadSlots = std::move (restoredSlots);
    publishSnapshot();

    if (missingCount > 0 && errorOut != nullptr)
        *errorOut = juce::String (missingCount) + " plugin(s) not installed — kept as Missing placeholders.";

    return true;
}

void RackFlowAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = serializeStateToXml (true))
        copyXmlToBinary (*xml, destData);
}

void RackFlowAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        restoreStateFromXml (*xml, true, nullptr);
}

juce::File RackFlowAudioProcessor::getPresetsDirectory()
{
    return rackflow::getRackFlowPresetsDir();
}

bool RackFlowAudioProcessor::saveChainPresetToFile (const juce::File& file, juce::String* errorOut)
{
    auto target = file.hasFileExtension (".rfchain") ? file : file.withFileExtension (".rfchain");
    auto xml = serializeStateToXml (true);
    if (xml == nullptr)
    {
        if (errorOut != nullptr) *errorOut = "Could not serialize preset.";
        return false;
    }

    xml->setAttribute ("presetName", target.getFileNameWithoutExtension());
    if (! xml->writeTo (target))
    {
        if (errorOut != nullptr) *errorOut = "Could not write preset file.";
        return false;
    }

    return true;
}

bool RackFlowAudioProcessor::loadChainPresetFromFile (const juce::File& file, juce::String* errorOut)
{
    if (! file.existsAsFile())
    {
        if (errorOut != nullptr) *errorOut = "Preset file does not exist.";
        return false;
    }

    auto xml = juce::parseXML (file);
    if (xml == nullptr)
    {
        if (errorOut != nullptr) *errorOut = "Failed to parse preset XML.";
        return false;
    }

    const bool ok = restoreStateFromXml (*xml, true, errorOut);
    if (ok)
        currentPresetName = file.getFileNameWithoutExtension();
    return ok;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RackFlowAudioProcessor();
}
