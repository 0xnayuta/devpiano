#include "UI/CustomKeyboard.h"

#include "Audio/AudioEngine.h"
#include "Diagnostics/Log.h"
#include "Input/KeyboardMidiMapper.h"
#include "Layout/PresetFlowSupport.h"
#include "Recording/RecordedPreset.h"
#include "Recording/RecordingEngine.h"
#include "Settings/SettingsModel.h"
#include "UI/jive/JiveModalDialog.h"

namespace devpiano::layout {

PresetFlowSupport::PresetFlowSupport(PresetFlowHost& ownerIn)
    : owner(ownerIn) {
    refreshCache();
}

PresetFlowSupport::~PresetFlowSupport() = default;

// ---- Cache management ----

void PresetFlowSupport::refreshCache(bool force) {
    const auto dir = getPresetDirectory();
    if (!dir.exists()) {
        cachedPresets.clear();
        lastDirModificationTime = {};
        lastScannedDir = dir;
        return;
    }

    const auto currentModTime = dir.getLastModificationTime();
    if (!force && lastScannedDir == dir && currentModTime == lastDirModificationTime && !cachedPresets.empty()) {
        // Directory modification time has not changed — reuse in-memory cache (PERF-005)
        return;
    }

    cachedPresets = scanPresetDirectory(dir);
    lastDirModificationTime = currentModTime;
    lastScannedDir = dir;
}
// ---- UI data ----

juce::StringArray PresetFlowSupport::getPresetIds() const {
    juce::StringArray ids;
    for (const auto& p : cachedPresets) {
        ids.add(p.uuid);
    }
    return ids;
}

juce::StringArray PresetFlowSupport::getPresetDisplayNames() const {
    juce::StringArray names;
    for (const auto& p : cachedPresets) {
        names.add(p.name.isNotEmpty() ? p.name : "Untitled");
    }
    return names;
}

juce::String PresetFlowSupport::getCurrentPresetId() const {
    return currentPresetId;
}

juce::String PresetFlowSupport::getCurrentPresetDisplayName() const {
    if (currentPresetId.isEmpty()) {
        return {};
    }
    for (const auto& preset : cachedPresets) {
        if (preset.uuid == currentPresetId) {
            return preset.name.isNotEmpty() ? preset.name : "Untitled";
        }
    }
    return {};
}

int PresetFlowSupport::getPresetCount() const {
    return static_cast<int>(cachedPresets.size());
}

// ---- Apply ----

bool PresetFlowSupport::applyPresetById(const juce::String& presetId) {
    auto id = presetId.trim();
    if (id.isEmpty()) {
        return false;
    }

    refreshCache();

    if (std::ranges::count_if(cachedPresets, [&id](const auto& p) { return p.uuid == id; }) > 1) {
        DP_LOG_WARN("[Preset] ambiguous permanent identity rejected: " + id);
        return false;
    }
    // 1. Direct match by permanent UUID identity
    for (const auto& p : cachedPresets) {
        if (p.uuid == id) {
            const auto presetCopy = p;
            applyPresetData(presetCopy, true);
            return true;
        }
    }

    DP_LOG_WARN("[Preset] preset not found: " + id);
    return false;
}

void PresetFlowSupport::applyPresetByIndex(int index) {
    refreshCache();
    if (index < 0 || static_cast<std::size_t>(index) >= cachedPresets.size()) {
        return;
    }

    const auto& preset = cachedPresets[static_cast<std::size_t>(index)];
    if (std::ranges::count_if(cachedPresets, [&preset](const auto& p) { return p.uuid == preset.uuid; }) > 1) {
        DP_LOG_WARN("[Preset] ambiguous permanent identity rejected at index: " + preset.uuid);
        return;
    }
    const auto presetCopy = preset;
    applyPresetData(presetCopy, true);
}

void PresetFlowSupport::applyPresetData(const PerformancePreset& preset, bool fileBacked) {
    commitPreset(preset, fileBacked);

    if (owner.getRecordingEngine().isRecording()
        || owner.getRecordingEngine().getState() == devpiano::recording::RecordingState::countingIn) {
        devpiano::recording::RecordedPreset recordedPreset { preset, owner.getAudioEngine().captureAcousticSnapshot() };
        owner.getRecordingEngine().recordPresetChange(recordedPreset);
    }

    updateUiAfterCommit();
}

void PresetFlowSupport::restorePresetForStartup() {
    const auto presetId = owner.getSettingsModel().lastActivePresetId.trim();
    refreshCache();

    if (presetId.isNotEmpty()) {
        if (std::ranges::count_if(cachedPresets, [&presetId](const auto& p) { return p.uuid == presetId; }) > 1) {
            DP_LOG_WARN("[Preset] ambiguous permanent identity rejected at startup: " + presetId);
        } else {
            const auto it
                = std::ranges::find_if(cachedPresets, [&presetId](const auto& p) { return p.uuid == presetId; });
            if (it != cachedPresets.end()) {
                applyStartupPresetData(*it, true);
                return;
            }
            DP_LOG_WARN("[Preset] Failed to load last active preset \"" + presetId
                        + "\", falling back to default preset");
        }
    }

    applyStartupPresetData(devpiano::layout::makeDefaultPreset(), false);
}

void PresetFlowSupport::applyStartupPresetData(const PerformancePreset& preset, bool fileBacked) {
    // Startup deliberately bypasses recording notifications and
    // updateUiAfterCommit() so restoring cannot enqueue a Settings save or
    // rewrite the source preset file.
    auto startupPreset = presetWithAcousticWorkState(preset, owner.getSettingsModel().getPerformanceSettingsView());
    if (!fileBacked) {
        // The built-in default must not overwrite persisted keyboard display
        // fields when no user preset exists.
        const auto& display = owner.getSettingsModel().keyboardDisplay;
        startupPreset.colourMode = display.colourMode;
        startupPreset.noteDisplay = display.noteDisplay;
        startupPreset.fadeSpeed = display.fadeSpeed;
        startupPreset.customKeyLabels = display.customKeyLabels;
        startupPreset.customKeyColours = display.customKeyColours;
    }
    commitPreset(startupPreset, fileBacked);
    refreshCache(true);
    owner.getCustomKeyboard().repaint();
}

void PresetFlowSupport::applyRecordedPresetUi(const devpiano::recording::RecordedPreset& recordedPreset) {
    const auto& preset = recordedPreset.preset;

    if (preset.uuid.isNotEmpty()) {
        currentPresetId = preset.uuid;
    } else {
        currentPresetId = juce::String();
    }

    // 1. KeyboardLayout
    owner.getKeyboardMidiMapper().setLayout(preset.layout, false);

    // 2. ChannelMatrix
    auto& s = owner.getSettingsModel();
    s.regionA = preset.layout.regionA;
    s.regionB = preset.layout.regionB;
    s.channelMatrix = preset.channelMatrix;
    s.midiTranspose = recordedPreset.acoustic.transposeEnabled;
    s.keySignature = recordedPreset.acoustic.transposeOffset;
    owner.reconfigureChannelMapper(false);

    // 3. Keyboard display settings
    s.keyboardDisplay.colourMode = preset.colourMode;
    s.keyboardDisplay.noteDisplay = preset.noteDisplay;
    s.keyboardDisplay.fadeSpeed = preset.fadeSpeed;
    s.keyboardDisplay.customKeyLabels = preset.customKeyLabels;
    s.keyboardDisplay.customKeyColours = preset.customKeyColours;

    const auto& acoustic = recordedPreset.acoustic;
    s.masterGain = acoustic.masterGain;
    s.adsrAttack = acoustic.adsr.attack;
    s.adsrDecay = acoustic.adsr.decay;
    s.adsrSustain = acoustic.adsr.sustain;
    s.adsrRelease = acoustic.adsr.release;
    s.builtinTone = static_cast<SettingsModel::BuiltinTone>(acoustic.builtinTone);
    s.pianoBrightness = acoustic.brightness;
    s.pianoHammerHardness = acoustic.hammerHardness;
    s.hammerVoicing = acoustic.hammerVoicing;
    s.pianoResonance = acoustic.resonance;
    s.lidPosition = static_cast<SettingsModel::LidPosition>(acoustic.lidPosition);
    s.touchVelocityCurve = preset.touchVelocityCurve;
    owner.getKeyboardMidiMapper().setTouchVelocityCurve(preset.touchVelocityCurve);
    s.unaCorda = acoustic.unaCorda;
    owner.getKeyboardMidiMapper().setSoftPedalDown(acoustic.unaCorda, false);
    s.temperament = acoustic.temperament;
    s.referencePitchA4 = acoustic.referencePitchA4;
    s.soundPerspective = acoustic.soundPerspective;
    s.reverbSpace = acoustic.reverbSpace;
    s.reverbWet = acoustic.reverbWet;
    s.pedalNoiseLevel = acoustic.pedalNoiseLevel;
    s.feltAgeingAmount = acoustic.feltAgeingAmount;
    s.stretchTuningEnabled = acoustic.stretchTuningEnabled;
    s.duplexResonance = acoustic.duplexResonance;
    s.layers = acoustic.layers;

    // 5. UI refresh
    owner.syncUiFromSettings(false);
    owner.getCustomKeyboard().repaint();
}

void PresetFlowSupport::commitPreset(const PerformancePreset& preset, bool fileBacked) {
    auto& s = owner.getSettingsModel();
    currentPresetId = fileBacked ? preset.uuid : juce::String();
    s.lastActivePresetId = currentPresetId;

    // 1. KeyboardLayout
    owner.getKeyboardMidiMapper().setLayout(preset.layout);
    s.regionA = preset.layout.regionA;
    s.regionB = preset.layout.regionB;

    // 2. ChannelMatrix
    s.channelMatrix = preset.channelMatrix;
    owner.reconfigureChannelMapper();

    // 3. Keyboard display settings
    // NOTE: keySignature and midiTranspose are live app-level settings managed
    // by the Audio Settings dialog, NOT by presets. They are intentionally NOT
    // overwritten here so that persisted values survive preset loading at startup.
    s.keyboardDisplay.colourMode = preset.colourMode;
    s.keyboardDisplay.noteDisplay = preset.noteDisplay;
    s.keyboardDisplay.fadeSpeed = preset.fadeSpeed;
    s.keyboardDisplay.customKeyLabels = preset.customKeyLabels;
    s.keyboardDisplay.customKeyColours = preset.customKeyColours;

    // 4. Acoustics
    applyAcousticSettingsToModel(preset, s);
    owner.getAudioEngine().setPianoParameters(s.pianoBrightness, s.pianoHammerHardness, s.pianoResonance);
    (void)owner.getAudioEngine().setHammerVoicing(s.hammerVoicing);
    owner.getAudioEngine().setPianoTuning(s.stretchTuningEnabled, s.duplexResonance);
    owner.getAudioEngine().setLidPosition(static_cast<AudioEngine::LidPosition>(s.lidPosition));
    owner.getKeyboardMidiMapper().setTouchVelocityCurve(s.touchVelocityCurve);
    owner.getKeyboardMidiMapper().setSoftPedalDown(s.unaCorda);
    owner.getAudioEngine().setTemperament(s.temperament);
    owner.getAudioEngine().setReferencePitchA4(s.referencePitchA4);
    owner.getAudioEngine().setSoundPerspective(s.soundPerspective);
    owner.getAudioEngine().setReverbSpace(s.reverbSpace);
    owner.getAudioEngine().setReverbWet(s.reverbWet);
    owner.getAudioEngine().setPedalNoiseLevel(s.pedalNoiseLevel);
    owner.getAudioEngine().setFeltAgeingAmount(s.feltAgeingAmount);
    owner.getAudioEngine().setInstrumentLayers(s.layers);
}

void PresetFlowSupport::updateUiAfterCommit() {
    refreshCache(true);
    owner.syncUiFromSettings();
    owner.getCustomKeyboard().repaint();
    owner.saveSettingsSoon();
}

// ---- Capture current state as a preset ----

PerformancePreset PresetFlowSupport::captureCurrentState(const juce::String& name, const juce::String& uuid) const {
    PerformancePreset preset;
    preset.uuid = uuid.isNotEmpty() ? uuid : juce::Uuid().toDashedString();
    preset.name = name;
    preset.layout = owner.getKeyboardMidiMapper().getLayout();
    preset.layout.name = name; // Override layout name to match preset name
    preset.channelMatrix = owner.getSettingsModel().channelMatrix;
    preset.keySignature = owner.getSettingsModel().keySignature;
    preset.midiTranspose = owner.getSettingsModel().midiTranspose;
    preset.colourMode = owner.getSettingsModel().keyboardDisplay.colourMode;
    preset.noteDisplay = owner.getSettingsModel().keyboardDisplay.noteDisplay;
    preset.fadeSpeed = owner.getSettingsModel().keyboardDisplay.fadeSpeed;
    preset.previewAlpha = 0.0f;
    preset.customKeyLabels = owner.getSettingsModel().keyboardDisplay.customKeyLabels;
    preset.customKeyColours = owner.getSettingsModel().keyboardDisplay.customKeyColours;
    applyAcousticSettingsToPreset(preset, owner.getSettingsModel().getPerformanceSettingsView());
    preset.unaCorda = owner.getKeyboardMidiMapper().isSoftPedalDown();
    return preset;
}

bool PresetFlowSupport::autoSaveCurrentPreset() {
    if (currentPresetId.isEmpty()) {
        return false;
    }
    refreshCache();
    if (std::ranges::count_if(cachedPresets, [this](const auto& p) { return p.uuid == currentPresetId; }) != 1) {
        DP_LOG_WARN("[Preset] auto-save rejected: missing or ambiguous permanent identity");
        return false;
    }
    auto it = std::ranges::find_if(cachedPresets, [this](const auto& p) { return p.uuid == currentPresetId; });
    if (it == cachedPresets.end()) {
        DP_LOG_WARN("[Preset] auto-save failed: current preset UUID not in cache: " + currentPresetId);
        return false;
    }

    auto updatedPreset = captureCurrentState(it->name, it->uuid);
    auto presetFile = resolvePresetFile(it->name);
    if (!savePreset(updatedPreset, presetFile)) {
        DP_LOG_WARN("[Preset] failed to auto-save after binding edit: " + it->name);
        return false;
    }
    return true;
}

// ---- CRUD ----

void PresetFlowSupport::handleSaveAsNewPreset() {
    devpiano::ui::jive::JiveModalDialog::launchSingleInput({
        .title = TRANS("Save as New Preset"),
        .labelText = TRANS("Preset Name:"),
        .initialValue = {},
        .componentToCentreAround = &owner.getUiComponent(),
        .onComplete =
            [this](std::optional<juce::String> nameOpt) {
                if (!nameOpt.has_value()) {
                    return;
                }
                auto rawName = nameOpt->trim();
                if (rawName.isEmpty()) {
                    return;
                }

                auto file = resolvePresetFile(rawName);

                if (file.existsAsFile()) {
                    devpiano::ui::jive::JiveModalDialog::launchConfirm({
                        .title = TRANS("Overwrite Preset?"),
                        .message = TRANS("A preset named \"{0}\" already exists.\nDo you want to overwrite it?")
                                       .replace("{0}", rawName),
                        .okLabel = TRANS("Overwrite"),
                        .cancelLabel = TRANS("Cancel"),
                        .componentToCentreAround = &owner.getUiComponent(),
                        .onComplete =
                            [this, rawName, file](bool overwrite) {
                                if (overwrite) {
                                    savePresetFromCurrentState(rawName, file, juce::Uuid().toDashedString());
                                }
                            },
                    });
                    return;
                }
                savePresetFromCurrentState(rawName, file, juce::Uuid().toDashedString());
            },
    });
}

void PresetFlowSupport::savePresetFromCurrentState(const juce::String& name, const juce::File& file,
                                                   const juce::String& uuid) {
    auto preset = captureCurrentState(name, uuid.isNotEmpty() ? uuid : juce::Uuid().toDashedString());

    if (savePreset(preset, file)) {
        DP_LOG_INFO("[Preset] saved: " + file.getFullPathName() + " (UUID: " + preset.uuid + ")");
        refreshCache();
        currentPresetId = preset.uuid;
        owner.getSettingsModel().lastActivePresetId = currentPresetId;
        updateUiAfterCommit();
        owner.showStatusMessage(TRANS("Saved preset: {0}").replace("{0}", preset.name), 2500);
    } else {
        DP_LOG_ERROR("[Preset] save FAILED: " + file.getFullPathName());
    }
}

void PresetFlowSupport::handleRenamePreset() {
    const auto targetId = owner.getSelectedPresetId();
    if (targetId.isEmpty()) {
        return;
    }

    refreshCache();
    auto it = std::ranges::find_if(cachedPresets, [&targetId](const auto& p) { return p.uuid == targetId; });
    if (it == cachedPresets.end()) {
        return;
    }

    const auto oldName = it->name;
    const auto presetUuid = it->uuid;
    const auto oldFile = resolvePresetFile(oldName);

    devpiano::ui::jive::JiveModalDialog::launchSingleInput({
        .title = TRANS("Rename Preset"),
        .labelText = TRANS("Preset Name:"),
        .initialValue = oldName,
        .componentToCentreAround = &owner.getUiComponent(),
        .onComplete =
            [this, oldName, presetUuid, oldFile](std::optional<juce::String> nameOpt) {
                if (!nameOpt.has_value()) {
                    return;
                }
                const auto newName = nameOpt->trim();
                if (newName.isEmpty() || newName == oldName) {
                    return;
                }

                const auto newFile = resolvePresetFile(newName);
                const bool isSamePath = oldFile == newFile;

                auto executeRename = [this, oldName, newName, presetUuid](bool allowOverwrite) {
                    const auto result = renamePreset(oldName, newName, allowOverwrite);
                    if (result == PresetRenameResult::success) {
                        // Renaming a selected-but-not-current preset must not
                        // rebind the active session to the renamed identity.
                        if (currentPresetId == presetUuid) {
                            owner.getSettingsModel().lastActivePresetId = currentPresetId;
                        }
                        refreshCache(true);
                        updateUiAfterCommit();
                        owner.showStatusMessage(TRANS("Renamed preset to: {0}").replace("{0}", newName), 2500);
                    } else {
                        DP_LOG_ERROR("[Preset] rename failed: " + oldName + " -> " + newName);
                    }
                };

                if (!isSamePath && newFile.existsAsFile()) {
                    devpiano::ui::jive::JiveModalDialog::launchConfirm({
                        .title = TRANS("Overwrite Preset?"),
                        .message = TRANS("A preset named \"{0}\" already exists.\nDo you want to overwrite it?")
                                       .replace("{0}", newName),
                        .okLabel = TRANS("Overwrite"),
                        .cancelLabel = TRANS("Cancel"),
                        .componentToCentreAround = &owner.getUiComponent(),
                        .onComplete =
                            [executeRename](bool overwrite) {
                                if (overwrite) {
                                    executeRename(true);
                                }
                            },
                    });
                    return;
                }

                executeRename(false);
            },
    });
}

void PresetFlowSupport::handleDeletePreset() {
    const auto targetId = owner.getSelectedPresetId();
    if (targetId.isEmpty()) {
        return;
    }

    refreshCache();
    auto it = std::ranges::find_if(cachedPresets, [&targetId](const auto& p) { return p.uuid == targetId; });
    if (it == cachedPresets.end()) {
        return;
    }
    auto name = it->name;
    auto uuid = it->uuid;
    devpiano::ui::jive::JiveModalDialog::launchConfirm({
        .title = TRANS("Delete Preset"),
        .message = TRANS("Delete preset \"{0}\"? This cannot be undone.").replace("{0}", name),
        .okLabel = TRANS("Delete"),
        .cancelLabel = TRANS("Cancel"),
        .componentToCentreAround = &owner.getUiComponent(),
        .onComplete =
            [this, name, uuid](bool confirmed) {
                if (!confirmed) {
                    return;
                }
                auto file = resolvePresetFile(name);
                if (!file.deleteFile()) {
                    // A locked/read-only file must not silently replace the current
                    // session with Default or report a successful deletion.
                    DP_LOG_ERROR("[Preset] failed to delete preset file: " + file.getFullPathName());
                    owner.showStatusMessage(TRANS("Failed to delete preset: {0}").replace("{0}", name), 2500);
                    return;
                }

                DP_LOG_INFO("[Preset] deleted: " + name + " (UUID: " + uuid + ")");

                // If the deleted preset was current, revert to default.
                if (currentPresetId == uuid) {
                    applyPresetData(makeDefaultPreset(), false);
                } else {
                    refreshCache(true);
                    updateUiAfterCommit();
                }
                owner.showStatusMessage(TRANS("Deleted preset: {0}").replace("{0}", name), 2500);
            },
    });
}

void PresetFlowSupport::handleImportPresetFile(const juce::File& file) {
    auto loaded = loadPreset(file);
    if (!loaded.has_value()) {
        DP_LOG_ERROR("[Preset] import FAILED: " + file.getFullPathName());
        return;
    }

    refreshCache();
    auto destFile = resolvePresetFile(loaded->name);
    const auto duplicateUuid = std::ranges::find_if(cachedPresets, [&loaded, &destFile](const auto& preset) {
        return preset.uuid == loaded->uuid && resolvePresetFile(preset.name) != destFile;
    });
    if (duplicateUuid != cachedPresets.end()) {
        DP_LOG_ERROR("[Preset] import rejected: duplicate UUID " + loaded->uuid);
        owner.showStatusMessage(TRANS("Preset import failed: duplicate UUID"), 2500);
        return;
    }

    auto performImport = [this, preset = *loaded, destFile] {
        if (savePreset(preset, destFile)) {
            DP_LOG_INFO("[Preset] imported: " + destFile.getFullPathName());
            refreshCache();
            applyPresetData(preset, true);
        }
    };

    if (destFile.existsAsFile()) {
        devpiano::ui::jive::JiveModalDialog::launchConfirm({
            .title = TRANS("Overwrite Preset?"),
            .message = TRANS("A preset named \"{0}\" already exists.\nDo you want to overwrite it?")
                           .replace("{0}", loaded->name),
            .okLabel = TRANS("Overwrite"),
            .cancelLabel = TRANS("Cancel"),
            .componentToCentreAround = &owner.getUiComponent(),
            .onComplete =
                [importAction = std::move(performImport)](bool confirmed) {
                    if (confirmed) {
                        importAction();
                    }
                },
        });
    } else {
        performImport();
    }
}

} // namespace devpiano::layout
