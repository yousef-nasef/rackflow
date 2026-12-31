#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/RackLookAndFeel.h"
#include "ui/SlotCardComponent.h"
#include <functional>
#include <memory>
#include <vector>

namespace rackflow
{

class RackListComponent : public juce::Component,
                          public juce::DragAndDropTarget,
                          public juce::FileDragAndDropTarget
{
public:
    explicit RackListComponent (RackFlowAudioProcessor& proc);
    ~RackListComponent() override = default;

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;

    void syncWithProcessor (bool forceRebuild = false);
    void updateMeters();

    // DragAndDropTarget (internal browser + slot reorder)
    bool isInterestedInDragSource (const SourceDetails& details) override;
    void itemDragEnter (const SourceDetails& details) override;
    void itemDragMove (const SourceDetails& details) override;
    void itemDragExit (const SourceDetails& details) override;
    void itemDropped (const SourceDetails& details) override;

    // FileDragAndDropTarget (.vst3 from Windows Explorer)
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int y) override;
    void fileDragMove (const juce::StringArray&, int, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    std::function<void (const juce::String& message, bool isError)> onToast;

private:
    class SlotsCanvas : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override {}
    };

    int computeInsertIndexForLocalY (int localY) const;
    int insertionLineY() const;
    void layoutCards();
    void rebuildCards (const std::vector<SlotSnapshotInfo>& snapshots);

    RackFlowAudioProcessor& processor;
    juce::Viewport viewport;
    SlotsCanvas canvas;
    std::vector<std::unique_ptr<SlotCardComponent>> cards;

    uint64_t lastRevision = 0;
    int dropInsertIndex = -1;
    bool fileDragActive = false;

    static constexpr int kCardHeight = 74;
    static constexpr int kCardGap = 8;
    static constexpr int kPadding = 14;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackListComponent)
};

} // namespace rackflow
