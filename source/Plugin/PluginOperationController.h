#pragma once

#include <cstdint>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <memory>

#include "Plugin/PluginOperationHost.h"
#include "Settings/SettingsModel.h"

class AudioEngine;
class PluginHost;
class PluginEditorWindow;

namespace devpiano::plugin {
struct StartupPluginRestorePlan;
}

namespace devpiano::plugin {

class PluginOperationController final : private juce::AsyncUpdater {
public:
    PluginOperationController(PluginOperationHost& owner, PluginHost& pluginHost, SettingsModel& appSettings);
    ~PluginOperationController() override;

    void restorePluginStateOnStartup();

    void loadSelectedPlugin();
    void unloadCurrentPlugin();
    void togglePluginEditor();
    void scanPlugins();
    void closePluginEditorWindow();
    void requestEditorWindowClosedAsync() {
        handlePluginEditorWindowClosedAsync();
    }
    void handleImportVst3File(const juce::File& file);

    [[nodiscard]] bool hasEditorWindowOpen() const noexcept;

private:
    bool restorePluginScanPathOnStartup(const StartupPluginRestorePlan& plan);
    bool beginScanAtPath(const juce::FileSearchPath& path, const juce::String& lastPluginIdentifier);
    void restoreLastPluginOnStartup(const StartupPluginRestorePlan& plan);
    void restorePluginByIdentifierOnStartup(const juce::String& identifier);

    [[nodiscard]] juce::FileSearchPath resolvePluginScanPath() const;
    [[nodiscard]] juce::String getSelectedPluginIdentifierForLoad() const;
    void loadPluginByIdentifierAndCommitState(const juce::String& identifier);
    void unloadPluginAndCommitState();

    [[nodiscard]] std::unique_ptr<juce::AudioProcessorEditor> tryCreatePluginEditor() const;
    void handlePluginEditorWindowClosedAsync();
    void openPluginEditorWindow(std::unique_ptr<juce::AudioProcessorEditor> editor);

    void commitPluginRecoveryStateAndFinishUi(const SettingsModel::PluginRecoverySettingsView& pluginRecovery,
                                              bool shouldSaveSettings);

    void handleAsyncUpdate() override;
    void finishScanSessionAndCommitState();

    PluginOperationHost& owner;
    PluginHost& pluginHost;
    SettingsModel& appSettings;

    std::unique_ptr<PluginEditorWindow> pluginEditorWindow;

    juce::FileSearchPath pendingScanPath;
    juce::String pendingScanLastPluginIdentifier;
    bool scanStepInProgress = false;
    std::uint32_t lastScanUiRefreshMs = 0;
    std::uint32_t lastScanPersistenceMs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginOperationController)
};

} // namespace devpiano::plugin
