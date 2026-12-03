// ═══════════════════════════════════════════════════════════════════════════
// JIVE component accessors — independent translation unit (ENG-003/QUAL-014).
//
// These are MainComponent member-function definitions (declared in
// MainComponent.h), so they reach private members from their own TU; the
// former #include-into-MainComponent.cpp arrangement is gone.
// ═══════════════════════════════════════════════════════════════════════════

#include "MainComponent.h"

#include "UI/PluginPanelLayout.h"

#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Core/MusicTheory.h"
#include "Diagnostics/Log.h"
#include "UI/ComboSelection.h"
#include "UI/QwertyComponent.h"
#include "UI/jive/DesignTokens.h"
#include "UI/native/AdsrCurveComponent.h"
#include "UI/native/StatusBarMidiDot.h"

namespace {

[[nodiscard]] juce::String mainKnobId(devpiano::audio::PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return { descriptor.mainUiControlId.data(), descriptor.mainUiControlId.size() };
}

[[nodiscard]] double mainKnobDefault(devpiano::audio::PianoAcousticId id) {
    return devpiano::audio::pianoAcousticDescriptor(id).defaultValue;
}

[[nodiscard]] juce::String mainKnobLabelId(devpiano::audio::PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return { descriptor.mainLabelControlId.data(), descriptor.mainLabelControlId.size() };
}

[[nodiscard]] juce::String mainKnobLabel(devpiano::audio::PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return TRANS(juce::String(descriptor.mainLocaleKey.data(), descriptor.mainLocaleKey.size()));
}

/// Ellipsise a string to fit `maxWidth` pixels of the 14 pt UI font.
///
/// JIVE's TextComponent paints its AttributedString without clipping, so a
/// long single-line status text spills over the plugin selector combo to its
/// right. Truncate here instead (the full text goes into the tooltip).
juce::String ellipsiseForStatus(const juce::String& text, float maxWidth) {
    if (text.isEmpty()) {
        return text;
    }

    const auto safeWidth = juce::jmax(20.0f, maxWidth - 16.0f);
    const auto font = devpiano::jive::DesignTokens::getUnifiedUiFont(14.0f);
    if (juce::GlyphArrangement::getStringWidth(font, text) <= safeWidth) {
        return text;
    }

    const auto ellipsis = juce::String::charToString(0x2026);
    juce::String result = text;
    while (result.length() > 1 && juce::GlyphArrangement::getStringWidth(font, result + ellipsis) > safeWidth) {
        result = result.dropLastCharacters(1);
    }

    return result + ellipsis;
}
juce::String keySignatureToString(int ks) {
    // 调号以音级展示：-7..+7 的等价八度/半音偏移不会回退成 C。
    static constexpr const char* kKeyNames[]
        = { "C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B" };
    return kKeyNames[devpiano::core::keySignaturePitchClass(ks)];
}

} // namespace

// ── JIVE plugin panel accessors ────────────────────────────────────────────

void MainComponent::setPluginPathText(const juce::String& text) {
    if (auto* editor = viewHost.find<juce::TextEditor>("plugin-path-editor")) {
        editor->setText(text, juce::dontSendNotification);
        editor->repaint();
    }
}

juce::String MainComponent::getPluginPathText() const {
    if (auto* editor = viewHost.find<juce::TextEditor>("plugin-path-editor")) {
        return editor->getText();
    }
    return {};
}

juce::String MainComponent::getSelectedPluginIdentifier() const {
    if (auto* combo = viewHost.find<juce::ComboBox>("plugin-selector")) {
        const auto index = combo->getSelectedItemIndex();
        if (juce::isPositiveAndBelow(index, displayedPluginIdentifiers.size())) {
            return displayedPluginIdentifiers[index];
        }
    }
    return {};
}

void MainComponent::setPluginPanelExpanded(bool expanded) {
    appSettings.pluginPanelExpanded = expanded;
    if (viewHost.isValid()) {
        // Toolbar 30 + margin 2 + padding 8 + border 2 + path row 30 + margin 2 = 74.
        // Symmetrical 4px top and bottom padding.
        viewHost.setProperty("plugin-expanded-area", "height", expanded ? 32 : 0);
        viewHost.setProperty("plugin-panel", "height", expanded ? 74 : 42);
        viewHost.setButtonLabel("toggle-btn", juce::String::charToString(expanded ? 0x25B4 : 0x25BE));
        viewHost.relayoutContainer("plugin-panel");
        viewHost.relayoutContainer("main-area");
    }
    settingsStore.scheduleSave(appSettings);
}

void MainComponent::setInstrumentFilterVisible(bool visible) {
    if (!viewHost.isValid()) {
        return;
    }
    devpiano::ui::applyInstrumentFilterVisibility(viewHost, visible);
}

void MainComponent::showPluginBrowseDialog() {
    auto chooser = std::make_shared<juce::FileChooser>(TRANS("Select VST3 Plugin Folder"),
                                                       juce::File(getPluginPathText()), "", true);
    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                         [safeThis, chooser](const juce::FileChooser& fc) {
                             if (safeThis == nullptr) {
                                 return;
                             }
                             const auto folder = fc.getResult();
                             if (!folder.exists() || safeThis->pluginOperationController == nullptr) {
                                 return;
                             }
                             safeThis->setPluginPathText(folder.getFullPathName());
                             safeThis->pluginOperationController->scanPlugins();
                         });
}

namespace {

juce::String formatPluginStatusSummary(const devpiano::ui::PluginPanelState& state) {
    if (state.hasLoadedPlugin) {
        auto text = TRANS("Loaded: ") + state.currentPluginName;
        if (state.isPrepared) {
            text << " @ " << juce::String(state.preparedSampleRate, 0) << " Hz / "
                 << juce::String(state.preparedBlockSize);
        } else {
            text << TRANS(" [not prepared]");
        }
        if (state.isEditorOpen) {
            text << TRANS(" | Editor open");
        }
        return text;
    }

    if (state.isCurrentlyScanning) {
        return TRANS("Scanning: {0}...").replace("{0}", state.scanningPluginName);
    }

    if (state.lastLoadError.isNotEmpty() && state.lastLoadError != "No plugin load attempted yet.") {
        return TRANS("Load error: {0}").replace("{0}", state.lastLoadError);
    }

    if (state.lastPluginName.isNotEmpty()) {
        return TRANS("Last plugin: {0}").replace("{0}", state.lastPluginName);
    }

    const auto& summary = state.lastScanSummary;
    const auto blacklistSuffix = state.scanBlacklistedCount > 0
        ? " " + TRANS("{0} blacklisted.").replace("{0}", juce::String(state.scanBlacklistedCount))
        : juce::String();
    if (summary.startsWith("VST3 scan complete: ") && !summary.contains("no plugins")) {
        auto resultSuffix = (state.scanFailedCount > 0) ? TRANS(" failed (see log).") : TRANS(" failed.");
        resultSuffix << blacklistSuffix;
        return TRANS("VST3 scan complete: ") + juce::String(state.scanPluginCount) + TRANS(" plugin(s), ")
            + juce::String(state.scanFailedCount) + resultSuffix;
    }
    if (summary.startsWith("VST3 scan found no plugins; ")) {
        return TRANS("VST3 scan found no plugins: ") + juce::String(state.scanFailedCount) + TRANS(" failed (see log).")
            + blacklistSuffix;
    }
    if (summary.startsWith("Loaded cached plugin list: ")) {
        return TRANS("Loaded cached plugin list: ") + juce::String(state.scanPluginCount) + TRANS(" plugin(s).");
    }
    if (summary.isNotEmpty()) {
        return TRANS(summary);
    }

    auto text = TRANS(state.availableFormatsDescription);
    if (state.supportsVst3) {
        text << TRANS(" [VST3 ready]");
    }
    return text;
}

void updateScanningPluginPanel(devpiano::ui::ViewHost& viewHost, juce::ComboBox* selectorCombo) {
    if (selectorCombo != nullptr) {
        selectorCombo->clear(juce::dontSendNotification);
        selectorCombo->setTextWhenNothingSelected(TRANS("Scanning..."));
    }
    viewHost.setEnabled("scan-btn", false);
    viewHost.setEnabled("browse-btn", false);
    viewHost.setEnabled("load-btn", false);
}

void updateIdlePluginPanel(devpiano::ui::ViewHost& viewHost, const devpiano::ui::PluginPanelState& state,
                           juce::ComboBox* selectorCombo, juce::ComboBox* filterCombo,
                           juce::StringArray& displayedIdentifiers) {
    const auto filterId = filterCombo != nullptr ? filterCombo->getSelectedId() : 1;
    displayedIdentifiers.clear();

    if (selectorCombo != nullptr) {
        selectorCombo->clear(juce::dontSendNotification);
        selectorCombo->setTextWhenNothingSelected(TRANS("Select a scanned plugin..."));
        auto selectedIndex = -1;
        for (const auto& plugin : state.availablePlugins) {
            if ((filterId == 2 && !plugin.isInstrument) || (filterId == 3 && plugin.isInstrument)) {
                continue;
            }
            const auto index = displayedIdentifiers.size();
            displayedIdentifiers.add(plugin.identifier);
            selectorCombo->addItem(plugin.displayName, index + 1);
            if (plugin.identifier == state.preferredSelection) {
                selectedIndex = index;
            }
        }
        if (selectedIndex < 0 && !displayedIdentifiers.isEmpty()) {
            selectedIndex = 0;
        }
        selectorCombo->setSelectedItemIndex(selectedIndex, juce::dontSendNotification);
    }

    viewHost.setEnabled("scan-btn", true);
    viewHost.setEnabled("browse-btn", true);
    viewHost.setEnabled("load-btn", !displayedIdentifiers.isEmpty());
    viewHost.setEnabled("unload-btn", state.hasLoadedPlugin);
    viewHost.setEnabled("editor-btn", state.hasLoadedPlugin);
    viewHost.setEnabled("plugin-path-editor", true);
}

} // namespace

void MainComponent::updatePluginPanelState(const devpiano::ui::PluginPanelState& state) {
    if (!viewHost.isValid()) {
        return;
    }

    const juce::ScopedValueSetter<bool> svs(isUpdatingPluginSelector, true);

    auto* selectorCombo = viewHost.find<juce::ComboBox>("plugin-selector");
    auto* filterCombo = viewHost.find<juce::ComboBox>("plugin-filter-combo");

    if (state.isCurrentlyScanning) {
        displayedPluginIdentifiers.clear();
        updateScanningPluginPanel(viewHost, selectorCombo);
    } else {
        updateIdlePluginPanel(viewHost, state, selectorCombo, filterCombo, displayedPluginIdentifiers);
    }

    lastPluginStatusText = formatPluginStatusSummary(state);
    refreshPluginStatusEllipsis();
}

void MainComponent::refreshPluginStatusEllipsis() {
    // Re-truncate the status text to the label's current flex-allocated
    // width. updatePluginPanelState can run before the first layout, when
    // the label width is still 0 (and the 470 px fallback overflows narrow
    // windows) — re-apply after every layout so the text never spills into
    // the combo to its right.
    if (!viewHost.isValid() || lastPluginStatusText.isEmpty()) {
        return;
    }
    if (auto* statusComp = viewHost.find("plugin-status-label")) {
        const auto labelWidth = static_cast<float>(statusComp->getWidth());
        viewHost.setProperty("plugin-status-label", "text",
                             ellipsiseForStatus(lastPluginStatusText, labelWidth > 0.0f ? labelWidth - 4.0f : 470.0f));
        viewHost.setProperty("plugin-status-label", "tooltip", lastPluginStatusText);
    }
}

void MainComponent::refreshPluginPanelTexts() {
    if (!viewHost.isValid()) {
        return;
    }

    viewHost.setText("plugin-path-label", TRANS("VST3 Path"));
    viewHost.setButtonLabel("scan-btn", TRANS("Scan VST3"));
    viewHost.setButtonLabel("load-btn", TRANS("Load"));
    viewHost.setButtonLabel("unload-btn", TRANS("Unload"));
    viewHost.setButtonLabel("editor-btn", TRANS("Open Editor"));

    if (auto* combo = viewHost.find<juce::ComboBox>("plugin-filter-combo")) {
        const auto prevId = combo->getSelectedId();
        combo->clear(juce::dontSendNotification);
        combo->addItem(TRANS("All"), 1);
        combo->addItem(TRANS("Instruments Only"), 2);
        combo->addItem(TRANS("Effects Only"), 3);
        combo->setSelectedId(prevId > 0 ? prevId : 1, juce::dontSendNotification);
    }
    if (auto* combo = viewHost.find<juce::ComboBox>("plugin-selector")) {
        combo->setTextWhenNothingSelected(TRANS("Select a scanned plugin..."));
    }

    // Re-apply the last state to refresh status text (locale-dependent).
    refreshPluginUiState();
}

// ── JIVE controls panel accessors ──────────────────────────────────────────

float MainComponent::getMasterGain() const {
    return static_cast<float>(viewHost.getSliderValue("volume-knob", 0.0));
}

float MainComponent::getAttack() const {
    return static_cast<float>(viewHost.getSliderValue("attack-knob", 0.0));
}

float MainComponent::getDecay() const {
    return static_cast<float>(viewHost.getSliderValue("decay-knob", 0.0));
}

float MainComponent::getSustain() const {
    return static_cast<float>(viewHost.getSliderValue("sustain-knob", 0.0));
}

float MainComponent::getRelease() const {
    return static_cast<float>(viewHost.getSliderValue("release-knob", 0.0));
}

double MainComponent::getControlsPlaybackSpeed() const {
    return viewHost.getSliderValue("speed-knob", 1.0);
}

SettingsModel::BuiltinTone MainComponent::getBuiltinToneFromSettings() const {
    return appSettings.builtinTone;
}

float MainComponent::getPianoBrightness() const {
    return static_cast<float>(viewHost.getSliderValue(mainKnobId(devpiano::audio::PianoAcousticId::brightness),
                                                      mainKnobDefault(devpiano::audio::PianoAcousticId::brightness)));
}

float MainComponent::getPianoHammerHardness() const {
    return static_cast<float>(
        viewHost.getSliderValue(mainKnobId(devpiano::audio::PianoAcousticId::hammerHardness),
                                mainKnobDefault(devpiano::audio::PianoAcousticId::hammerHardness)));
}

float MainComponent::getPianoResonance() const {
    return static_cast<float>(viewHost.getSliderValue(mainKnobId(devpiano::audio::PianoAcousticId::resonance),
                                                      mainKnobDefault(devpiano::audio::PianoAcousticId::resonance)));
}

void MainComponent::setControlsValues(float masterGain, float attack, float decay, float sustain, float release) {
    if (!viewHost.isValid()) {
        return;
    }
    viewHost.setSliderValue("volume-knob", masterGain);
    viewHost.setSliderValue("attack-knob", attack);
    viewHost.setSliderValue("decay-knob", decay);
    viewHost.setSliderValue("sustain-knob", sustain);
    viewHost.setSliderValue("release-knob", release);
    if (auto* curve = viewHost.find<AdsrCurveComponent>("adsr-curve")) {
        curve->setParameters(attack, decay, sustain, release);
    }
}

void MainComponent::setControlsPianoValues(SettingsModel::BuiltinTone tone, float brightness, float hammerHardness,
                                           float resonance) {
    juce::ignoreUnused(tone);
    if (!viewHost.isValid()) {
        return;
    }
    viewHost.setSliderValue(mainKnobId(devpiano::audio::PianoAcousticId::brightness), brightness);
    viewHost.setSliderValue(mainKnobId(devpiano::audio::PianoAcousticId::hammerHardness), hammerHardness);
    viewHost.setSliderValue(mainKnobId(devpiano::audio::PianoAcousticId::resonance), resonance);
}

void MainComponent::setControlsPlaybackSpeed(double speed) {
    viewHost.setSliderValue("speed-knob", juce::jlimit(0.5, 2.0, speed));
}

void MainComponent::setControlsPresets(const juce::StringArray& presetIds, const juce::String& currentPresetId,
                                       const juce::StringArray& presetDisplayNames) {
    availablePresetIds = presetIds;
    if (!viewHost.isValid()) {
        return;
    }

    const juce::ScopedValueSetter<bool> svs(isUpdatingPresets, true);
    auto* combo = viewHost.find<juce::ComboBox>("preset-combo");

    if (combo != nullptr) {
        combo->clear(juce::dontSendNotification);
        combo->setTextWhenNothingSelected(TRANS("Default"));

        const auto selectedIndex = devpiano::ui::presetIdIndex(presetIds, currentPresetId);
        for (int i = 0; i < presetIds.size(); ++i) {
            const auto displayName = (i < presetDisplayNames.size()) ? presetDisplayNames[i] : presetIds[i];
            combo->addItem(displayName, i + 1);
        }

        if (presetIds.isEmpty()) {
            combo->setSelectedItemIndex(-1, juce::dontSendNotification);
        } else {
            combo->setSelectedItemIndex(selectedIndex, juce::dontSendNotification);
        }
    }

    updateControlsPresetActionButtons();
}

juce::String MainComponent::getSelectedPresetId() const {
    if (auto* combo = viewHost.find<juce::ComboBox>("preset-combo")) {
        const auto index = combo->getSelectedItemIndex();
        if (juce::isPositiveAndBelow(index, availablePresetIds.size())) {
            return availablePresetIds[index];
        }
    }
    return {};
}

void MainComponent::updateControlsPresetActionButtons() {
    const auto isUserPreset = getSelectedPresetId().isNotEmpty();
    viewHost.setEnabled("rename-preset-btn", isUserPreset);
    viewHost.setEnabled("delete-preset-btn", isUserPreset);
}

void MainComponent::setRecordingControlsState(devpiano::ui::RecordingControlsState state) {
    recordingControlsState = state;
    if (!viewHost.isValid()) {
        return;
    }

    auto recordEnabled = true;
    auto playEnabled = state.hasTake;
    auto stopEnabled = false;
    auto backToStartEnabled = state.hasTake;
    auto exportMidiEnabled = state.hasTake && state.canExportMidiTake;
    auto exportWavEnabled = state.hasTake && state.canExportWavTake;
    auto importMidiEnabled = true;
    auto saveEnabled = false;
    auto openEnabled = false;

    switch (state.state) {
    case devpiano::ui::RecordingState::idle:
        saveEnabled = state.hasTake;
        openEnabled = true;
        break;
    case devpiano::ui::RecordingState::recording:
    case devpiano::ui::RecordingState::recordingPaused:
        recordEnabled = false;
        playEnabled = true;
        backToStartEnabled = false;
        exportMidiEnabled = false;
        exportWavEnabled = false;
        importMidiEnabled = false;
        stopEnabled = true;
        saveEnabled = false;
        openEnabled = false;
        break;
    case devpiano::ui::RecordingState::playing:
    case devpiano::ui::RecordingState::playingPaused:
        recordEnabled = false;
        playEnabled = true;
        backToStartEnabled = state.hasTake;
        exportMidiEnabled = false;
        exportWavEnabled = false;
        importMidiEnabled = false;
        stopEnabled = true;
        saveEnabled = false;
        openEnabled = false;
        break;
    }

    viewHost.setEnabled("record-btn", recordEnabled);
    viewHost.setEnabled("play-btn", playEnabled);
    viewHost.setEnabled("stop-btn", stopEnabled);
    viewHost.setEnabled("back-btn", backToStartEnabled);
    viewHost.setEnabled("import-midi-btn", importMidiEnabled);
    viewHost.setEnabled("export-midi-btn", exportMidiEnabled);
    viewHost.setEnabled("export-wav-btn", exportWavEnabled);
    viewHost.setEnabled("save-perf-btn", saveEnabled);
    viewHost.setEnabled("open-perf-btn", openEnabled);

    const auto setLatched = [this](const char* id, bool active) {
        if (auto* btn = viewHost.find<juce::Button>(id)) {
            btn->setToggleState(active, juce::dontSendNotification);
        }
    };
    setLatched("record-btn",
               state.state == devpiano::ui::RecordingState::recording
                   || state.state == devpiano::ui::RecordingState::recordingPaused);
    setLatched("play-btn",
               state.state == devpiano::ui::RecordingState::playing
                   || state.state == devpiano::ui::RecordingState::recording);
    setLatched("stop-btn", false);
    setLatched("back-btn", false);
}

juce::Rectangle<int> MainComponent::getRecentFilesButtonScreenBounds() const {
    if (auto* btn = viewHost.find("recent-btn")) {
        return btn->getScreenBounds();
    }
    return {};
}

void MainComponent::refreshControlsTexts() {
    if (!viewHost.isValid()) {
        return;
    }

    viewHost.setText("volume-label", TRANS("Volume"));
    viewHost.setText("attack-label", TRANS("Attack"));
    viewHost.setText("decay-label", TRANS("Decay"));
    viewHost.setText("sustain-label", TRANS("Sustain"));
    viewHost.setText("release-label", TRANS("Release"));
    viewHost.setText("tone-label", TRANS("Tone"));
    for (const auto id :
         { devpiano::audio::PianoAcousticId::brightness, devpiano::audio::PianoAcousticId::hammerHardness,
           devpiano::audio::PianoAcousticId::resonance }) {
        viewHost.setText(mainKnobLabelId(id), mainKnobLabel(id));
    }
    viewHost.setText("preset-card-title", TRANS("Performance Preset"));
    viewHost.setText("adsr-curve-title", TRANS("ADSR Curve"));
    viewHost.setText("transport-card-title", TRANS("Transport Controls"));
    viewHost.setText("qwerty-title-label", TRANS("QWERTY Performance Map"));
    viewHost.setProperty("qwerty-group-btn", "tooltip", TRANS("Switch Layout Group (` key or click)"));
    viewHost.setProperty("qwerty-toggle-btn", "tooltip", TRANS("Toggle QWERTY Visualizer"));
    viewHost.setButtonLabel("metronome-tap-btn", TRANS("Tap"));
    viewHost.setProperty("metronome-tap-btn", "title", TRANS("Tap Tempo"));
    viewHost.setProperty("metronome-toggle-btn", "tooltip", TRANS("Toggle Metronome (Ctrl+M)"));
    viewHost.setProperty("metronome-bpm-btn", "tooltip", TRANS("Adjust Tempo / Time Signature"));
    viewHost.setProperty("metronome-tap-btn", "tooltip", TRANS("Tap at least twice at the desired beat to set tempo"));
    if (auto* combo = viewHost.find<juce::ComboBox>("preset-combo")) {
        combo->setTextWhenNothingSelected(TRANS("Default"));
    }
    viewHost.setText("speed-label", TRANS("Playback Speed"));
    viewHost.setButtonLabel("save-preset-btn", TRANS("New"));
    viewHost.setButtonLabel("rename-preset-btn", TRANS("Rename"));
    viewHost.setButtonLabel("delete-preset-btn", TRANS("Delete"));
    viewHost.setProperty("record-btn", "tooltip", TRANS("Record"));
    viewHost.setProperty("play-btn", "tooltip", TRANS("Play"));
    viewHost.setProperty("stop-btn", "tooltip", TRANS("Stop"));
    viewHost.setProperty("back-btn", "tooltip", TRANS("Back to Start"));
    viewHost.setButtonLabel("export-midi-btn", TRANS("Export"));
    viewHost.setButtonLabel("export-wav-btn", TRANS("Export WAV"));
    viewHost.setButtonLabel("import-midi-btn", TRANS("Import"));
    viewHost.setButtonLabel("recent-btn", TRANS("Recent"));
    viewHost.setButtonLabel("save-perf-btn", TRANS("Save"));
    viewHost.setButtonLabel("open-perf-btn", TRANS("Open"));
    viewHost.setButtonLabel("song-info-btn", TRANS("Info"));

    if (auto* curve = viewHost.find<AdsrCurveComponent>("adsr-curve")) {
        curve->repaint();
    }

    setRecordingControlsState(recordingControlsState);
    updateMetronomeUi();
}

CustomKeyboard& MainComponent::getCustomKeyboard() {
    if (customKeyboardRef != nullptr) {
        return *customKeyboardRef;
    }
    if (fallbackKeyboard == nullptr) {
        fallbackKeyboard = std::make_unique<CustomKeyboard>(audioEngine.getKeyboardState());
    }
    return *fallbackKeyboard;
}

devpiano::layout::PerformancePreset MainComponent::captureRecordingPresetSnapshot() {
    jassert(presetFlowSupport != nullptr);
    return presetFlowSupport->captureCurrentState(keyboardMidiMapper.getLayout().name,
                                                  presetFlowSupport->getCurrentPresetId());
}

void MainComponent::closePluginEditorWindowForAsyncClose() {
    if (pluginOperationController != nullptr) {
        pluginOperationController->closePluginEditorWindow();
    }
}

void MainComponent::requestPluginEditorWindowClosedAsync() {
    if (pluginOperationController != nullptr) {
        pluginOperationController->requestEditorWindowClosedAsync();
    }
}

void MainComponent::setKeyboardViewPosition(int midiNote, int pixelOffset) {
    auto* viewport = viewHost.find<KeyboardViewport>("custom-keyboard");
    if (viewport == nullptr) {
        return;
    }

    auto& keyboard = viewport->getCustomKeyboard();
    if (pixelOffset >= 0) {
        viewport->setViewPosition(pixelOffset, 0);
    } else if (midiNote >= 0 && midiNote <= 127) {
        int whiteCount = 0;
        for (int n = 0; n < midiNote; ++n) {
            if (devpiano::ui::isWhiteKey(n)) {
                ++whiteCount;
            }
        }
        auto x = static_cast<int>(static_cast<float>(whiteCount) * keyboard.getKeyboardSettings().keyWidth);
        viewport->setViewPosition(x, 0);
    }
}

// ── JIVE QWERTY visualizer accessors ───────────────────────────────────────

devpiano::ui::QwertyComponent& MainComponent::getQwertyVisualizer() {
    if (qwertyComponentRef == nullptr) {
        qwertyComponentRef = viewHost.find<devpiano::ui::QwertyComponent>("qwerty-visualizer");
        jassert(qwertyComponentRef != nullptr);
        if (qwertyComponentRef == nullptr) {
            static devpiano::ui::QwertyComponent fallbackVisualizer;
            return fallbackVisualizer;
        }
    }
    return *qwertyComponentRef;
}

void MainComponent::setQwertyVisualizerExpanded(bool expanded, bool adjustWindowHeight) {
    appSettings.qwertyVisualizerExpanded = expanded;
    if (viewHost.isValid()) {
        viewHost.setProperty("qwerty-expanded-area", "height",
                             expanded ? devpiano::ui::jive::kQwertyExpandedContentHeight : 0);
        viewHost.setProperty("qwerty-card", "height",
                             expanded ? devpiano::ui::jive::kQwertyExpandedCardHeight
                                      : devpiano::ui::jive::kQwertyCollapsedCardHeight);
        viewHost.setProperty("qwerty-card", "min-height",
                             expanded ? devpiano::ui::jive::kQwertyExpandedCardHeight
                                      : devpiano::ui::jive::kQwertyCollapsedCardHeight);
        viewHost.setButtonLabel("qwerty-toggle-btn", juce::String::charToString(expanded ? 0x25B4 : 0x25BE));
        viewHost.relayoutContainer("qwerty-card");
        viewHost.relayoutContainer("content-row");
        viewHost.relayoutContainer("main-area");
    }
    settingsStore.scheduleSave(appSettings);

    if (adjustWindowHeight) {
        if (auto* resizable = dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent())) {
            if (!resizable->isFullScreen()) {
                if (auto* peer = resizable->getPeer()) {
                    if (peer->isMinimised()) {
                        return;
                    }
                }
                constexpr int delta = devpiano::ui::jive::kQwertyCardHeightDelta;
                const auto currentBounds = resizable->getBounds();
                const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(currentBounds);
                const auto* primary = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
                // 逐级回退解析工作区：当前屏幕 -> 主屏幕 -> 安全默认值（无头环境防崩溃）。
                auto screenArea = juce::Rectangle<int>(0, 0, 1920, 1080);
                if (display != nullptr) {
                    screenArea = display->userBounds.toNearestInt();
                } else if (primary != nullptr) {
                    screenArea = primary->userBounds.toNearestInt();
                }

                const auto limits = getMainContentResizeLimits();
                const int minH = expanded ? limits.getY()
                                          : juce::jmax(0, limits.getY() - devpiano::ui::jive::kQwertyCardHeightDelta);
                const int maxH = limits.getHeight();
                const int newHeight = juce::jlimit(minH, maxH, currentBounds.getHeight() + (expanded ? delta : -delta));
                int newY = currentBounds.getY();

                // 展开防越界：若增加高度后底边超出当前屏幕工作区（如任务栏），向上平移补偿
                if (expanded && newY + newHeight > screenArea.getBottom()) {
                    newY = juce::jmax(screenArea.getY(), screenArea.getBottom() - newHeight);
                }

                // 展开时先更新 bounds 再收紧 limits，避免旧 limits 触发向下瞬态扩展导致贴底闪烁；
                // 折叠时先放宽 limits 再更新 bounds，避免新高度被旧 minH 强制拦截。
                if (expanded) {
                    resizable->setBounds(currentBounds.getX(), newY, currentBounds.getWidth(), newHeight);
                    resizable->setResizeLimits(limits.getX(), minH, limits.getWidth(), maxH);
                } else {
                    resizable->setResizeLimits(limits.getX(), minH, limits.getWidth(), maxH);
                    resizable->setBounds(currentBounds.getX(), newY, currentBounds.getWidth(), newHeight);
                }
            }
        }
    }
}
void MainComponent::updateQwertyVisualizer() {
    if (!viewHost.isValid()) {
        return;
    }
    if (qwertyComponentRef == nullptr) {
        qwertyComponentRef = viewHost.find<devpiano::ui::QwertyComponent>("qwerty-visualizer");
    }
    const auto snapshot = keyboardMidiMapper.createQwertySnapshot(appSettings.keySignature);
    if (auto* viewport = viewHost.find<KeyboardViewport>("custom-keyboard")) {
        viewport->getCustomKeyboard().setKeyboardLayout(snapshot);
    }
    if (qwertyComponentRef != nullptr) {
        qwertyComponentRef->updateViewModel(snapshot);
    }
    viewHost.setButtonLabel("qwerty-group-btn",
                            "[" + TRANS("Group") + " " + keyboardMidiMapper.getActiveGroup().name + "]");
    std::array<std::uint16_t, 2> regionChannels {};
    const auto collectChannels = [&](const auto& rows) {
        for (const auto& row : rows) {
            for (const auto& key : row.keys) {
                if (key.velocity <= 0.0f || key.mappedMidiNote < 0) {
                    continue;
                }
                if (key.region == devpiano::core::KeyboardRegion::regionA) {
                    regionChannels[0] |= static_cast<std::uint16_t>(1U << (key.mappedMidiChannel - 1));
                } else if (key.region == devpiano::core::KeyboardRegion::regionB) {
                    regionChannels[1] |= static_cast<std::uint16_t>(1U << (key.mappedMidiChannel - 1));
                }
            }
        }
    };
    collectChannels(snapshot.rows);
    collectChannels(snapshot.numpadRows);
    const auto channelsText = [](std::uint16_t mask) {
        juce::String text;
        for (int channel = 1; channel <= 16; ++channel) {
            if ((mask & (1U << (channel - 1))) != 0) {
                if (text.isNotEmpty()) {
                    text += "/";
                }
                text += juce::String(channel);
            }
        }
        return text.isEmpty() ? juce::String("--") : text;
    };
    const auto groupChannel = keyboardMidiMapper.getActiveGroup().channel;
    const auto routingHint = snapshot.partitionMode == devpiano::core::KeyboardPartitionMode::off
        ? TRANS("Partition mode is off. Group channel: {0}.")
              .replace("{0}", groupChannel == 0 ? TRANS("Inherit") : juce::String(groupChannel))
        : (groupChannel != 0 ? TRANS("Group channel {0} overrides both regions. A output: {1}; B output: {2}.")
                                   .replace("{0}", juce::String(groupChannel))
                             : TRANS("Group inherits region channels. A output: {1}; B output: {2}."))
              .replace("{1}", channelsText(regionChannels[0]))
              .replace("{2}", channelsText(regionChannels[1]));
    if (auto* button = viewHost.find<juce::Button>("qwerty-group-btn")) {
        button->setTooltip(routingHint);
    }
    if (settingsWindowManager != nullptr) {
        settingsWindowManager->refreshPerformanceRoutingHint(routingHint);
    }
    if (snapshot.detectedChord.isValid && snapshot.detectedChord.quality != devpiano::core::ChordQuality::unknown) {
        viewHost.setText("qwerty-chord-badge", "[" + snapshot.detectedChord.chordName + "]");
    } else {
        viewHost.setText("qwerty-chord-badge", "");
    }
}

int MainComponent::getKeyboardViewPositionX() const noexcept {
    if (auto* viewport = viewHost.find<KeyboardViewport>("custom-keyboard")) {
        return viewport->getViewPositionX();
    }
    return 0;
}
void MainComponent::finishPluginUiAction(bool shouldSaveSettings) {
    reconcileHeldPerformanceInput();
    if (shouldSaveSettings) {
        saveSettingsSoon();
    }

    refreshReadOnlyUiStateFromCurrentSnapshot();
    restoreKeyboardFocus();
}

void MainComponent::logCurrentAudioDeviceDiagnostics(const juce::String& context) const {
    const auto diagnostics
        = devpiano::audio::buildAudioDeviceDiagnostics(appSettings.audioDeviceState.get(), deviceManager);
    DP_LOG_INFO("[AudioDevice] " + context + "\n" + diagnostics.detailedSummary);
}

devpiano::core::AppState MainComponent::buildAppStateSnapshot() const {
    return devpiano::core::buildCurrentAppStateSnapshot(
        appSettings, deviceManager, pluginHost,
        pluginOperationController != nullptr && pluginOperationController->hasEditorWindowOpen(), keyboardMidiMapper);
}

void MainComponent::applyLanguage(const juce::String& code) {
    devpiano::locale::activate(devpiano::locale::codeToLanguage(code));
    refreshAllTexts();
}

void MainComponent::refreshAllTexts() {
    if (!viewHost.isValid()) {
        return;
    }
    refreshPluginPanelTexts();
    refreshControlsTexts();
    updateQwertyVisualizer();
    viewHost.refreshTitles();
    if (customKeyboardRef != nullptr) {
        customKeyboardRef->repaint();
    }
    updateStatusBar();
}

double MainComponent::getCurrentRuntimeSampleRate() const {
    if (auto* device = deviceManager.getCurrentAudioDevice()) {
        const auto rate = device->getCurrentSampleRate();
        if (rate > 0.0) {
            return rate;
        }
    }

    return appSettings.getAudioSettingsView().sampleRate;
}

int MainComponent::getCurrentRuntimeBlockSize() const {
    if (auto* device = deviceManager.getCurrentAudioDevice()) {
        const auto size = device->getCurrentBufferSizeSamples();
        if (size > 0) {
            return size;
        }
    }

    return appSettings.getAudioSettingsView().bufferSize;
}

MainComponent::RuntimeAudioConfig MainComponent::getCurrentRuntimeAudioConfig() const {
    return { .sampleRate = getCurrentRuntimeSampleRate(), .blockSize = getCurrentRuntimeBlockSize() };
}

void MainComponent::runPluginActionWithAudioDeviceRebuild(
    const std::function<void(const RuntimeAudioConfig&)>& action) {
    struct AudioDeviceRebuildGuard final {
        explicit AudioDeviceRebuildGuard(MainComponent& ownerIn)
            : owner(ownerIn) {
        }
        ~AudioDeviceRebuildGuard() {
            owner.finishAudioDeviceRebuild();
        }

        MainComponent& owner;
    };

    const auto runtimeAudioConfig = getCurrentRuntimeAudioConfig();
    latencyFaultReprepareTriggered = false;
    prepareForAudioDeviceRebuild();
    const AudioDeviceRebuildGuard rebuildGuard(*this);
    action(runtimeAudioConfig);
}

void MainComponent::runPluginActionWithAudioDeviceRebuild(const std::function<void()>& action) {
    runPluginActionWithAudioDeviceRebuild([&action](const RuntimeAudioConfig&) { action(); });
}

void MainComponent::saveRecentFiles() {
    appSettings.recentFilesSerialized = recentFiles.toString();
    saveSettingsSoon();
}

namespace {

juce::String getRecentFileIconPrefix(const juce::String& extension) {
    if (extension == ".devpiano") {
        return juce::String::fromUTF8("\xe2\x99\xaa "); // ♪
    }
    if (extension == ".mid" || extension == ".midi") {
        return juce::String::fromUTF8("\xe2\x99\xab "); // ♫
    }
    return "? ";
}

} // namespace

void MainComponent::showRecentFilesMenu() {
    juce::PopupMenu menu;
    recentFiles.removeNonExistentFiles();

    const auto numFiles = recentFiles.getNumFiles();
    int itemId = 1;

    if (numFiles == 0) {
        menu.addItem(0, TRANS("(no recent files)"), false, false);
    } else {
        for (int i = 0; i < numFiles; ++i) {
            auto file = recentFiles.getFile(i);
            auto name = file.getFileName();
            auto ext = file.getFileExtension().toLowerCase();
            menu.addItem(itemId++, getRecentFileIconPrefix(ext) + name);
        }
    }

    const int clearId = itemId;
    if (numFiles > 0) {
        menu.addSeparator();
        menu.addItem(clearId, TRANS("Clear Recent Files"));
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(getRecentFilesButtonScreenBounds()),
                       [safe = juce::Component::SafePointer<MainComponent>(this), numFiles, clearId](int result) {
                           if (safe == nullptr || result == 0) {
                               return;
                           }

                           if (result == clearId) {
                               safe->recentFiles.clear();
                               safe->saveRecentFiles();
                               return;
                           }

                           const auto index = result - 1;
                           if (!juce::isPositiveAndBelow(index, numFiles)) {
                               return;
                           }

                           auto file = safe->recentFiles.getFile(index);
                           if (!file.exists()) {
                               return;
                           }

                           auto ext = file.getFileExtension().toLowerCase();
                           if (ext == ".devpiano") {
                               safe->recordingSessionController->handleOpenPerformanceFile(file);
                           } else if (ext == ".mid" || ext == ".midi") {
                               safe->recordingSessionController->handleImportMidiFile(file);
                           }
                       });
}
// ── JIVE status bar accessors ──────────────────────────────────────────────

void MainComponent::updateStatusBar() {
    if (!viewHost.isValid()) {
        return;
    }

    // 1. Left: active plugin/synth & preset name (or transient status toast)
    juce::String displayText;
    if (statusToastTicksRemaining > 0 && statusToastText.isNotEmpty()) {
        displayText = statusToastText;
    } else {
        juce::String sourceName;
        if (const auto* desc = pluginHost.getLoadedPluginDescription()) {
            sourceName = "VST3: " + desc->name;
        } else {
            sourceName = (appSettings.builtinTone == SettingsModel::BuiltinTone::piano) ? TRANS("Built-in: Piano")
                                                                                        : TRANS("Built-in: Sine");
        }
        const auto presetName
            = (presetFlowSupport != nullptr) ? presetFlowSupport->getCurrentPresetDisplayName() : juce::String {};
        displayText = presetName.isNotEmpty() ? (sourceName + " (" + presetName + ")") : sourceName;
    }
    viewHost.setText("plugin-name-label", displayText);

    // 2. Centre: audio driver backend, sample rate, buffer size, latency, CPU load
    const auto bullet = " " + juce::String::charToString(0x2022) + " ";

    juce::String audioText;
    if (auto* dev = deviceManager.getCurrentAudioDevice()) {
        const auto type = dev->getTypeName();
        const auto sr = dev->getCurrentSampleRate();
        const auto bs = dev->getCurrentBufferSizeSamples();
        const auto latencyMs = (sr > 0.0) ? (static_cast<float>(bs) / static_cast<float>(sr) * 1000.0f) : 0.0f;
        const auto cpu = juce::roundToInt(deviceManager.getCpuUsage() * 100.0f);

        audioText = type + bullet + juce::String(sr / 1000.0, 1) + " kHz / " + juce::String(bs) + " spl ("
            + juce::String(latencyMs, 1) + " ms)" + bullet + "CPU: " + juce::String(cpu) + "%";
    } else {
        audioText = TRANS("No Audio Device");
    }
    viewHost.setText("audio-info-label", audioText);

    // 3. Right: key signature, transpose, keyboard layout, pedal indicators
    const auto keyName = keySignatureToString(appSettings.keySignature);
    const auto transposeStr = (appSettings.midiTranspose ? (TRANS("Transpose: On") + " / ") : "")
        + (appSettings.keySignature >= 0 ? "+" : "") + juce::String(appSettings.keySignature);
    auto layoutName = keyboardMidiMapper.getLayout().name;
    if (layoutName.isEmpty()) {
        layoutName = "Standard";
    }

    juce::String pedalIndicator;
    const auto isSync = (keyboardMidiMapper.getSustainPolicy() == devpiano::core::SustainPolicy::syncPedal);
    const auto hasSoft = keyboardMidiMapper.isSoftPedalDown();
    const auto hasSost = keyboardMidiMapper.isSostenutoPedalDown();
    const auto hasSustain = keyboardMidiMapper.isSustainPedalDown();
    juce::StringArray activePedals;
    if (hasSoft) {
        activePedals.add("UNA CORDA");
    }
    if (hasSost) {
        activePedals.add("SOSTENUTO");
    }
    if (hasSustain) {
        activePedals.add(isSync ? "SYNC PEDAL" : "SUSTAIN");
    }
    if (!activePedals.isEmpty()) {
        pedalIndicator = bullet + "[" + activePedals.joinIntoString(" + ") + "]";
    }
    juce::String metronomeIndicator;
    if (audioEngine.isMetronomeEnabled()) {
        juce::String dot;
        if (metronomePulseBrightness > 0.05f) {
            dot = audioEngine.getMetronomeIsDownbeat() ? juce::String::charToString(0x25CF)
                                                       : juce::String::charToString(0x25CB);
        } else {
            dot = juce::String::charToString(0x2022);
        }
        metronomeIndicator = bullet + juce::String(juce::roundToInt(audioEngine.getMetronomeBpm())) + " "
            + devpiano::core::getTimeSignatureName(audioEngine.getMetronomeTimeSignature()) + " " + dot;
    }
    viewHost.setText("metronome-status-label", metronomeIndicator);
    const auto groupIndicator = " [" + TRANS("Group") + " " + keyboardMidiMapper.getActiveGroup().name + "]";
    const auto statusRight
        = keyName + " (" + transposeStr + ")" + bullet + layoutName + groupIndicator + pedalIndicator;
    viewHost.setText("time-label", statusRight);
}

void MainComponent::showStatusMessage(const juce::String& text, int timeoutMs) {
    statusToastText = text;
    statusToastTicksRemaining = juce::jmax(1, timeoutMs * 30 / 1000);
    updateStatusBar();
}

void MainComponent::notifyMidiActivity() {
    if (auto* dot = getStatusBarMidiDot()) {
        dot->triggerActivity(4);
    }
}

StatusBarMidiDot* MainComponent::getStatusBarMidiDot() const {
    return viewHost.find<StatusBarMidiDot>("midi-dot");
}
