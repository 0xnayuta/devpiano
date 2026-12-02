#pragma once

#include "Plugin/PluginHost.h"
#include "Settings/SettingsModel.h"
#include <juce_core/juce_core.h>

namespace devpiano::plugin {
struct StartupPluginRestorePlan {
    SettingsModel::PluginRecoverySettingsView recovery;
    bool shouldScan = false;
    bool shouldLoadLastPlugin = false;
};

// Restores the cached known-plugin list. Returns false when no cache exists or
// the cache is invalid, so the caller can fall back to an asynchronous scan.
[[nodiscard]] bool tryRestoreCachedPluginList(PluginHost& pluginHost, SettingsModel& settings,
                                              const StartupPluginRestorePlan& plan);

[[nodiscard]] SettingsModel::PluginRecoverySettingsView makePluginRecoverySettings(juce::String pluginSearchPath,
                                                                                   juce::String lastPluginIdentifier);

[[nodiscard]] SettingsModel::PluginRecoverySettingsView
withPluginRecoveryPathFallback(const SettingsModel::PluginRecoverySettingsView& recovery,
                               const juce::FileSearchPath& defaultSearchPath);

[[nodiscard]] juce::FileSearchPath normalisePluginScanPath(const juce::FileSearchPath& requestedPath,
                                                           const juce::FileSearchPath& defaultSearchPath);

[[nodiscard]] bool isUsablePluginScanPath(const juce::FileSearchPath& path);

[[nodiscard]] StartupPluginRestorePlan
buildStartupPluginRestorePlan(const SettingsModel::PluginRecoverySettingsView& persistedRecovery,
                              const juce::FileSearchPath& defaultSearchPath);
} // namespace devpiano::plugin
