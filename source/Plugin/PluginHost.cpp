
#include "PluginHost.h"

#include "Diagnostics/Log.h"
#include <JuceHeader.h>
#include <optional>

namespace {
[[maybe_unused]] void assertMessageThread() {
    // Thread-safety contract (see PluginHost.h): mutation methods MUST be
    // called on the JUCE message thread, guarded by
    // runPluginActionWithAudioDeviceRebuild (shut down audio, operate,
    // restart audio).  The audio-device rebuild pause is the sole
    // synchronisation point — there is no internal mutex.
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
}
} // namespace

PluginHost::PluginHost() {
    juce::addDefaultFormatsToManager(formatManager);
}

PluginHost::~PluginHost() {
    unloadPlugin();
}

juce::String PluginHost::getAvailableFormatsDescription() const {
    juce::StringArray names;

    for (auto index = 0; index < formatManager.getNumFormats(); ++index) {
        if (auto* format = formatManager.getFormat(index)) {
            names.add(format->getName());
        }
    }

    if (names.isEmpty()) {
        return "Plugin formats: none";
    }

    return "Plugin formats: " + names.joinIntoString(", ");
}

bool PluginHost::supportsVst3() const {
    return getVst3Format() != nullptr;
}

juce::FileSearchPath PluginHost::getDefaultVst3SearchPath() const {
    if (auto* format = getVst3Format()) {
        return format->getDefaultLocationsToSearch();
    }

    return {};
}

int PluginHost::scanVst3Plugins(const juce::FileSearchPath& searchPath, bool recursive) {
    if (!beginVst3ScanSession(searchPath, recursive)) {
        return 0;
    }

    while (advanceVst3ScanStep()) { }

    return knownPluginList.getNumTypes();
}

bool PluginHost::beginVst3ScanSession(const juce::FileSearchPath& searchPath, bool recursive) {
    assertMessageThread();
    isScanning = true;
    scanningPluginName = "Preparing...";

    auto* format = getVst3Format();
    if (format == nullptr) {
        lastScanSummary = "VST3 format unavailable.";
        isScanning = false;
        return false;
    }

    if (!format->canScanForPlugins()) {
        lastScanSummary = "Current VST3 format cannot scan for plugins.";
        isScanning = false;
        return false;
    }

    unloadPlugin();
    knownPluginList.clear();

    // Crash-safe rescan: a plugin that was mid-scan when the process last died
    // is still recorded in the dead-man's pedal file.  Blacklisting those files
    // forces them to the end of the scan order, so one bad plugin can no longer
    // stall every later scan at the same entry.
    const auto pedalFile = getDeadMansPedalFile();
    juce::PluginDirectoryScanner::applyBlacklistingsFromDeadMansPedal(knownPluginList, pedalFile);
    if (const auto& crashedFiles = knownPluginList.getBlacklistedFiles(); !crashedFiles.isEmpty()) {
        DP_LOG_WARN("[PluginHost] Dead-man's pedal reported " + juce::String(crashedFiles.size())
                    + " plugin(s) that crashed a previous scan; they will be scanned last.");
    }

    activeScanPath = searchPath;
    activeScanRecursive = recursive;
    activeScanner = std::make_unique<juce::PluginDirectoryScanner>(knownPluginList, *format, searchPath, recursive,
                                                                   pedalFile, false);
    // Reset the dedupe guard: only the first incremental persistence within
    // this scan (advance OR cancel) is published — subsequent cancels on an
    // already-saved list would otherwise re-fire the controller's callback
    // and re-write the same XML.
    scanPersistedSinceLastBegin = false;

    lastScanSummary = "VST3 scan in progress...";
    return true;
}

bool PluginHost::advanceVst3ScanStep() {
    assertMessageThread();
    if (!isScanning || activeScanner == nullptr) {
        return false;
    }

    const auto previousTypeCount = knownPluginList.getNumTypes();
    scanningPluginName = "...";
    const bool hasMore = activeScanner->scanNextFile(true, scanningPluginName);

    // Persist immediately after every newly discovered plugin: a crash further
    // down the scan list must not discard the entries found so far.
    if (knownPluginList.getNumTypes() > previousTypeCount && scanIncrementalCallback != nullptr) {
        scanIncrementalCallback(*this);
        scanPersistedSinceLastBegin = true;
    }

    if (hasMore) {
        return true;
    }

    // Scan complete — capture failed files then destroy scanner
    lastScanFailedFiles = activeScanner->getFailedFiles();
    for (const auto& failedFile : lastScanFailedFiles) {
        DP_LOG_WARN("[PluginScan] Failed file: " + failedFile);
    }

    activeScanner.reset();

    // Blacklisted files come from the dead-man's pedal list: they crashed a
    // previous scan and were therefore deferred to the end of this one.
    const auto blacklistedCount = knownPluginList.getBlacklistedFiles().size();
    if (blacklistedCount > 0) {
        DP_LOG_WARN("VST3 scan finished with " + juce::String(blacklistedCount)
                    + " blacklisted plugin(s); clear the dead-man's pedal list to retry them.");
    }

    const auto pluginCount = knownPluginList.getNumTypes();
    lastScanPluginCount = pluginCount;
    lastScanFailedCount = lastScanFailedFiles.size();
    const auto failedCount = lastScanFailedFiles.size();
    const auto blacklistSuffix = blacklistedCount > 0
        ? ", " + juce::String(blacklistedCount) + " blacklisted (retry after clearing the dead-man's pedal list)"
        : juce::String();

    if (pluginCount > 0) {
        lastScanSummary = "VST3 scan complete: " + juce::String(pluginCount) + " plugin(s), "
            + juce::String(failedCount) + " failed" + blacklistSuffix + (failedCount > 0 ? " (see log)." : ".");
        DP_LOG_INFO("VST3 scan complete: " + juce::String(pluginCount) + " plugin(s), " + juce::String(failedCount)
                    + " failed" + blacklistSuffix);
    } else if (failedCount > 0) {
        lastScanSummary
            = "VST3 scan found no plugins; " + juce::String(failedCount) + " failed" + blacklistSuffix + " (see log).";
        DP_LOG_WARN("VST3 scan found no plugins: " + juce::String(failedCount) + " failed files" + blacklistSuffix);
    } else {
        lastScanSummary = "VST3 scan complete: no plugins found" + blacklistSuffix + ".";
        DP_LOG_INFO("VST3 scan complete: no plugins found" + blacklistSuffix);
    }

    isScanning = false;
    scanningPluginName.clear();
    return false;
}

juce::Array<juce::PluginDescription> PluginHost::addVst3FileToKnownList(const juce::File& vst3File) {
    assertMessageThread();
    juce::Array<juce::PluginDescription> descriptions;
    if (auto* format = getVst3Format()) {
        juce::OwnedArray<juce::PluginDescription> results;
        format->findAllTypesForFile(results, vst3File.getFullPathName());

        int addedTypes = 0;
        for (const auto* description : results) {
            if (description == nullptr || description->name.isEmpty() || description->fileOrIdentifier.isEmpty()) {
                continue;
            }
            if (knownPluginList.addType(*description)) {
                ++addedTypes;
            }
            descriptions.add(*description);
        }
        lastScanPluginCount = knownPluginList.getNumTypes();
        DP_LOG_INFO("[PluginHost] Detected " + juce::String(descriptions.size()) + " plugin(s), "
                    + juce::String(addedTypes) + " added from: " + vst3File.getFullPathName());
    }

    if (!descriptions.isEmpty() && scanIncrementalCallback != nullptr) {
        scanIncrementalCallback(*this);
        scanPersistedSinceLastBegin = true;
    }

    return descriptions;
}

void PluginHost::cancelVst3ScanSession() {
    assertMessageThread();
    activeScanner.reset();
    isScanning = false;
    scanningPluginName.clear();
    lastScanSummary = "VST3 scan cancelled.";

    // A cancelled scan still discovered something; keep it instead of throwing
    // the partial result away.  Suppress duplicate persistence if advance() or
    // addVst3FileToKnownList() already wrote the same list during this scan.
    if (knownPluginList.getNumTypes() > 0 && !scanPersistedSinceLastBegin && scanIncrementalCallback != nullptr) {
        scanIncrementalCallback(*this);
        scanPersistedSinceLastBegin = true;
    }
}

juce::StringArray PluginHost::getKnownPluginNames() const {
    juce::StringArray names;

    for (const auto& description : knownPluginList.getTypes()) {
        names.add(description.name);
    }

    names.removeDuplicates(false);
    names.sort(true);
    return names;
}

juce::StringArray PluginHost::getBlacklistedPluginFiles() const {
    return knownPluginList.getBlacklistedFiles();
}

juce::Array<juce::PluginDescription> PluginHost::getKnownPluginDescriptions() const {
    return knownPluginList.getTypes();
}

juce::String PluginHost::getLastScanSummary() const {
    return lastScanSummary;
}

std::unique_ptr<juce::XmlElement> PluginHost::createKnownPluginListXml() const {
    return knownPluginList.createXml();
}

bool PluginHost::restoreKnownPluginListFromXml(const juce::XmlElement& xml) {
    assertMessageThread();
    knownPluginList.recreateFromXml(xml);
    lastScanFailedFiles.clear();
    lastScanFailedCount = 0;
    const auto count = knownPluginList.getNumTypes();
    lastScanPluginCount = count;
    if (count <= 0) {
        lastScanSummary = "Cached plugin list was empty.";
        return false;
    }

    lastScanSummary = "Loaded cached plugin list: " + juce::String(count) + " plugin(s).";
    return true;
}

void PluginHost::markPluginScanSkipped(juce::String reason) {
    assertMessageThread();
    knownPluginList.clear();
    lastScanPluginCount = 0;
    lastScanFailedCount = 0;
    lastScanSummary = reason.trim().isNotEmpty() ? std::move(reason) : juce::String("VST3 scan skipped.");
}

void PluginHost::setPluginInstanceFactoryForTesting(PluginInstanceFactory factory) {
    pluginInstanceFactory = std::move(factory);
}

bool PluginHost::loadPluginByIdentifier(const juce::String& identifier, double initialSampleRate,
                                        int initialBufferSize) {
    assertMessageThread();
    const auto requestedIdentifier = identifier.trim();
    std::optional<juce::PluginDescription> selected;
    for (const auto& description : knownPluginList.getTypes()) {
        if (!description.matchesIdentifierString(requestedIdentifier)) {
            continue;
        }
        if (selected.has_value()) {
            lastLoadError = "Ambiguous plugin identifier: " + requestedIdentifier;
            return false;
        }
        selected = description;
    }
    if (selected.has_value()) {
        return loadPluginByDescription(*selected, initialSampleRate, initialBufferSize);
    }

    lastLoadError = "Plugin identifier not found in known list: " + requestedIdentifier;
    return false;
}

bool PluginHost::loadPluginByDescription(const juce::PluginDescription& description, double initialSampleRate,
                                         int initialBufferSize) {
    assertMessageThread();
    unloadPlugin();

    juce::String errorMessage;
    if (pluginInstanceFactory) {
        pluginInstance = pluginInstanceFactory(description, initialSampleRate, initialBufferSize, errorMessage);
    } else {
        pluginInstance
            = formatManager.createPluginInstance(description, initialSampleRate, initialBufferSize, errorMessage);
    }

    if (pluginInstance == nullptr) {
        lastLoadError = errorMessage.isNotEmpty() ? errorMessage : "Unknown plugin load failure.";
        loadedPluginDescription.reset();
        DP_LOG_ERROR("[PluginHost] Plugin load failed: " + lastLoadError);
        return false;
    }

    loadedPluginDescription = std::make_unique<juce::PluginDescription>(description);
    DP_LOG_INFO("[PluginHost] Plugin loaded: " + description.name);

    if (!prepareToPlay(initialSampleRate, initialBufferSize)) {
        unloadPlugin();
        return false;
    }

    lastLoadError = {};
    return true;
}

bool PluginHost::prepareToPlay(double sampleRate, int blockSize) {
    assertMessageThread();
    preparedSampleRate = sampleRate > 0.0 ? sampleRate : preparedSampleRate;
    preparedBlockSize = blockSize > 0 ? blockSize : preparedBlockSize;

    if (pluginInstance == nullptr) {
        prepared = false;
        lastLoadError = "No plugin instance available for prepareToPlay.";
        return false;
    }

    pluginInstance->suspendProcessing(true);
    releaseResources();

    if (!PluginHost::configureDefaultBuses(*pluginInstance)) {
        prepared = false;
        lastLoadError = "Failed to configure plugin buses for playback.";
        return false;
    }

    pluginInstance->setRateAndBufferSizeDetails(preparedSampleRate, preparedBlockSize);
    pluginInstance->prepareToPlay(preparedSampleRate, preparedBlockSize);
    // NOLINTNEXTLINE(readability-ambiguous-smartptr-reset-call) - 意图是 AudioPluginInstance::reset()（实例方法）
    pluginInstance->reset();
    pluginInstance->suspendProcessing(false);
    prepared = true;

    DP_LOG_INFO("[PluginHost] Plugin prepared: rate=" + juce::String(preparedSampleRate)
                + "Hz, block=" + juce::String(preparedBlockSize));

    return true;
}

void PluginHost::releaseResources() {
    assertMessageThread();
    if (pluginInstance != nullptr) {
        pluginInstance->suspendProcessing(true);
    }

    if (pluginInstance != nullptr && prepared) {
        pluginInstance->releaseResources();
    }

    prepared = false;
}

void PluginHost::unloadPlugin() {
    assertMessageThread();
    const auto hadPlugin = hasLoadedPlugin();
    const auto pluginName = getCurrentPluginName();

    releaseResources();
    pluginInstance = nullptr;
    loadedPluginDescription.reset();

    if (hadPlugin) {
        DP_LOG_INFO("[PluginHost] Plugin unloaded: " + pluginName);
    }
}

bool PluginHost::hasLoadedPlugin() const noexcept {
    return pluginInstance != nullptr;
}

bool PluginHost::isPrepared() const noexcept {
    return prepared;
}

juce::AudioPluginInstance* PluginHost::getInstance() const noexcept {
    return pluginInstance.get();
}

juce::String PluginHost::getCurrentPluginName() const {
    if (loadedPluginDescription != nullptr) {
        return loadedPluginDescription->name;
    }

    return {};
}
juce::String PluginHost::getCurrentPluginIdentifier() const {
    return loadedPluginDescription != nullptr ? loadedPluginDescription->createIdentifierString() : juce::String();
}

const juce::PluginDescription* PluginHost::getLoadedPluginDescription() const noexcept {
    return loadedPluginDescription.get();
}

juce::String PluginHost::getLastLoadError() const {
    return lastLoadError;
}

double PluginHost::getPreparedSampleRate() const noexcept {
    return preparedSampleRate;
}

int PluginHost::getPreparedBlockSize() const noexcept {
    return preparedBlockSize;
}

juce::AudioPluginFormat* PluginHost::getVst3Format() const {
    for (auto index = 0; index < formatManager.getNumFormats(); ++index) {
        if (auto* format = formatManager.getFormat(index)) {
            if (format->getName().containsIgnoreCase("VST3")) {
                return format;
            }
        }
    }

    return nullptr;
}

juce::File PluginHost::getDeadMansPedalFile() const {
    if (deadMansPedalFileOverride.getFullPathName().isNotEmpty()) {
        return deadMansPedalFileOverride;
    }

    auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("DevPiano");
    const auto createResult = directory.createDirectory();
    if (createResult.failed()) {
        DP_LOG_WARN("[PluginHost] Failed to create dead-man's pedal directory: " + directory.getFullPathName() + " - "
                    + createResult.getErrorMessage());
        directory = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("DevPiano");
        const auto fallbackResult = directory.createDirectory();
        if (fallbackResult.failed()) {
            DP_LOG_ERROR("[PluginHost] Failed to create fallback dead-man's pedal directory: "
                         + directory.getFullPathName() + " - " + fallbackResult.getErrorMessage());
            return {};
        }
    }
    return directory.getChildFile("vst3-dead-mans-pedal.txt");
}

void PluginHost::setDeadMansPedalFile(juce::File file) {
    assertMessageThread();
    deadMansPedalFileOverride = std::move(file);
}

bool PluginHost::configureDefaultBuses(juce::AudioPluginInstance& instance) {
    instance.enableAllBuses();

    const auto originalLayout = instance.getBusesLayout();
    if (originalLayout.outputBuses.isEmpty()) {
        return true;
    }

    auto preferredLayout = originalLayout;
    preferredLayout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    if (!preferredLayout.inputBuses.isEmpty()
        && preferredLayout.getMainInputChannelSet() != juce::AudioChannelSet::disabled()) {
        preferredLayout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    }
    if (instance.setBusesLayout(preferredLayout)) {
        return true;
    }

    // A mono input effect cannot adopt a stereo main input. This host does not
    // feed audio input into instruments, so retry with the input buses disabled
    // rather than discarding the plugin instance.
    auto outputOnlyLayout = originalLayout;
    outputOnlyLayout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    for (auto& inputBus : outputOnlyLayout.inputBuses) {
        inputBus = juce::AudioChannelSet::disabled();
    }
    if (instance.setBusesLayout(outputOnlyLayout)) {
        DP_LOG_WARN("[PluginHost] Plugin rejected stereo input; using output-only bus layout: " + instance.getName());
        return true;
    }

    // Final fallback: keep the plugin's own valid layout instead of failing the
    // whole load when its output cannot be forced to stereo.
    if (instance.setBusesLayout(originalLayout)) {
        DP_LOG_WARN("[PluginHost] Plugin rejected stereo output/input; keeping native bus layout: "
                    + instance.getName());
        return true;
    }

    DP_LOG_ERROR("[PluginHost] Failed to establish any usable bus layout: " + instance.getName());
    return false;
}
