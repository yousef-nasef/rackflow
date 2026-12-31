#include "ui/PluginBrowserComponent.h"

namespace rackflow
{

class PluginBrowserComponent::PluginRowComponent : public juce::Component
{
public:
    PluginRowComponent (PluginBrowserComponent& ownerIn) : owner (ownerIn)
    {
        favBtn.setButtonText (juce::CharPointer_UTF8 ("\xe2\x98\x86")); // ☆
        favBtn.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        favBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colours::transparentBlack);
        favBtn.setColour (juce::TextButton::textColourOffId, Colors::textMuted);
        favBtn.setColour (juce::TextButton::textColourOnId, Colors::soloAmber);
        favBtn.setTooltip ("Toggle favorite");
        favBtn.onClick = [this]
        {
            if (hasPlugin)
            {
                owner.catalog.toggleFavorite (desc.createIdentifierString());
                owner.refreshList();
            }
        };
        addAndMakeVisible (favBtn);

        addBtn.setButtonText ("+");
        addBtn.setColour (juce::TextButton::buttonColourId, Colors::cardBg);
        addBtn.setColour (juce::TextButton::buttonOnColourId, Colors::accentDim);
        addBtn.setColour (juce::TextButton::textColourOffId, Colors::accent);
        addBtn.setTooltip ("Add to rack");
        addBtn.onClick = [this]
        {
            if (hasPlugin && owner.onAddPlugin)
                owner.onAddPlugin (desc);
        };
        addAndMakeVisible (addBtn);
    }

    void update (const juce::PluginDescription& d, bool isFav, bool selected)
    {
        desc = d;
        hasPlugin = true;
        isFavorite = isFav;
        isSelected = selected;

        favBtn.setToggleState (isFav, juce::dontSendNotification);
        favBtn.setButtonText (isFav ? juce::CharPointer_UTF8 ("\xe2\x98\x85") : juce::CharPointer_UTF8 ("\xe2\x98\x86"));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (! hasPlugin)
            return;

        auto bounds = getLocalBounds().toFloat().reduced (2.0f, 1.0f);
        if (isSelected)
        {
            g.setColour (Colors::accentDim.withAlpha (0.55f));
            g.fillRoundedRectangle (bounds, 5.0f);
        }
        else if (isHovered)
        {
            g.setColour (Colors::cardHover);
            g.fillRoundedRectangle (bounds, 5.0f);
        }

        const int textLeft = 28;
        const int textRight = getWidth() - 32;
        const int textW = juce::jmax (10, textRight - textLeft);

        g.setColour (Colors::textPrimary);
        g.setFont (makeFont (12.5f, juce::Font::bold));
        g.drawText (desc.name, textLeft, 6, textW, 16, juce::Justification::centredLeft, true);

        juce::String sub = desc.manufacturerName;
        if (desc.category.isNotEmpty())
            sub += (sub.isNotEmpty() ? "  •  " : "") + desc.category;
        if (desc.isInstrument)
            sub += "  •  Synth";

        g.setColour (Colors::textMuted);
        g.setFont (makeFont (10.5f));
        g.drawText (sub, textLeft, 22, textW, 14, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        const int cy = getHeight() / 2;
        favBtn.setBounds (4, cy - 11, 22, 22);
        addBtn.setBounds (getWidth() - 28, cy - 11, 22, 22);
    }

    void mouseEnter (const juce::MouseEvent&) override { isHovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { isHovered = false; repaint(); }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (hasPlugin && owner.onAddPlugin)
            owner.onAddPlugin (desc);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! hasPlugin || e.getDistanceFromDragStart() < 6)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
        {
            if (! container->isDragAndDropActive())
                container->startDragging ("PLUGIN_DESC:" + desc.createIdentifierString(), this);
        }
    }

private:
    PluginBrowserComponent& owner;
    juce::PluginDescription desc;
    bool hasPlugin = false;
    bool isFavorite = false;
    bool isSelected = false;
    bool isHovered = false;

    juce::TextButton favBtn;
    juce::TextButton addBtn;
};

PluginBrowserComponent::PluginBrowserComponent (PluginCatalog& catalogIn)
    : catalog (catalogIn)
{
    searchBox.setTextToShowWhenEmpty ("Search VST3 plugins... (Ctrl+F)", Colors::textMuted);
    searchBox.setFont (makeFont (12.5f));
    searchBox.onTextChange = [this] { refreshList(); };
    addAndMakeVisible (searchBox);

    clearSearchBtn.setColour (juce::TextButton::buttonColourId, Colors::trackBg);
    clearSearchBtn.setColour (juce::TextButton::textColourOffId, Colors::textSecondary);
    clearSearchBtn.onClick = [this]
    {
        searchBox.clear();
        refreshList();
    };
    addAndMakeVisible (clearSearchBtn);

    favFilterBtn.setClickingTogglesState (true);
    favFilterBtn.setColour (juce::TextButton::buttonColourId, Colors::cardBg);
    favFilterBtn.setColour (juce::TextButton::buttonOnColourId, Colors::soloAmber.withAlpha (0.28f));
    favFilterBtn.setColour (juce::TextButton::textColourOnId, Colors::soloAmber);
    favFilterBtn.onClick = [this] { refreshList(); };
    addAndMakeVisible (favFilterBtn);

    fxOnlyBtn.setClickingTogglesState (true);
    fxOnlyBtn.setToggleState (true, juce::dontSendNotification);
    fxOnlyBtn.setColour (juce::TextButton::buttonColourId, Colors::cardBg);
    fxOnlyBtn.setColour (juce::TextButton::buttonOnColourId, Colors::accentDim);
    fxOnlyBtn.setColour (juce::TextButton::textColourOnId, Colors::accent);
    fxOnlyBtn.onClick = [this] { refreshList(); };
    addAndMakeVisible (fxOnlyBtn);

    countLabel.setFont (makeFont (10.5f));
    countLabel.setColour (juce::Label::textColourId, Colors::textMuted);
    countLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (countLabel);

    listBox.setRowHeight (42);
    listBox.setColour (juce::ListBox::backgroundColourId, Colors::sidebarBg);
    addAndMakeVisible (listBox);

    scanBtn.setColour (juce::TextButton::buttonColourId, Colors::accentDim);
    scanBtn.setColour (juce::TextButton::textColourOffId, Colors::textPrimary);
    scanBtn.onClick = [this] { showScanMenu(); };
    addAndMakeVisible (scanBtn);

    foldersBtn.setColour (juce::TextButton::buttonColourId, Colors::cardBg);
    foldersBtn.onClick = [this] { showFoldersDialog(); };
    addAndMakeVisible (foldersBtn);

    cancelScanBtn.setColour (juce::TextButton::buttonColourId, Colors::muteRed.withAlpha (0.25f));
    cancelScanBtn.setColour (juce::TextButton::textColourOffId, Colors::textPrimary);
    cancelScanBtn.onClick = [this] { catalog.cancelScan(); };
    addChildComponent (cancelScanBtn);

    progressBar.setColour (juce::ProgressBar::backgroundColourId, Colors::trackBg);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, Colors::accent);
    progressBar.setPercentageDisplay (false);
    addChildComponent (progressBar);

    scanStatusLabel.setFont (makeFont (10.5f));
    scanStatusLabel.setColour (juce::Label::textColourId, Colors::textSecondary);
    scanStatusLabel.setJustificationType (juce::Justification::centredLeft);
    addChildComponent (scanStatusLabel);

    catalog.addChangeListener (this);
    refreshList();
}

PluginBrowserComponent::~PluginBrowserComponent()
{
    catalog.removeChangeListener (this);
}

void PluginBrowserComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshList();
}

void PluginBrowserComponent::focusSearchBox()
{
    searchBox.grabKeyboardFocus();
    searchBox.selectAll();
}

void PluginBrowserComponent::refreshList()
{
    filteredPlugins = catalog.getFilteredPlugins (
        searchBox.getText(),
        favFilterBtn.getToggleState(),
        fxOnlyBtn.getToggleState());

    listBox.updateContent();
    listBox.repaint();

    countLabel.setText (juce::String (filteredPlugins.size()) + " VST3", juce::dontSendNotification);

    const bool scanning = catalog.isScanning();
    progressBar.setVisible (scanning);
    scanStatusLabel.setVisible (scanning);
    cancelScanBtn.setVisible (scanning);
    scanBtn.setVisible (! scanning);
    foldersBtn.setVisible (! scanning);

    if (scanning)
    {
        progressValue = static_cast<double> (catalog.getScanProgress());
        scanStatusLabel.setText (catalog.getCurrentScanPluginName(), juce::dontSendNotification);
    }

    resized();
}

int PluginBrowserComponent::getNumRows()
{
    return filteredPlugins.size();
}

void PluginBrowserComponent::paintListBoxItem (int, juce::Graphics&, int, int, bool) {}

juce::Component* PluginBrowserComponent::refreshComponentForRow (int rowNumber,
                                                                   bool isRowSelected,
                                                                   juce::Component* existingComponentToUpdate)
{
    auto* row = dynamic_cast<PluginRowComponent*> (existingComponentToUpdate);
    if (row == nullptr)
        row = new PluginRowComponent (*this);

    if (juce::isPositiveAndBelow (rowNumber, filteredPlugins.size()))
    {
        const auto& desc = filteredPlugins.getReference (rowNumber);
        row->update (desc, catalog.isFavorite (desc.createIdentifierString()), isRowSelected);
    }

    return row;
}

void PluginBrowserComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, filteredPlugins.size()) && onAddPlugin)
        onAddPlugin (filteredPlugins.getReference (row));
}

juce::var PluginBrowserComponent::getDragSourceDescription (const juce::SparseSet<int>& selectedRows)
{
    if (selectedRows.isEmpty())
        return {};

    const int row = selectedRows[0];
    if (juce::isPositiveAndBelow (row, filteredPlugins.size()))
        return "PLUGIN_DESC:" + filteredPlugins.getReference (row).createIdentifierString();

    return {};
}

void PluginBrowserComponent::paint (juce::Graphics& g)
{
    g.fillAll (Colors::sidebarBg);

    // Right separator
    g.setColour (Colors::border);
    g.drawVerticalLine (getWidth() - 1, 0.0f, static_cast<float> (getHeight()));

    // Footer separator
    g.drawHorizontalLine (getHeight() - 52, 0.0f, static_cast<float> (getWidth()));

    if (filteredPlugins.isEmpty() && ! catalog.isScanning())
    {
        auto area = listBox.getBounds().reduced (20);
        g.setColour (Colors::textMuted);
        g.setFont (makeFont (12.0f));
        const juce::String msg = (catalog.getKnownPlugins().getNumTypes() == 0)
                                     ? "No VST3 plugins scanned yet.\nClick \"Scan VST3\" below."
                                     : "No plugins match your filter.";
        g.drawFittedText (msg, area, juce::Justification::centred, 3);
    }
}

void PluginBrowserComponent::resized()
{
    const int pad = 10;
    const int w = getWidth();

    // Search row
    clearSearchBtn.setBounds (w - pad - 24, pad, 24, 28);
    searchBox.setBounds (pad, pad, w - pad * 2 - 28, 28);

    // Filter row
    const int fy = pad + 34;
    favFilterBtn.setBounds (pad, fy, 58, 24);
    fxOnlyBtn.setBounds (pad + 64, fy, 64, 24);
    countLabel.setBounds (pad + 132, fy, w - pad * 2 - 132, 24);

    // Footer area (52px)
    const int footerTop = getHeight() - 52;
    listBox.setBounds (1, fy + 30, w - 2, juce::jmax (20, footerTop - (fy + 32)));

    if (catalog.isScanning())
    {
        scanStatusLabel.setBounds (pad, footerTop + 5, w - pad * 2 - 60, 16);
        cancelScanBtn.setBounds (w - pad - 56, footerTop + 13, 56, 26);
        progressBar.setBounds (pad, footerTop + 26, w - pad * 2 - 62, 12);
    }
    else
    {
        const int btnH = 30;
        const int by = footerTop + 11;
        const int foldersW = 72;
        scanBtn.setBounds (pad, by, w - pad * 2 - foldersW - 6, btnH);
        foldersBtn.setBounds (w - pad - foldersW, by, foldersW, btnH);
    }
}

void PluginBrowserComponent::showScanMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Quick Scan (New/Changed VST3)");
    menu.addItem (2, "Full Rescan (Clear Cache & Scan All)");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&scanBtn),
                        [this] (int result)
                        {
                            if (result == 1)
                                catalog.startScan (false);
                            else if (result == 2)
                                catalog.startScan (true);
                        });
}

void PluginBrowserComponent::showFoldersDialog()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Default VST3 Folders (Read-Only)");
    int itemId = 100;
    for (const auto& def : PluginCatalog::getDefaultSearchFolders())
    {
        const bool exists = juce::File (def).isDirectory();
        menu.addItem (itemId++, (exists ? "[OK] " : "[--] ") + def, false);
    }

    const auto& custom = catalog.getCustomSearchFolders();
    if (! custom.isEmpty())
    {
        menu.addSeparator();
        menu.addSectionHeader ("Custom Folders (Click to Remove)");
        for (int i = 0; i < custom.size(); ++i)
            menu.addItem (200 + i, "Remove: " + custom[i]);
    }

    menu.addSeparator();
    menu.addItem (1, "Add Custom VST3 Folder...");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&foldersBtn),
                        [this] (int result)
                        {
                            if (result == 1)
                            {
                                folderChooser = std::make_unique<juce::FileChooser> (
                                    "Select VST3 Plugin Folder");
                                folderChooser->launchAsync (
                                    juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                    [this] (const juce::FileChooser& chooser)
                                    {
                                        auto dir = chooser.getResult();
                                        if (dir.isDirectory())
                                        {
                                            catalog.addCustomSearchFolder (dir.getFullPathName());
                                            catalog.startScan (false);
                                        }
                                    });
                            }
                            else if (result >= 200)
                            {
                                catalog.removeCustomSearchFolder (result - 200);
                            }
                        });
}

} // namespace rackflow
