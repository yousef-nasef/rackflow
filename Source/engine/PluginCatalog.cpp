#include "engine/PluginCatalog.h"
#include "engine/RackSlot.h"

namespace rackflow
{

PluginCatalog::PluginCatalog()
{
    // JUCE 8.0.18: addDefaultFormats() is deleted; register VST3 format explicitly.
    formatManager.addFormat (std::make_unique<juce::VST3PluginFormat>());

    loadSettings();
    loadCatalog();

    // Remove any accidental self-entries from stale caches.
    const auto types = knownPlugins.getTypes();
    for (const auto& t : types)
    {
        if (isSelfPlugin (t))
            knownPlugins.removeType (t);
    }
}

PluginCatalog::~PluginCatalog()
{
    cancelScan();
    saveCatalog();
    saveSettings();
}

bool PluginCatalog::isSelfPluginFile (const juce::String& fileOrIdentifier)
{
    if (fileOrIdentifier.isEmpty())
        return false;

    const juce::String lower = fileOrIdentifier.toLowerCase();
    const juce::String fileName = juce::File (fileOrIdentifier).getFileNameWithoutExtension().toLowerCase();

    if (fileName == "rackflow")
        return true;
    if (lower.contains ("rackflow.vst3"))
        return true;
    if (lower.contains ("com.rackflowaudio.rackflow"))
        return true;
    return false;
}

bool PluginCatalog::isSelfPlugin (const juce::PluginDescription& desc)
{
    if (desc.name.equalsIgnoreCase ("RackFlow"))
        return true;
    if (desc.manufacturerName.equalsIgnoreCase ("RackFlow Audio") && desc.name.containsIgnoreCase ("RackFlow"))
        return true;
    if (desc.uniqueId == static_cast<int> ('Rkf1'))
        return true;
    if (isSelfPluginFile (desc.fileOrIdentifier))
        return true;
    return false;
}

juce::StringArray PluginCatalog::getDefaultSearchFolders()
{
    juce::StringArray paths;

   #if JUCE_WINDOWS
    paths.addIfNotAlreadyThere ("C:\\Program Files\\Common Files\\VST3");

    const juce::String localAppData = juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", {});
    if (localAppData.isNotEmpty())
        paths.addIfNotAlreadyThere (juce::File (localAppData).getChildFile ("Programs\\Common\\VST3").getFullPathName());
    else
        paths.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                        .getParentDirectory()
                                        .getChildFile ("Local\\Programs\\Common\\VST3")
                                        .getFullPathName());
   #elif JUCE_MAC
    paths.addIfNotAlreadyThere ("/Library/Audio/Plug-Ins/VST3");
    paths.addIfNotAlreadyThere ("~/Library/Audio/Plug-Ins/VST3");
   #else
    paths.addIfNotAlreadyThere ("/usr/lib/vst3");
    paths.addIfNotAlreadyThere ("/usr/local/lib/vst3");
    paths.addIfNotAlreadyThere ("~/.vst3");
   #endif

    return paths;
}

juce::FileSearchPath PluginCatalog::getEffectiveSearchPaths() const
{
    juce::FileSearchPath searchPath;

    for (const auto& p : getDefaultSearchFolders())
    {
        juce::File f (p);
        if (f.isDirectory())
            searchPath.addIfNotAlreadyThere (f);
    }

    for (const auto& p : customSearchFolders)
    {
        juce::File f (p);
        if (f.isDirectory())
            searchPath.addIfNotAlreadyThere (f);
    }

    return searchPath;
}

void PluginCatalog::addCustomSearchFolder (const juce::String& folderPath)
{
    const juce::String trimmed = folderPath.trim();
    if (trimmed.isEmpty())
        return;

    customSearchFolders.addIfNotAlreadyThere (trimmed);
    saveSettings();
    sendChangeMessage();
}

void PluginCatalog::removeCustomSearchFolder (int index)
{
    if (juce::isPositiveAndBelow (index, customSearchFolders.size()))
    {
        customSearchFolders.remove (index);
        saveSettings();
        sendChangeMessage();
    }
}

bool PluginCatalog::isFavorite (const juce::String& identifierString) const
{
    return favoriteIds.contains (identifierString);
}

void PluginCatalog::toggleFavorite (const juce::String& identifierString)
{
    const int idx = favoriteIds.indexOf (identifierString);
    if (idx >= 0)
        favoriteIds.remove (idx);
    else
        favoriteIds.add (identifierString);

    saveSettings();
    sendChangeMessage();
}

juce::Array<juce::PluginDescription> PluginCatalog::getFilteredPlugins (const juce::String& searchText,
                                                                          bool favoritesOnly,
                                                                          bool fxOnly) const
{
    juce::Array<juce::PluginDescription> results;
    const juce::String query = searchText.trim().toLowerCase();

    auto all = knownPlugins.getTypes();
    for (const auto& desc : all)
    {
        if (isSelfPlugin (desc))
            continue;

        if (fxOnly && desc.isInstrument)
            continue;

        const juce::String idStr = desc.createIdentifierString();
        if (favoritesOnly && ! favoriteIds.contains (idStr))
            continue;

        if (query.isNotEmpty())
        {
            const bool matches = desc.name.toLowerCase().contains (query)
                              || desc.manufacturerName.toLowerCase().contains (query)
                              || desc.category.toLowerCase().contains (query);
            if (! matches)
                continue;
        }

        results.add (desc);
    }

    struct NameComparator
    {
        static int compareElements (const juce::PluginDescription& a, const juce::PluginDescription& b)
        {
            return a.name.compareIgnoreCase (b.name);
        }
    };
    NameComparator comp;
    results.sort (comp);
    return results;
}

std::unique_ptr<juce::PluginDescription> PluginCatalog::findByIdentifier (const juce::String& identifierString) const
{
    auto found = knownPlugins.getTypeForIdentifierString (identifierString);
    if (found != nullptr && ! isSelfPlugin (*found))
        return found;
    return nullptr;
}

std::unique_ptr<juce::AudioPluginInstance> PluginCatalog::createInstance (const juce::PluginDescription& desc,
                                                                          double sampleRate,
                                                                          int blockSize,
                                                                          juce::String& errorOut) const
{
    if (isSelfPlugin (desc))
    {
        errorOut = "RackFlow cannot load itself inside a rack slot.";
        return nullptr;
    }

    const double safeSr = (sampleRate > 0.0) ? sampleRate : 44100.0;
    const int safeBlock = (blockSize > 0) ? blockSize : 512;

    auto instance = formatManager.createPluginInstance (desc, safeSr, safeBlock, errorOut);
    if (instance != nullptr)
    {
        RackSlot::configureStereoBusLayout (*instance);
    }
    return instance;
}

bool PluginCatalog::scanSingleFile (const juce::String& filePath, juce::OwnedArray<juce::PluginDescription>& found)
{
    if (isSelfPluginFile (filePath))
        return false;

    if (formatManager.getNumFormats() <= 0)
        return false;

    auto* format = formatManager.getFormat (0);
    if (format == nullptr)
        return false;

    const bool added = knownPlugins.scanAndAddFile (filePath, true, found, *format);
    for (int i = found.size() - 1; i >= 0; --i)
    {
        if (isSelfPlugin (*found[i]))
        {
            knownPlugins.removeType (*found[i]);
            found.remove (i);
        }
    }

    if (added)
    {
        saveCatalog();
        sendChangeMessage();
    }
    return ! found.isEmpty();
}

void PluginCatalog::startScan (bool fullRescan)
{
    if (scanner != nullptr)
        return;

    if (formatManager.getNumFormats() <= 0)
        return;

    auto* vst3Format = formatManager.getFormat (0);
    if (vst3Format == nullptr)
        return;

    if (fullRescan)
    {
        knownPlugins.clear();
        knownPlugins.clearBlacklistedFiles();
    }

    scanFullRescan = fullRescan;
    scanProgress = 0.0f;
    lastFailedCount = 0;
    currentScanName = "Searching VST3 folders...";

    const auto searchPaths = getEffectiveSearchPaths();
    auto deadMansPedal = getDeadMansPedalFile();

    scanner = std::make_unique<juce::PluginDirectoryScanner> (
        knownPlugins,
        *vst3Format,
        searchPaths,
        true,
        deadMansPedal,
        false);

    // Filter out RackFlow.vst3 before scanning so we never load ourselves.
    auto candidateFiles = vst3Format->searchPathsForPlugins (searchPaths, true, false);
    for (int i = candidateFiles.size() - 1; i >= 0; --i)
    {
        if (isSelfPluginFile (candidateFiles[i]))
            candidateFiles.remove (i);
    }
    scanner->setFilesOrIdentifiersToScan (candidateFiles);

    sendChangeMessage();
    startTimer (15);
}

void PluginCatalog::cancelScan()
{
    if (scanner != nullptr)
    {
        stopTimer();
        scanner.reset();
        knownPlugins.scanFinished();
        scanProgress = 0.0f;
        currentScanName = {};
        saveCatalog();
        sendChangeMessage();
    }
}

void PluginCatalog::timerCallback()
{
    if (scanner == nullptr)
    {
        stopTimer();
        return;
    }

    const juce::String nextFile = scanner->getNextPluginFileThatWillBeScanned();
    if (isSelfPluginFile (nextFile))
    {
        const bool hasMore = scanner->skipNextFile();
        scanProgress = scanner->getProgress();
        if (! hasMore)
        {
            lastFailedCount = scanner->getFailedFiles().size();
            stopTimer();
            scanner.reset();
            knownPlugins.scanFinished();
            currentScanName = {};
            saveCatalog();
            sendChangeMessage();
            if (onScanFinished)
                onScanFinished (true, knownPlugins.getNumTypes(), lastFailedCount);
        }
        return;
    }

    currentScanName = juce::File (nextFile).getFileName();
    juce::String scannedName;
    const bool hasMore = scanner->scanNextFile (! scanFullRescan, scannedName);
    if (scannedName.isNotEmpty())
        currentScanName = scannedName;
    scanProgress = scanner->getProgress();

    // Remove any self-entry that slipped through by internal name/UID
    const auto types = knownPlugins.getTypes();
    for (const auto& t : types)
    {
        if (isSelfPlugin (t))
            knownPlugins.removeType (t);
    }

    if (! hasMore)
    {
        lastFailedCount = scanner->getFailedFiles().size();
        stopTimer();
        scanner.reset();
        knownPlugins.scanFinished();
        currentScanName = {};
        scanProgress = 1.0f;
        saveCatalog();
        sendChangeMessage();

        if (onScanFinished)
            onScanFinished (true, knownPlugins.getNumTypes(), lastFailedCount);
    }
    else
    {
        sendChangeMessage();
    }
}

juce::File PluginCatalog::getCatalogFile() const
{
    return getRackFlowAppDataDir().getChildFile ("KnownPlugins.xml");
}

juce::File PluginCatalog::getSettingsFile() const
{
    return getRackFlowAppDataDir().getChildFile ("Settings.xml");
}

juce::File PluginCatalog::getDeadMansPedalFile() const
{
    return getRackFlowAppDataDir().getChildFile ("DeadMansPedal.txt");
}

void PluginCatalog::saveCatalog()
{
    if (auto xml = knownPlugins.createXml())
        xml->writeTo (getCatalogFile());
}

void PluginCatalog::loadCatalog()
{
    auto file = getCatalogFile();
    if (! file.existsAsFile())
        return;

    if (auto xml = juce::parseXML (file))
        knownPlugins.recreateFromXml (*xml);
}

void PluginCatalog::saveSettings()
{
    auto root = std::make_unique<juce::XmlElement> ("RackFlowSettings");

    auto* foldersEl = root->createNewChildElement ("CustomSearchFolders");
    for (const auto& f : customSearchFolders)
    {
        auto* child = foldersEl->createNewChildElement ("Folder");
        child->setAttribute ("path", f);
    }

    auto* favsEl = root->createNewChildElement ("Favorites");
    for (const auto& id : favoriteIds)
    {
        auto* child = favsEl->createNewChildElement ("Plugin");
        child->setAttribute ("id", id);
    }

    root->writeTo (getSettingsFile());
}

void PluginCatalog::loadSettings()
{
    customSearchFolders.clear();
    favoriteIds.clear();

    auto file = getSettingsFile();
    if (! file.existsAsFile())
        return;

    auto root = juce::parseXML (file);
    if (root == nullptr)
        return;

    if (auto* foldersEl = root->getChildByName ("CustomSearchFolders"))
    {
        for (auto* child : foldersEl->getChildIterator())
        {
            const juce::String p = child->getStringAttribute ("path");
            if (p.isNotEmpty())
                customSearchFolders.addIfNotAlreadyThere (p);
        }
    }

    if (auto* favsEl = root->getChildByName ("Favorites"))
    {
        for (auto* child : favsEl->getChildIterator())
        {
            const juce::String id = child->getStringAttribute ("id");
            if (id.isNotEmpty())
                favoriteIds.addIfNotAlreadyThere (id);
        }
    }
}

} // namespace rackflow
