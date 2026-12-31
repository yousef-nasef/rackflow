#include "ui/RackListComponent.h"

namespace rackflow
{

RackListComponent::RackListComponent (RackFlowAudioProcessor& proc)
    : processor (proc)
{
    viewport.setViewedComponent (&canvas, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);

    syncWithProcessor (true);
}

void RackListComponent::paint (juce::Graphics& g)
{
    g.fillAll (Colors::canvas);

    if (cards.empty())
    {
        auto area = getLocalBounds().reduced (40);
        const int cy = area.getCentreY();

        g.setColour (Colors::border);
        g.drawRoundedRectangle (area.withSizeKeepingCentre (380, 146).toFloat(), 12.0f, 1.5f);

        g.setColour (Colors::textPrimary);
        g.setFont (makeFont (16.0f, juce::Font::bold));
        g.drawText ("Your Effect Rack is Empty", area.getX(), cy - 42, area.getWidth(), 24, juce::Justification::centred);

        g.setColour (Colors::textSecondary);
        g.setFont (makeFont (12.5f));
        g.drawText ("Drag a VST3 plugin from the browser, double-click it,", area.getX(), cy - 10, area.getWidth(), 20, juce::Justification::centred);
        g.drawText ("or drop a .vst3 bundle directly from Windows Explorer.", area.getX(), cy + 12, area.getWidth(), 20, juce::Justification::centred);

        g.setColour (Colors::accent);
        g.setFont (makeFont (11.5f, juce::Font::bold));
        g.drawText ("Chain unlimited plugins in a single FL Studio mixer slot", area.getX(), cy + 40, area.getWidth(), 20, juce::Justification::centred);
    }

    if (fileDragActive && cards.empty())
    {
        g.setColour (Colors::accent.withAlpha (0.35f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (8.0f), 10.0f, 2.5f);
    }
}

void RackListComponent::paintOverChildren (juce::Graphics& g)
{
    if (dropInsertIndex >= 0)
    {
        const int y = insertionLineY();
        if (y >= 0 && y <= getHeight())
        {
            g.setColour (Colors::accent.withAlpha (0.28f));
            g.fillRoundedRectangle (static_cast<float> (kPadding), static_cast<float> (y - 3),
                                    static_cast<float> (getWidth() - kPadding * 2), 6.0f, 3.0f);

            g.setColour (Colors::accent);
            g.fillRoundedRectangle (static_cast<float> (kPadding), static_cast<float> (y - 1),
                                    static_cast<float> (getWidth() - kPadding * 2), 2.5f, 1.25f);

            g.fillEllipse (static_cast<float> (kPadding - 3), static_cast<float> (y - 4), 8.0f, 8.0f);
            g.fillEllipse (static_cast<float> (getWidth() - kPadding - 5), static_cast<float> (y - 4), 8.0f, 8.0f);
        }
    }
}

void RackListComponent::resized()
{
    viewport.setBounds (getLocalBounds());
    layoutCards();
}

void RackListComponent::layoutCards()
{
    const int scrollBarW = viewport.getScrollBarThickness();
    const int viewW = juce::jmax (260, viewport.getWidth() - scrollBarW);
    const int cardW = viewW - kPadding * 2;

    int y = kPadding;
    for (size_t i = 0; i < cards.size(); ++i)
    {
        cards[i]->setSlotIndex (static_cast<int> (i));
        cards[i]->setBounds (kPadding, y, cardW, kCardHeight);
        y += kCardHeight + kCardGap;
    }

    const int totalH = juce::jmax (viewport.getHeight(), y + kPadding - kCardGap);
    canvas.setSize (viewW, totalH);
}

void RackListComponent::rebuildCards (const std::vector<SlotSnapshotInfo>& snapshots)
{
    canvas.removeAllChildren();
    cards.clear();

    for (size_t i = 0; i < snapshots.size(); ++i)
    {
        const auto& info = snapshots[i];
        auto card = std::make_unique<SlotCardComponent> (info.slotId, static_cast<int> (i));
        card->applySnapshot (info);

        card->onToggleWindow = [this] (uint64_t id)
        {
            processor.toggleSlotWindow (id);
            syncWithProcessor (false);
        };
        card->onBypassChanged = [this] (uint64_t id, bool b)
        {
            processor.setSlotBypassed (id, b);
            syncWithProcessor (false);
        };
        card->onMuteChanged = [this] (uint64_t id, bool m)
        {
            processor.setSlotMuted (id, m);
            syncWithProcessor (false);
        };
        card->onSoloChanged = [this] (uint64_t id, bool s)
        {
            processor.setSlotSoloed (id, s);
            syncWithProcessor (false);
        };
        card->onMixChanged = [this] (uint64_t id, float v)
        {
            processor.setSlotMix (id, v);
        };
        card->onInputGainChanged = [this] (uint64_t id, float db)
        {
            processor.setSlotInputGainDb (id, db);
        };
        card->onOutputGainChanged = [this] (uint64_t id, float db)
        {
            processor.setSlotOutputGainDb (id, db);
        };
        card->onRemove = [this] (uint64_t id)
        {
            processor.removeSlot (id);
            syncWithProcessor (true);
        };
        card->onDuplicate = [this] (uint64_t id)
        {
            juce::String err;
            if (processor.duplicateSlot (id, &err) == 0 && onToast)
                onToast (err.isNotEmpty() ? err : "Failed to duplicate slot", true);
            syncWithProcessor (true);
        };
        card->onMoveRelative = [this] (int fromIdx, int toIdx)
        {
            processor.moveSlot (fromIdx, toIdx);
            syncWithProcessor (true);
        };

        canvas.addAndMakeVisible (*card);
        cards.push_back (std::move (card));
    }

    layoutCards();
    repaint();
}

void RackListComponent::syncWithProcessor (bool forceRebuild)
{
    const uint64_t rev = processor.getStructureRevision();
    const auto snapshots = processor.getSlotSnapshots();

    bool idOrderMatches = (snapshots.size() == cards.size());
    if (idOrderMatches)
    {
        for (size_t i = 0; i < snapshots.size(); ++i)
        {
            if (cards[i]->getSlotId() != snapshots[i].slotId)
            {
                idOrderMatches = false;
                break;
            }
        }
    }

    if (forceRebuild || rev != lastRevision || ! idOrderMatches)
    {
        lastRevision = rev;
        rebuildCards (snapshots);
    }
    else
    {
        for (size_t i = 0; i < cards.size(); ++i)
            cards[i]->applySnapshot (snapshots[i]);
    }
}

void RackListComponent::updateMeters()
{
    for (auto& card : cards)
    {
        if (auto slot = processor.findSlot (card->getSlotId()))
            card->updateMeters (slot->consumeMeters());
    }
}

int RackListComponent::computeInsertIndexForLocalY (int localY) const
{
    if (cards.empty())
        return 0;

    const int scrollY = viewport.getViewPositionY();
    const int contentY = localY + scrollY;

    for (size_t i = 0; i < cards.size(); ++i)
    {
        const int cardCenter = cards[i]->getBounds().getCentreY();
        if (contentY < cardCenter)
            return static_cast<int> (i);
    }

    return static_cast<int> (cards.size());
}

int RackListComponent::insertionLineY() const
{
    if (dropInsertIndex < 0)
        return -1;

    const int scrollY = viewport.getViewPositionY();
    if (cards.empty())
        return kPadding;

    if (dropInsertIndex <= 0)
        return cards.front()->getY() - kCardGap / 2 - scrollY;

    if (dropInsertIndex >= static_cast<int> (cards.size()))
        return cards.back()->getBottom() + kCardGap / 2 - scrollY;

    return cards[static_cast<size_t> (dropInsertIndex)]->getY() - kCardGap / 2 - scrollY;
}

bool RackListComponent::isInterestedInDragSource (const SourceDetails& details)
{
    const juce::String desc = details.description.toString();
    return desc.startsWith ("MOVE_SLOT:") || desc.startsWith ("PLUGIN_DESC:");
}

void RackListComponent::itemDragEnter (const SourceDetails& details)
{
    dropInsertIndex = computeInsertIndexForLocalY (details.localPosition.y);
    repaint();
}

void RackListComponent::itemDragMove (const SourceDetails& details)
{
    const int idx = computeInsertIndexForLocalY (details.localPosition.y);
    if (idx != dropInsertIndex)
    {
        dropInsertIndex = idx;
        repaint();
    }
}

void RackListComponent::itemDragExit (const SourceDetails&)
{
    dropInsertIndex = -1;
    repaint();
}

void RackListComponent::itemDropped (const SourceDetails& details)
{
    const int insertIdx = computeInsertIndexForLocalY (details.localPosition.y);
    dropInsertIndex = -1;

    const juce::String payload = details.description.toString();

    if (payload.startsWith ("MOVE_SLOT:"))
    {
        const int fromIdx = payload.fromFirstOccurrenceOf ("MOVE_SLOT:", false, false).getIntValue();
        processor.moveSlot (fromIdx, insertIdx);
        syncWithProcessor (true);
    }
    else if (payload.startsWith ("PLUGIN_DESC:"))
    {
        const juce::String idStr = payload.fromFirstOccurrenceOf ("PLUGIN_DESC:", false, false);
        if (auto desc = processor.getCatalog().findByIdentifier (idStr))
        {
            juce::String err;
            const uint64_t newId = processor.addPluginSlot (*desc, insertIdx, &err);
            if (newId == 0 && onToast)
                onToast (err.isNotEmpty() ? err : ("Failed to load " + desc->name), true);
            else if (onToast)
                onToast ("Added " + desc->name, false);
            syncWithProcessor (true);
        }
    }

    repaint();
}

bool RackListComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        if (f.endsWithIgnoreCase (".vst3") && ! PluginCatalog::isSelfPluginFile (f))
            return true;
    }
    return false;
}

void RackListComponent::fileDragEnter (const juce::StringArray&, int, int y)
{
    fileDragActive = true;
    dropInsertIndex = computeInsertIndexForLocalY (y);
    repaint();
}

void RackListComponent::fileDragMove (const juce::StringArray&, int, int y)
{
    dropInsertIndex = computeInsertIndexForLocalY (y);
    repaint();
}

void RackListComponent::fileDragExit (const juce::StringArray&)
{
    fileDragActive = false;
    dropInsertIndex = -1;
    repaint();
}

void RackListComponent::filesDropped (const juce::StringArray& files, int, int y)
{
    int insertIdx = computeInsertIndexForLocalY (y);
    fileDragActive = false;
    dropInsertIndex = -1;

    int addedCount = 0;
    for (const auto& path : files)
    {
        if (! path.endsWithIgnoreCase (".vst3"))
            continue;

        if (PluginCatalog::isSelfPluginFile (path))
        {
            if (onToast) onToast ("Cannot load RackFlow inside itself.", true);
            continue;
        }

        juce::OwnedArray<juce::PluginDescription> found;
        if (processor.getCatalog().scanSingleFile (path, found))
        {
            for (auto* desc : found)
            {
                juce::String err;
                if (processor.addPluginSlot (*desc, insertIdx, &err) != 0)
                {
                    ++insertIdx;
                    ++addedCount;
                }
                else if (onToast)
                {
                    onToast (err.isNotEmpty() ? err : ("Failed to load " + desc->name), true);
                }
            }
        }
    }

    if (addedCount > 0 && onToast)
        onToast ("Loaded " + juce::String (addedCount) + " VST3 plugin(s)", false);

    syncWithProcessor (true);
    repaint();
}

} // namespace rackflow
