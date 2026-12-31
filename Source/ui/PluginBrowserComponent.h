#pragma once

#include <JuceHeader.h>
#include "engine/PluginCatalog.h"
#include "ui/RackLookAndFeel.h"
#include <functional>

namespace rackflow
{

class PluginBrowserComponent : public juce::Component,
                               public juce::ChangeListener,
                               private juce::ListBoxModel
{
public:
    explicit PluginBrowserComponent (PluginCatalog& catalogIn);
    ~PluginBrowserComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    void focusSearchBox();
    void refreshList();

    std::function<void (const juce::PluginDescription&)> onAddPlugin;

private:
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    juce::Component* refreshComponentForRow (int rowNumber, bool isRowSelected, juce::Component* existingComponentToUpdate) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& selectedRows) override;

    void showScanMenu();
    void showFoldersDialog();

    class PluginRowComponent;

    PluginCatalog& catalog;
    juce::Array<juce::PluginDescription> filteredPlugins;

    juce::TextEditor searchBox;
    juce::TextButton clearSearchBtn { "x" };
    juce::TextButton favFilterBtn { "Favs" };
    juce::TextButton fxOnlyBtn { "FX Only" };
    juce::Label countLabel;

    juce::ListBox listBox { "PluginList", this };

    juce::TextButton scanBtn { "Scan VST3" };
    juce::TextButton foldersBtn { "Folders" };
    juce::TextButton cancelScanBtn { "Cancel" };
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label scanStatusLabel;

    std::unique_ptr<juce::FileChooser> folderChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginBrowserComponent)
};

} // namespace rackflow
