#include "PluginPanelStateBuilder.h"
#include <algorithm>
#include <string>
#include <unordered_map>

devpiano::ui::PluginPanelState buildPluginPanelState(const PluginHost& pluginHost,
                                                     const juce::String& lastPluginIdentifier, bool isEditorOpen) {
    const auto descriptions = pluginHost.getKnownPluginDescriptions();
    juce::Array<devpiano::ui::PluginChoice> choices;
    choices.ensureStorageAllocated(descriptions.size());
    juce::String lastPluginName;
    std::unordered_map<std::string, int> nameCounts;
    nameCounts.reserve(static_cast<std::size_t>(descriptions.size()));
    for (const auto& description : descriptions) {
        ++nameCounts[description.name.toLowerCase().toStdString()];
    }
    for (const auto& description : descriptions) {
        auto label = description.name;
        const auto duplicateNames = nameCounts[description.name.toLowerCase().toStdString()];
        const auto identifier = description.createIdentifierString();
        if (duplicateNames > 1) {
            label << " [" << identifier << "]";
        }
        choices.add({ identifier, label, description.isInstrument });
        if (description.matchesIdentifierString(lastPluginIdentifier)) {
            lastPluginName = description.name;
        }
    }
    std::ranges::sort(choices, [](const auto& lhs, const auto& rhs) {
        const auto compared = lhs.displayName.compareIgnoreCase(rhs.displayName);
        return compared != 0 ? compared < 0 : lhs.identifier < rhs.identifier;
    });
    const auto preferredSelection
        = pluginHost.hasLoadedPlugin() ? pluginHost.getCurrentPluginIdentifier() : lastPluginIdentifier;

    return { .availablePlugins = std::move(choices),
             .preferredSelection = preferredSelection,
             .availableFormatsDescription = pluginHost.getAvailableFormatsDescription(),
             .lastScanSummary = pluginHost.getLastScanSummary(),
             .currentPluginName = pluginHost.getCurrentPluginName(),
             .lastLoadError = pluginHost.getLastLoadError(),
             .lastPluginName = lastPluginName,
             .preparedSampleRate = pluginHost.getPreparedSampleRate(),
             .preparedBlockSize = pluginHost.getPreparedBlockSize(),
             .supportsVst3 = pluginHost.supportsVst3(),
             .hasLoadedPlugin = pluginHost.hasLoadedPlugin(),
             .isPrepared = pluginHost.isPrepared(),
             .isEditorOpen = isEditorOpen,
             .isCurrentlyScanning = pluginHost.isCurrentlyScanning(),
             .scanPluginCount = pluginHost.getLastScanPluginCount(),
             .scanFailedCount = pluginHost.getLastScanFailedCount(),
             .scanBlacklistedCount = pluginHost.getBlacklistedPluginFiles().size(),
             .scanningPluginName = pluginHost.getScanningPluginName() };
}
