#pragma once

#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

#include "Layout/PerformancePreset.h"
#include "Layout/PresetFlowHost.h"

namespace devpiano::recording {
struct RecordedPreset;
}

namespace devpiano::layout {

class PresetFlowSupport final {
public:
    explicit PresetFlowSupport(PresetFlowHost& owner);
    ~PresetFlowSupport();

    // ---- Apply ----

    bool applyPresetById(const juce::String& presetId);
    void applyPresetByIndex(int zeroBasedIndex);
    void applyPresetData(const PerformancePreset& preset, bool fileBacked);
    /// Restores the last active preset's identity, mapping and display fields at
    /// startup while preserving the acoustic work state loaded from Settings.
    void restorePresetForStartup();
    void applyRecordedPresetUi(const devpiano::recording::RecordedPreset& recordedPreset);
    // ---- CRUD ----

    void handleSaveAsNewPreset();
    void handleRenamePreset();
    void handleDeletePreset();
    void handleImportPresetFile(const juce::File& file);

    // ---- UI data ----

    [[nodiscard]] juce::StringArray getPresetIds() const;
    [[nodiscard]] juce::StringArray getPresetDisplayNames() const;
    [[nodiscard]] juce::String getCurrentPresetId() const;
    [[nodiscard]] juce::String getCurrentPresetDisplayName() const;
    [[nodiscard]] int getPresetCount() const;

    [[nodiscard]] PerformancePreset captureCurrentState(const juce::String& name, const juce::String& uuid = {}) const;
    /// Auto-saves the currently active preset (if any) with the latest state.
    bool autoSaveCurrentPreset();

private:
    void refreshCache(bool force = false);
    void commitPreset(const PerformancePreset& preset, bool fileBacked);
    void applyStartupPresetData(const PerformancePreset& preset, bool fileBacked);
    void updateUiAfterCommit();
    /// Save the current live state as a preset to `file` and refresh the UI.
    void savePresetFromCurrentState(const juce::String& name, const juce::File& file, const juce::String& uuid = {});

    PresetFlowHost& owner;
    std::vector<PerformancePreset> cachedPresets;
    juce::File lastScannedDir;
    juce::Time lastDirModificationTime;
    juce::String currentPresetId;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetFlowSupport)
};

} // namespace devpiano::layout
