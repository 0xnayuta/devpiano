#pragma once

#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

#include "Audio/AudioDeviceDiagnostics.h"
#include "Audio/AudioEngine.h"
#include "Audio/RuntimeAudioConfig.h"
#include "Core/AppState.h"
#include "Core/MetronomeModel.h"
#include "Diagnostics/DevPianoLogger.h"
#include "Input/KeyboardMidiMapper.h"
#include "Layout/PresetFlowHost.h"
#include "Layout/PresetFlowSupport.h"
#include "Locale/LocaleManager.h"
#include "Midi/MidiChannelMapper.h"
#include "Settings/AppStateBuilder.h"
#include "UI/ViewHost.h"

#include "Plugin/PluginHost.h"
#include "Plugin/PluginOperationController.h"
#include "Plugin/PluginOperationHost.h"
#include "Recording/RecordingEngine.h"
#include "Recording/RecordingSessionController.h"
#include "Recording/RecordingSessionHost.h"
#include "Settings/SettingsModel.h"
#include "Settings/SettingsStore.h"
#include "Settings/SettingsWindowManager.h"
#include "UI/CustomKeyboard.h"
#include "UI/DevPianoLookAndFeel.h"
#include "UI/PluginEditorWindow.h"
#include "UI/PluginTypes.h"
#include "UI/QwertyComponent.h"
#include "UI/RecordingTypes.h"
#include "UI/jive/LayoutModel.h"
#include "UI/jive/StyleCatalog.h"
#include "UI/native/KeyboardViewport.h"
class TimelineBar;

class MainComponent final : public juce::AudioAppComponent,
                            private juce::Timer,
                            public juce::FileDragAndDropTarget,
                            private juce::MidiKeyboardState::Listener,
                            private devpiano::layout::PresetFlowHost,
                            private devpiano::recording::RecordingSessionHost,
                            private devpiano::plugin::PluginOperationHost {
    friend class devpiano::settings::SettingsWindowManager;

public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;
    void parentHierarchyChanged() override;

    // FileDragAndDropTarget interface
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragMove(const juce::StringArray&, int, int) override {
    }
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void restoreKeyboardFocus() override;
    static juce::Rectangle<int> getMainContentResizeLimits();
    void persistMainContentSize(int width, int height);
    /// Hot reloads design_tokens.json and style_sheets.json at runtime without restarting.
    void reloadStylesAndTokens();

    [[nodiscard]] SettingsModel& getAppSettings() noexcept {
        return appSettings;
    }
    bool keyPressed(const juce::KeyPress& key) override;
    bool keyStateChanged(bool isKeyDown) override;
    void modifierKeysChanged(const juce::ModifierKeys& modifiers) override;
    [[nodiscard]] bool isKeyboardInputSuppressed() const noexcept;
    void setBuiltinSynthTone(SettingsModel::BuiltinTone tone);
    [[nodiscard]] bool shouldTakeKeyboardFocus() const noexcept;
    void handleWindowFocusLost();
    void reconcileHeldPerformanceInput();
    [[nodiscard]] bool prepareForShutdown();
    [[nodiscard]] bool isQwertyVisualizerExpanded() const noexcept {
        return appSettings.qwertyVisualizerExpanded;
    }

protected:
    void focusGained(juce::Component::FocusChangeType cause) override;
    void focusLost(juce::Component::FocusChangeType cause) override;

private:
    using RuntimeAudioConfig = devpiano::audio::RuntimeAudioConfig;

    // MidiKeyboardState::Listener interface
    void handleNoteOn(juce::MidiKeyboardState* source, int midiChannel, int midiNoteNumber, float velocity) override;
    void handleNoteOff(juce::MidiKeyboardState* source, int midiChannel, int midiNoteNumber, float velocity) override;
    void timerCallback() override;

    void initialiseFromPreset();
    void initialiseUi();
    void initialiseThemeAndBootstrap();
    void wireHeaderPanel();
    void wirePluginPanel();
    void wireControlsPanel();
    void wireKeyboardInteraction();
    void dispatchDroppedFile(const juce::File& file);
    [[nodiscard]] juce::Rectangle<int> getInitialMainContentBounds() const;
    [[nodiscard]] SettingsModel::PerformanceSettingsView getPerformanceSettingsFromUi() const;
    [[nodiscard]] SettingsModel::BuiltinTone getBuiltinToneFromSettings() const;
    [[nodiscard]] float getPianoBrightness() const;
    [[nodiscard]] float getPianoHammerHardness() const;
    [[nodiscard]] float getPianoResonance() const;
    [[nodiscard]] juce::String getLastPluginIdentifierForRecoveryStateFromUi() const;
    [[nodiscard]] SettingsModel::PluginRecoverySettingsView getPluginRecoverySettingsFromUi() const;
    [[nodiscard]] SettingsModel::PluginRecoverySettingsView getPluginRecoverySettingsWithFallback() const;
    void applyPerformanceSettingsToUi(const SettingsModel::PerformanceSettingsView& performance);
    void applyPerformanceSettingsToAudioEngine(const SettingsModel::PerformanceSettingsView& performance);
    void applyPluginRecoverySettings(const SettingsModel::PluginRecoverySettingsView& pluginRecovery);
    void handlePerformanceUiChanged();
    void applyUiStateToAudioEngine();
    void updateMetronomeUi() override;
    void showMetronomeTempoMenu();
    void handleMetronomeTap();
    void syncUiFromSettings(bool publishPerformanceEvents = true) override;
    void syncSettingsFromUi();
    void reconfigureChannelMapper(bool publishAudio = true) override;
    void handlePresetShortcut(int index);
    void suppressTextInputMethods();
    void initialiseAudioDevice();
    void captureAudioDeviceState();
    void prepareForAudioDeviceRebuild();
    [[nodiscard]] std::vector<int> getActivePerformanceChannels() const;
    void handlePedalStateChanged(int controllerNumber, bool isDown);
    void releaseAllActivePedals();

    std::vector<int> sustainActiveChannels;
    std::vector<int> sostenutoActiveChannels;
    std::vector<int> softActiveChannels;
    bool latencyFaultReprepareTriggered = false;
    void finishAudioDeviceRebuild();
    void collectCurrentSettingsState();
    void saveSettingsNow();
    void saveSettingsSoon() override;
    void schedulePresetAutoSave();
    // Persists the in-memory settings model exactly as-is, skipping the
    // UI/audio-device collection pass.  Crash-safe incremental writers (the
    // plugin scanner) run inside an audio-device rebuild closure, where
    // re-capturing device state would be both redundant and misleading.
    void persistSettingsModelSnapshot() override;
    void showSettingsDialog();
    [[nodiscard]] bool isSettingsWindowOpen() const;
    [[nodiscard]] bool isSoftPedalDown() const noexcept {
        return keyboardMidiMapper.isSoftPedalDown();
    }
    [[nodiscard]] bool isSustainPedalDown() const noexcept {
        return keyboardMidiMapper.isSustainPedalDown();
    }
    void logCurrentAudioDeviceDiagnostics(const juce::String& context) const;
    void renderReadOnlyUiState(const devpiano::core::AppState& appState);

    // ── JIVE plugin panel accessors ──
    void setPluginPathText(const juce::String& text) override;
    [[nodiscard]] juce::String getPluginPathText() const override;
    [[nodiscard]] juce::String getSelectedPluginIdentifier() const override;
    void setPluginPanelExpanded(bool expanded);
    void refreshPluginStatusEllipsis();
    void updatePluginPanelState(const devpiano::ui::PluginPanelState& state);
    void setInstrumentFilterVisible(bool visible);
    void showPluginBrowseDialog();
    void refreshPluginPanelTexts();

    // ── JIVE controls panel accessors ──
    [[nodiscard]] float getMasterGain() const;
    [[nodiscard]] float getAttack() const;
    [[nodiscard]] float getDecay() const;
    [[nodiscard]] float getSustain() const;
    [[nodiscard]] float getRelease() const;
    [[nodiscard]] double getControlsPlaybackSpeed() const;
    void setControlsValues(float masterGain, float attack, float decay, float sustain, float release);
    void setControlsPianoValues(SettingsModel::BuiltinTone tone, float brightness, float hammerHardness,
                                float resonance);
    void setControlsPlaybackSpeed(double speed) override;
    void setControlsPresets(const juce::StringArray& presetIds, const juce::String& currentPresetId,
                            const juce::StringArray& presetDisplayNames);
    [[nodiscard]] juce::String getSelectedPresetId() const override;
    void updateControlsPresetActionButtons();
    void setRecordingControlsState(devpiano::ui::RecordingControlsState state) override;
    [[nodiscard]] juce::Rectangle<int> getRecentFilesButtonScreenBounds() const;
    void refreshControlsTexts();

    // ── JIVE keyboard area accessors ──
    CustomKeyboard& getCustomKeyboard() override;
    void setKeyboardViewPosition(int midiNote, int pixelOffset = -1);
    [[nodiscard]] int getKeyboardViewPositionX() const noexcept;

    // ── JIVE QWERTY visualizer accessors ──
    devpiano::ui::QwertyComponent& getQwertyVisualizer();
    void setQwertyVisualizerExpanded(bool expanded, bool adjustWindowHeight = false);
    void updateQwertyVisualizer();

    // ── JIVE status bar accessors ──
    void updateStatusBar();
    void showStatusMessage(const juce::String& text, int timeoutMs = 3000) override;
    void notifyMidiActivity();
    [[nodiscard]] class StatusBarMidiDot* getStatusBarMidiDot() const;

    void refreshReadOnlyUiStateFromCurrentSnapshot() override;
    void refreshPluginUiState();
    void finishPluginUiAction(bool shouldSaveSettings) override;
    [[nodiscard]] devpiano::core::AppState buildAppStateSnapshot() const;
    double getCurrentRuntimeSampleRate() const override;
    int getCurrentRuntimeBlockSize() const override;
    void applyLanguage(const juce::String& code);
    void refreshAllTexts();
    void showRecentFilesMenu();
    void saveRecentFiles();

    [[nodiscard]] RuntimeAudioConfig getCurrentRuntimeAudioConfig() const;
    void runPluginActionWithAudioDeviceRebuild(const std::function<void(const RuntimeAudioConfig&)>& action) override;
    void runPluginActionWithAudioDeviceRebuild(const std::function<void()>& action) override;

    void handleKeyBindingEditRequest(int midiNote, int physicalKeyCode = 0);
    void applyKeyBindingEditResult(int midiNote, int physicalKeyCode, const struct KeyBindingEditResult& result);
    void handleNoteStarted(int outputChannel);

    // Narrow controller host interfaces.
    juce::Component& getUiComponent() override {
        return *this;
    }
    void closePluginEditorWindowForAsyncClose() override;
    void requestPluginEditorWindowClosedAsync() override;
    [[nodiscard]] SettingsModel& getSettingsModel() override {
        return appSettings;
    }
    [[nodiscard]] AudioEngine& getAudioEngine() override {
        return audioEngine;
    }
    [[nodiscard]] devpiano::recording::RecordingEngine& getRecordingEngine() override {
        return recordingEngine;
    }
    [[nodiscard]] KeyboardMidiMapper& getKeyboardMidiMapper() override {
        return keyboardMidiMapper;
    }
    [[nodiscard]] devpiano::layout::PerformancePreset captureRecordingPresetSnapshot() override;

    devpiano::recording::RecordingEngine recordingEngine;
    AudioEngine audioEngine;
    KeyboardMidiMapper keyboardMidiMapper;
    PluginHost pluginHost;
    SettingsModel appSettings;
    SettingsStore settingsStore;
    juce::RecentlyOpenedFilesList recentFiles;

    std::unique_ptr<DevPianoLookAndFeel> lookAndFeel;

    bool dropActive = false;

    // Unified declarative UI host for the main window (Phase 28-A ViewHost facade)
    devpiano::ui::ViewHost viewHost;
    juce::String lastPluginStatusText; // full text; re-ellipsised on resize
    bool isUpdatingPluginSelector = false; // guard against onChange re-entrancy during programmatic UI refresh
    juce::StringArray displayedPluginIdentifiers;
    bool isUpdatingPresets = false; // guard against onChange re-entrancy during preset list refresh
    juce::StringArray availablePresetIds;
    devpiano::ui::RecordingControlsState recordingControlsState;
    CustomKeyboard* customKeyboardRef = nullptr;
    std::unique_ptr<CustomKeyboard> fallbackKeyboard;
    devpiano::ui::QwertyComponent* qwertyComponentRef = nullptr;
    TimelineBar* timelineBarRef = nullptr;
    juce::String statusToastText;
    int statusToastTicksRemaining = 0;
    int statusBarThrottleCounter = 0;
    devpiano::core::TapTempoCalculator tapTempoCalculator;
    std::uint32_t lastObservedBeatSequence = 0;
    std::uint64_t presetAutoSaveSerial = 0;
    float metronomePulseBrightness = 0.0f;
    juce::Time lastTokensModTime;
    juce::Time lastStylesModTime;
    int hotReloadCheckCounter = 0;
    std::unique_ptr<devpiano::settings::SettingsWindowManager> settingsWindowManager;
    std::unique_ptr<devpiano::layout::PresetFlowSupport> presetFlowSupport;
    std::unique_ptr<devpiano::recording::RecordingSessionController> recordingSessionController;
    std::unique_ptr<devpiano::plugin::PluginOperationController> pluginOperationController;
    std::unique_ptr<devpiano::diagnostics::DevPianoLogger> devPianoLogger;
    std::unique_ptr<devpiano::midi::MidiChannelMapper> midiChannelMapper;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
