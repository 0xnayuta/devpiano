#include "MainComponent.h"

#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Diagnostics/Log.h"
#include "Plugin/PluginFlowSupport.h"
#include "Recording/RecordedPreset.h"
#include "UI/CustomKeyboard.h"
#include "UI/KeyBindingEditDialog.h"
#include "UI/PluginPanelStateBuilder.h"
#include "UI/QwertyComponent.h"
#include "UI/jive/DesignTokens.h"
#include "UI/jive/JiveComponentRegistry.h"
#include "UI/jive/JiveUtils.h"
#include "UI/jive/StyleBootstrap.h"
#include "UI/native/AdsrCurveComponent.h"
#include "UI/native/StatusBarMidiDot.h"
#include "UI/native/TimelineBar.h"

#include "Input/Win32NativeInputBridge.h"
#if JUCE_WINDOWS
struct HWND__;
using HWND = HWND__*;
struct HIMC__;
using HIMC = HIMC__*;
extern "C" HIMC __stdcall ImmAssociateContext(HWND, HIMC);
#endif

namespace {
// Window size limits live in design_tokens.json (single source of truth);
// DesignTokens falls back to the shipped JSON values when the file is missing.

juce::String makeSafeUiText(juce::String text) {
    text = text.replaceCharacters("\r\n\t", "   ");

    constexpr auto maxLen = 1024;
    if (text.length() > maxLen) {
        text = text.substring(0, maxLen);
    }

    return text;
}

#if JUCE_WINDOWS
void suppressImeForPeer(juce::ComponentPeer* peer) {
    if (peer == nullptr) {
        return;
    }

    if (auto hwnd = static_cast<HWND>(peer->getNativeHandle())) {
        ImmAssociateContext(hwnd, nullptr);
    }
}
#endif
}

MainComponent::MainComponent() {
    devPianoLogger = std::make_unique<devpiano::diagnostics::DevPianoLogger>();
    juce::Logger::setCurrentLogger(devPianoLogger.get());
    settingsStore.load(appSettings);
    audioEngine.setPianoVoiceCount(appSettings.pianoVoiceCount);
    audioEngine.setPluginHost(&pluginHost);
    audioEngine.setRecordingEngine(&recordingEngine);

    midiChannelMapper = std::make_unique<devpiano::midi::MidiChannelMapper>(
        appSettings.channelMatrix, appSettings.midiTranspose, appSettings.keySignature);
    keyboardMidiMapper.setChannelMapper(midiChannelMapper.get());
    keyboardMidiMapper.setSustainPolicy(appSettings.sustainPolicy);
    audioEngine.setSustainPolicy(appSettings.sustainPolicy);
    audioEngine.setMetronomeEnabled(appSettings.metronomeEnabled);
    audioEngine.setMetronomeBpm(appSettings.metronomeBpm);
    audioEngine.setMetronomeTimeSignature(appSettings.metronomeTimeSignature);
    audioEngine.setMetronomeVolume(appSettings.metronomeVolume);
    keyboardMidiMapper.setCadenceDynamicsEnabled(appSettings.cadenceDynamicsEnabled);
    keyboardMidiMapper.setVelocityHumanizerEnabled(appSettings.velocityHumanizeAmount > 0.0001f);
    keyboardMidiMapper.setVelocityHumanizeAmount(appSettings.velocityHumanizeAmount);
    keyboardMidiMapper.setBaseVelocityBias(appSettings.baseVelocityBias);
    keyboardMidiMapper.setPartitionMode(appSettings.partitionMode);
    audioEngine.setInstrumentLayers(appSettings.layers);
    keyboardMidiMapper.setNotePreparationCallback([this](int channel) { handleNoteStarted(channel); });
    keyboardMidiMapper.setSustainPedalCallback([this](bool isDown) { handlePedalStateChanged(64, isDown); });
    keyboardMidiMapper.setSyncPedalResetCallback([this] { audioEngine.resetSyncPedal(); });
    keyboardMidiMapper.setSostenutoPedalCallback([this](bool isDown) { handlePedalStateChanged(66, isDown); });
    keyboardMidiMapper.setSoftPedalCallback([this](bool isDown) { handlePedalStateChanged(67, isDown); });
    keyboardMidiMapper.setGroupChangeCallback([this](uint8_t) {
        updateQwertyVisualizer();
        updateStatusBar();
        saveSettingsSoon();
        schedulePresetAutoSave();
    });
    presetFlowSupport
        = std::make_unique<devpiano::layout::PresetFlowSupport>(static_cast<devpiano::layout::PresetFlowHost&>(*this));
    recordingSessionController = std::make_unique<devpiano::recording::RecordingSessionController>(
        static_cast<devpiano::recording::RecordingSessionHost&>(*this), recordingEngine, audioEngine, appSettings);
    pluginOperationController = std::make_unique<devpiano::plugin::PluginOperationController>(
        static_cast<devpiano::plugin::PluginOperationHost&>(*this), pluginHost, appSettings);
    settingsWindowManager = std::make_unique<devpiano::settings::SettingsWindowManager>();

    initialiseUi();
    initialiseFromPreset();

    syncUiFromSettings();
    applyUiStateToAudioEngine();

    initialiseAudioDevice();
    suppressTextInputMethods();

    pluginOperationController->restorePluginStateOnStartup();
    refreshReadOnlyUiStateFromCurrentSnapshot();

    startTimerHz(30);
    restoreKeyboardFocus();
    applyLanguage(appSettings.languageCode);
    audioEngine.getKeyboardState().addListener(this);
    updateStatusBar();
}
bool MainComponent::prepareForShutdown() {
    setEnabled(false);
    return recordingSessionController == nullptr || recordingSessionController->prepareForShutdown();
}

MainComponent::~MainComponent() {
    setLookAndFeel(nullptr);
    // Restore the JUCE default global LookAndFeel (see initialiseUi).
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    stopTimer();
    audioEngine.getKeyboardState().removeListener(this);
    if (auto* top = getTopLevelComponent()) {
        devpiano::input::Win32NativeInputBridge::detach(*top);
    }

    appSettings.keyboardScrollOffsetX = getKeyboardViewPositionX();
    saveSettingsNow();

    pluginOperationController.reset();
    shutdownAudio();
    if (recordingSessionController != nullptr) {
        recordingSessionController->onFileOpened = {};
    }
    audioEngine.setRecordingEngine(nullptr);
    pluginHost.unloadPlugin();
    settingsWindowManager.reset();

    // Detach JIVE style sheets before component destruction: GuiItem's member
    // declaration order would destroy each Component before its StyleSheet,
    // leaving ComponentInteractionState to call removeMouseListener() on a
    // dead Component. Collect owning references first so every StyleSheet
    // dies while its Component is still alive; `jiveComponents` then unwinds
    // at the end of this scope, destroying the Components strictly after
    // their StyleSheets (children before parents, as JUCE requires).
    viewHost.reset();
    devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();

    juce::Logger::setCurrentLogger(nullptr);
}

void MainComponent::parentHierarchyChanged() {
    juce::AudioAppComponent::parentHierarchyChanged();
    if (auto* top = getTopLevelComponent()) {
        devpiano::input::Win32NativeInputBridge::attach(
            *top,
            [weak = juce::Component::SafePointer<MainComponent>(this)](int keyCode, const juce::ModifierKeys& mods) {
                if (weak == nullptr || weak->isKeyboardInputSuppressed()) {
                    return false;
                }
                const auto res = weak->keyboardMidiMapper.handleKeyPressed(juce::KeyPress(keyCode, mods, 0),
                                                                           weak->audioEngine.getKeyboardState());
                if (res) {
                    weak->notifyMidiActivity();
                    weak->updateQwertyVisualizer();
                }
                return res || devpiano::core::isNumpadKeyCode(keyCode);
            },
            [weak = juce::Component::SafePointer<MainComponent>(this)](int keyCode) {
                juce::ignoreUnused(keyCode);
                if (weak != nullptr) {
                    if (weak->isKeyboardInputSuppressed()) {
                        weak->keyboardMidiMapper.reconcileReleasedKeys(juce::ModifierKeys::getCurrentModifiers(),
                                                                       weak->audioEngine.getKeyboardState());
                    } else {
                        weak->keyboardMidiMapper.handleKeyStateChanged(weak->audioEngine.getKeyboardState());
                    }
                    weak->updateQwertyVisualizer();
                }
            },
            [weak = juce::Component::SafePointer<MainComponent>(this)] {
                if (weak == nullptr) {
                    return;
                }
                if (weak->isKeyboardInputSuppressed()) {
                    // Text entry owns the keyboard: never start notes, but a
                    // key held before the drag must still be released. The
                    // modal loop freezes the cached modifiers, so read them
                    // from the OS like pollPhysicalKeys does.
                    if (weak->keyboardMidiMapper.reconcileReleasedKeys(
                            juce::ComponentPeer::getCurrentModifiersRealtime(), weak->audioEngine.getKeyboardState())) {
                        weak->updateQwertyVisualizer();
                    }
                    return;
                }
                // Native move/size modal loop: no WM_KEYDOWN/WM_KEYUP arrives,
                // so reconcile both directions from live OS key state.
                if (weak->keyboardMidiMapper.pollPhysicalKeys(weak->audioEngine.getKeyboardState())) {
                    weak->updateQwertyVisualizer();
                    if (weak->customKeyboardRef != nullptr) {
                        weak->customKeyboardRef->notifyNoteActivity();
                    }
                    weak->notifyMidiActivity();
                    weak->suppressTextInputMethods();
                }
            });
    }
}

void MainComponent::initialiseFromPreset() {
    if (presetFlowSupport != nullptr) {
        presetFlowSupport->restorePresetForStartup();
    }
}

void MainComponent::reconfigureChannelMapper(bool publishAudio) {
    midiChannelMapper = std::make_unique<devpiano::midi::MidiChannelMapper>(
        appSettings.channelMatrix, appSettings.midiTranspose, appSettings.keySignature);
    keyboardMidiMapper.setChannelMapper(midiChannelMapper.get());

    std::uint16_t mask = 0;
    for (std::size_t i = 0; i < 16; ++i) {
        if (appSettings.channelMatrix.channels[i].followKey) {
            mask |= static_cast<std::uint16_t>(1U << i);
        }
    }
    if (publishAudio) {
        audioEngine.setInputTranspose(appSettings.midiTranspose, appSettings.keySignature, mask);
    }
    updateStatusBar();
    updateQwertyVisualizer();
}

void MainComponent::handlePresetShortcut(int index) {
    if (presetFlowSupport != nullptr) {
        presetFlowSupport->applyPresetByIndex(index);
    }
}
void MainComponent::initialiseThemeAndBootstrap() {
    // 1. 加载设计 token（单一配色真相源）— 必须在构造 LookAndFeel 之前
    devpiano::ui::jive::StyleBootstrap::bootstrapDesignTokens(lastTokensModTime);

    lookAndFeel = std::make_unique<DevPianoLookAndFeel>();
    setLookAndFeel(lookAndFeel.get());
    // Native dialogs (FileChooser for VST3 browsing and popup menus) use the
    // *global* default LookAndFeel, not the component one. Install our dark
    // theme globally so every native window matches the main UI instead of
    // JUCE's light default.
    juce::LookAndFeel::setDefaultLookAndFeel(lookAndFeel.get());
    setWantsKeyboardFocus(true);

    // 2. 加载全局样式表规则并注册自定义组件工厂
    devpiano::ui::jive::StyleBootstrap::bootstrapStyleCatalog(lastStylesModTime);

    viewHost.registerKeyboardComponents(audioEngine.getKeyboardState());
}

void MainComponent::wireHeaderPanel() {
    if (auto* btn = viewHost.find<juce::Button>("settings-btn")) {
        btn->onClick = [this] { showSettingsDialog(); };
    }
}

void MainComponent::wirePluginPanel() {
    const auto wireButton = [this](const char* id, const std::function<void()>& action) {
        if (auto* btn = viewHost.find<juce::Button>(id)) {
            btn->onClick = action;
        }
    };
    wireButton("load-btn", [this] {
        latencyFaultReprepareTriggered = false;
        pluginOperationController->loadSelectedPlugin();
    });
    wireButton("unload-btn", [this] {
        latencyFaultReprepareTriggered = false;
        pluginOperationController->unloadCurrentPlugin();
    });
    wireButton("editor-btn", [this] { pluginOperationController->togglePluginEditor(); });
    wireButton("toggle-btn", [this] { setPluginPanelExpanded(!appSettings.pluginPanelExpanded); });
    wireButton("scan-btn", [this] { pluginOperationController->scanPlugins(); });
    wireButton("browse-btn", [this] { showPluginBrowseDialog(); });

    if (auto* combo = viewHost.find<juce::ComboBox>("plugin-selector")) {
        combo->setTextWhenNothingSelected(TRANS("Select a scanned plugin..."));
        combo->setWantsKeyboardFocus(false);
        combo->onChange = [this, combo] {
            if (isUpdatingPluginSelector) {
                return;
            }
            if (combo->getSelectedItemIndex() >= 0) {
                latencyFaultReprepareTriggered = false;
                pluginOperationController->loadSelectedPlugin();
            }
        };
    }
    if (auto* combo = viewHost.find<juce::ComboBox>("plugin-filter-combo")) {
        combo->clear(juce::dontSendNotification);
        combo->addItem(TRANS("All"), 1);
        combo->addItem(TRANS("Instruments Only"), 2);
        combo->addItem(TRANS("Effects Only"), 3);
        combo->setSelectedId(1, juce::dontSendNotification);
        combo->setWantsKeyboardFocus(false);
        combo->onChange = [this] {
            if (!isUpdatingPluginSelector) {
                refreshPluginUiState();
            }
        };
    }
    if (auto* editor = viewHost.find<juce::TextEditor>("plugin-path-editor")) {
        editor->onReturnKey = [this] { pluginOperationController->scanPlugins(); };
    }
}

void MainComponent::wireControlsPanel() {
    const auto wireButton = [this](const char* id, const std::function<void()>& action) {
        if (auto* btn = viewHost.find<juce::Button>(id)) {
            btn->onClick = action;
        }
    };
    const auto wireKnob
        = [this](const char* id, double min, double max, double interval,
                 const std::function<juce::String(double)>& formatter, const std::function<void()>& onChanged) {
              if (auto* slider = viewHost.find<juce::Slider>(id)) {
                  slider->setRange(min, max, interval);
                  slider->textFromValueFunction = formatter;
                  slider->onValueChange = [onChanged] { onChanged(); };
              }
          };

    auto* adsrCurve = viewHost.find<AdsrCurveComponent>("adsr-curve");

    timelineBarRef = viewHost.find<TimelineBar>("timeline-bar");
    if (timelineBarRef != nullptr) {
        timelineBarRef->onSeek
            = [this](std::int64_t sample) { recordingSessionController->seekPlaybackToSample(sample); };
        timelineBarRef->onSetStart = [this] { recordingSessionController->setPlaybackLoopStart(); };
        timelineBarRef->onSetEnd = [this] { recordingSessionController->setPlaybackLoopEnd(); };
        timelineBarRef->onClearLoop = [this] { recordingSessionController->clearPlaybackLoop(); };
    }

    wireKnob(
        "volume-knob", 0.0, 1.0, 0.01, [](double v) { return juce::String(v, 2); },
        [this] { handlePerformanceUiChanged(); });

    const auto wireAdsrKnob = [this, adsrCurve, &wireKnob](const char* id, double min, double max, double interval,
                                                           const std::function<juce::String(double)>& formatter) {
        wireKnob(id, min, max, interval, formatter, [this, adsrCurve] {
            if (adsrCurve != nullptr) {
                adsrCurve->setParameters(getAttack(), getDecay(), getSustain(), getRelease());
            }
            handlePerformanceUiChanged();
        });
    };
    wireAdsrKnob("attack-knob", 0.001, 2.0, 0.001, [](double v) { return juce::String(v, 3) + " s"; });
    wireAdsrKnob("decay-knob", 0.001, 2.0, 0.001, [](double v) { return juce::String(v, 3) + " s"; });
    wireAdsrKnob("sustain-knob", 0.0, 1.0, 0.01,
                 [](double v) { return juce::String(static_cast<int>(std::lround(v * 100.0))) + "%"; });
    wireAdsrKnob("release-knob", 0.001, 3.0, 0.001, [](double v) { return juce::String(v, 3) + " s"; });

    // ── piano tone row (Phase 12-3) ──
    const auto wirePianoKnob = [&wireKnob, this](devpiano::audio::PianoAcousticId id) {
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
        const auto controlId = juce::String(descriptor.mainUiControlId.data(), descriptor.mainUiControlId.size());
        // 旋钮读取模型域值；文本按描述符的 display 比例格式化并允许反向解析。
        const auto formatter = [&descriptor](double v) {
            return juce::String(
                       static_cast<int>(std::lround(devpiano::audio::pianoAcousticDisplayValue(descriptor, v))))
                + "%";
        };
        wireKnob(controlId.toRawUTF8(), descriptor.minValue, descriptor.maxValue, descriptor.uiStep, formatter,
                 [this] { handlePerformanceUiChanged(); });
        if (auto* slider = viewHost.find<juce::Slider>(controlId)) {
            slider->valueFromTextFunction = [&descriptor](const juce::String& text) {
                return devpiano::audio::pianoAcousticModelValue(descriptor, text.getDoubleValue());
            };
        }
    };
    wirePianoKnob(devpiano::audio::PianoAcousticId::brightness);
    wirePianoKnob(devpiano::audio::PianoAcousticId::hammerHardness);
    wirePianoKnob(devpiano::audio::PianoAcousticId::resonance);

    wireKnob(
        "speed-knob", 0.5, 2.0, 0.25,
        [](double v) {
            auto text = juce::String(v, 2);
            if (text.endsWith("0")) {
                text = text.dropLastCharacters(1);
            }
            return text + "x";
        },
        [this] { recordingSessionController->handlePlaybackSpeedChange(getControlsPlaybackSpeed()); });

    wireButton("record-btn", [this] { recordingSessionController->handleRecordClicked(); });
    wireButton("play-btn", [this] { recordingSessionController->handlePlayClicked(); });
    wireButton("stop-btn", [this] { recordingSessionController->handleStopClicked(); });
    wireButton("back-btn", [this] { recordingSessionController->handleBackToStartClicked(); });

    // Latched (toggle-on) accent colours: red while recording, green while playing.
    const auto& tokens = devpiano::jive::DesignTokens::get();
    if (auto* btn = viewHost.find<juce::Button>("record-btn")) {
        btn->setColour(juce::TextButton::buttonOnColourId, tokens.recordActive());
    }
    if (auto* btn = viewHost.find<juce::Button>("play-btn")) {
        btn->setColour(juce::TextButton::buttonOnColourId, tokens.playActive());
    }

    wireButton("export-midi-btn", [this] { recordingSessionController->handleExportMidiClicked(); });
    wireButton("export-wav-btn", [this] { recordingSessionController->handleExportWavClicked(); });
    wireButton("import-midi-btn", [this] { recordingSessionController->handleImportMidiClicked(); });
    wireButton("save-perf-btn", [this] { recordingSessionController->handleSavePerformanceClicked(); });
    wireButton("open-perf-btn", [this] { recordingSessionController->handleOpenPerformanceClicked(); });
    wireButton("song-info-btn", [this] { recordingSessionController->handleSongInfoClicked(); });
    wireButton("recent-btn", [this] { showRecentFilesMenu(); });
    wireButton("save-preset-btn", [this] { presetFlowSupport->handleSaveAsNewPreset(); });
    wireButton("rename-preset-btn", [this] { presetFlowSupport->handleRenamePreset(); });
    wireButton("delete-preset-btn", [this] { presetFlowSupport->handleDeletePreset(); });

    if (auto* combo = viewHost.find<juce::ComboBox>("preset-combo")) {
        combo->setTextWhenNothingSelected(TRANS("Default"));
        combo->setWantsKeyboardFocus(false);
        combo->onChange = [this, combo] {
            if (isUpdatingPresets) {
                return;
            }
            const auto selectedId = combo->getSelectedId();
            if (selectedId <= 0 || !juce::isPositiveAndBelow(selectedId - 1, availablePresetIds.size())) {
                return;
            }
            presetFlowSupport->applyPresetById(availablePresetIds[selectedId - 1]);
            updateControlsPresetActionButtons();
        };
    }

    wireButton("metronome-toggle-btn", [this] {
        const bool newState = !audioEngine.isMetronomeEnabled();
        audioEngine.setMetronomeEnabled(newState);
        appSettings.metronomeEnabled = newState;
        updateMetronomeUi();
        updateStatusBar();
        saveSettingsSoon();
    });
    wireButton("metronome-bpm-btn", [this] { showMetronomeTempoMenu(); });
    wireButton("metronome-tap-btn", [this] { handleMetronomeTap(); });
    updateMetronomeUi();
    setRecordingControlsState({});
}

void MainComponent::wireKeyboardInteraction() {
    auto& customKeyboard = getCustomKeyboard();
    customKeyboard.onPhysicalNoteOn = [this](int physicalKeyCode, int midiNote, int sourceChannel, float velocity) {
        auto identity = keyboardMidiMapper.triggerMouseKeyDown(physicalKeyCode, midiNote, sourceChannel, velocity,
                                                               audioEngine.getKeyboardState());
        notifyMidiActivity();
        suppressTextInputMethods();
        return identity;
    };
    customKeyboard.onPhysicalNoteOff = [this](const devpiano::core::MidiNoteIdentity& identity, int physicalKeyCode) {
        keyboardMidiMapper.releaseMouseKeyUp(identity, physicalKeyCode, audioEngine.getKeyboardState());
    };
    customKeyboard.onNoteOn = [this](int midiNote, int sourceChannel, float velocity) {
        auto identity = keyboardMidiMapper.triggerMouseKeyDown(0, midiNote, sourceChannel, velocity,
                                                               audioEngine.getKeyboardState());
        notifyMidiActivity();
        suppressTextInputMethods();
        return identity;
    };
    customKeyboard.onNoteOff = [this](const devpiano::core::MidiNoteIdentity& identity) {
        keyboardMidiMapper.releaseMouseKeyUp(identity, 0, audioEngine.getKeyboardState());
    };
    customKeyboard.onBindingEditRequested
        = [this](int midiNote, int physicalKeyCode) { handleKeyBindingEditRequest(midiNote, physicalKeyCode); };
}
void MainComponent::initialiseUi() {
    initialiseThemeAndBootstrap();

    auto rootTree = devpiano::ui::jive::makeRootLayout();
    if (viewHost.loadLayout(rootTree, true)) {
        addAndMakeVisible(viewHost.getRootComponent());

        wireHeaderPanel();
        wirePluginPanel();
        wireControlsPanel();

        if (auto* viewport = viewHost.find<KeyboardViewport>("custom-keyboard")) {
            customKeyboardRef = &viewport->getCustomKeyboard();
        }
        if (auto* qv = viewHost.find<devpiano::ui::QwertyComponent>("qwerty-visualizer")) {
            qwertyComponentRef = qv;
            qv->onPhysicalNoteOn = [this](int physicalKeyCode, int midiNote, int midiChannel, float velocity) {
                auto identity = keyboardMidiMapper.triggerMouseKeyDown(physicalKeyCode, midiNote, midiChannel, velocity,
                                                                       audioEngine.getKeyboardState());
                notifyMidiActivity();
                suppressTextInputMethods();
                return identity;
            };
            qv->onPhysicalNoteOff = [this](const devpiano::core::MidiNoteIdentity& identity, int physicalKeyCode) {
                keyboardMidiMapper.releaseMouseKeyUp(identity, physicalKeyCode, audioEngine.getKeyboardState());
                notifyMidiActivity();
            };
            qv->onNoteOn = [this](int midiNote, int midiChannel, float velocity) {
                auto identity = keyboardMidiMapper.triggerMouseKeyDown(0, midiNote, midiChannel, velocity,
                                                                       audioEngine.getKeyboardState());
                notifyMidiActivity();
                suppressTextInputMethods();
                return identity;
            };
            qv->onNoteOff = [this](const devpiano::core::MidiNoteIdentity& identity) {
                keyboardMidiMapper.releaseMouseKeyUp(identity, 0, audioEngine.getKeyboardState());
                notifyMidiActivity();
            };
            qv->onBindingEditRequested
                = [this](int midiNote, int physicalKeyCode) { handleKeyBindingEditRequest(midiNote, physicalKeyCode); };
        }
        if (auto* btn = viewHost.find<juce::Button>("qwerty-toggle-btn")) {
            btn->onClick = [this] { setQwertyVisualizerExpanded(!appSettings.qwertyVisualizerExpanded, true); };
        }
        if (auto* btn = viewHost.find<juce::Button>("qwerty-group-btn")) {
            btn->onClick = [this] {
                keyboardMidiMapper.switchToNextGroup();
                updateQwertyVisualizer();
            };
        }
    }

    const auto pluginRecovery = getPluginRecoverySettingsWithFallback();
    setPluginPathText(makeSafeUiText(pluginRecovery.pluginSearchPath));
    setPluginPanelExpanded(appSettings.pluginPanelExpanded);
    setQwertyVisualizerExpanded(appSettings.qwertyVisualizerExpanded);
    updateQwertyVisualizer();
    viewHost.relayoutContainer("main-area");
    recordingSessionController->onFileOpened = [this](const juce::File& file) {
        recentFiles.addFile(file);
        saveRecentFiles();
    };
    recentFiles.restoreFromString(appSettings.recentFilesSerialized);

    setControlsPlaybackSpeed(1.0);
    recordingEngine.setPlaybackSpeedMultiplier(1.0);

    wireKeyboardInteraction();
    setBounds(getInitialMainContentBounds());
}
void MainComponent::handleKeyBindingEditRequest(int midiNote, int physicalKeyCode) {
    const auto& layout = keyboardMidiMapper.getLayout();
    auto noteName = devpiano::ui::getNoteDisplayName(midiNote, devpiano::ui::NoteDisplayMode::noteName);

    std::optional<devpiano::core::KeyBinding> existingBinding;
    if (physicalKeyCode != 0) {
        if (const auto* b = layout.findByKeyCode(physicalKeyCode)) {
            existingBinding = *b;
        }
    }
    if (!existingBinding.has_value()) {
        for (const auto& binding : layout.bindings) {
            if (binding.action.type == devpiano::core::KeyActionType::note && binding.action.midiNote == midiNote) {
                existingBinding = binding;
                break;
            }
        }
    }

    auto currentLabel = appSettings.keyboardDisplay.customKeyLabels[static_cast<std::size_t>(midiNote)];
    auto currentColour = appSettings.keyboardDisplay.customKeyColours[static_cast<std::size_t>(midiNote)];

    KeyBindingDialogParams params;
    params.midiNote = midiNote;
    params.physicalKeyCode = physicalKeyCode;
    params.noteName = noteName;
    params.existingBinding = existingBinding;
    params.currentCustomLabel = currentLabel;
    params.currentCustomColour = currentColour;
    params.onComplete = [this, midiNote, physicalKeyCode](const KeyBindingEditResult& result) {
        applyKeyBindingEditResult(midiNote, physicalKeyCode, result);
    };
    params.parent = this;

    KeyBindingEditDialog::launch(params);
}

void MainComponent::applyKeyBindingEditResult(int midiNote, int physicalKeyCode, const KeyBindingEditResult& result) {
    if (result.labelChanged) {
        appSettings.keyboardDisplay.customKeyLabels[static_cast<std::size_t>(midiNote)] = result.customLabel;
    }
    if (result.colourChanged) {
        appSettings.keyboardDisplay.customKeyColours[static_cast<std::size_t>(midiNote)] = result.customColour;
    }

    if (result.binding.has_value()) {
        auto updatedLayout = keyboardMidiMapper.getLayout();

        if (result.binding->keyCode < 0) {
            std::erase_if(updatedLayout.bindings,
                          [physicalKeyCode, note = result.binding->action.midiNote](const auto& b) {
                              if (physicalKeyCode != 0) {
                                  return b.keyCode == physicalKeyCode;
                              }
                              return b.action.type == devpiano::core::KeyActionType::note && b.action.midiNote == note;
                          });
        } else {
            bool found = false;
            for (auto& b : updatedLayout.bindings) {
                if (b.keyCode == result.binding->keyCode) {
                    b = *result.binding;
                    found = true;
                    break;
                }
            }
            if (!found && physicalKeyCode != 0) {
                for (auto& b : updatedLayout.bindings) {
                    if (b.keyCode == physicalKeyCode) {
                        b = *result.binding;
                        found = true;
                        break;
                    }
                }
            }
            if (!found) {
                updatedLayout.bindings.push_back(*result.binding);
            }
        }

        keyboardMidiMapper.setLayout(updatedLayout);
        updateQwertyVisualizer();
    }

    syncUiFromSettings();
    saveSettingsSoon();

    if (presetFlowSupport != nullptr) {
        presetFlowSupport->autoSaveCurrentPreset();
    }
}

juce::Rectangle<int> MainComponent::getMainContentResizeLimits() {
    const auto& tokens = devpiano::jive::DesignTokens::get();
    return { tokens.windowMinWidth(), tokens.windowMinHeight(), tokens.windowMaxWidth(), tokens.windowMaxHeight() };
}

juce::Rectangle<int> MainComponent::getInitialMainContentBounds() const {
    const auto limits = getMainContentResizeLimits();
    const auto savedWidth = appSettings.mainWindowWidth;
    const auto savedHeight = appSettings.mainWindowHeight;

    const auto width
        = juce::jlimit(limits.getX(), limits.getWidth(),
                       savedWidth > 0 ? savedWidth : devpiano::jive::DesignTokens::get().windowDefaultWidth());
    const auto minH = appSettings.qwertyVisualizerExpanded
        ? limits.getY()
        : juce::jmax(0, limits.getY() - devpiano::ui::jive::kQwertyCardHeightDelta);
    const auto height
        = juce::jlimit(minH, limits.getHeight(),
                       savedHeight > 0 ? savedHeight : devpiano::jive::DesignTokens::get().windowDefaultHeight());
    return { 0, 0, width, height };
}

void MainComponent::persistMainContentSize(int width, int height) {
    const auto limits = getMainContentResizeLimits();
    const auto minH = appSettings.qwertyVisualizerExpanded
        ? limits.getY()
        : juce::jmax(0, limits.getY() - devpiano::ui::jive::kQwertyCardHeightDelta);
    const auto clampedWidth = juce::jlimit(limits.getX(), limits.getWidth(), width);
    const auto clampedHeight = juce::jlimit(minH, limits.getHeight(), height);
    if (appSettings.mainWindowWidth == clampedWidth && appSettings.mainWindowHeight == clampedHeight) {
        return;
    }

    appSettings.mainWindowWidth = clampedWidth;
    appSettings.mainWindowHeight = clampedHeight;
    settingsStore.scheduleWindowSizeSave(clampedWidth, clampedHeight);
}

void MainComponent::prepareToPlay(int samplesPerBlockExpected, double sampleRate) {
    audioEngine.prepareToPlay(samplesPerBlockExpected, sampleRate);
    appSettings.applyAudioSettingsView({ .sampleRate = sampleRate,
                                         .bufferSize = samplesPerBlockExpected,
                                         .pianoVoiceCount = appSettings.pianoVoiceCount });
}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) {
    audioEngine.getNextAudioBlock(bufferToFill);
}

void MainComponent::releaseResources() {
    audioEngine.releaseResources();
}
// Thread contract (THR-003):
// MidiKeyboardState::Listener callbacks are delivered synchronously on the
// thread that generated the key/MIDI event. In devpiano, noteOn/noteOff are
// dispatched from computer keyboard handlers on the message thread.
// notifyMidiActivity triggers a JIVE tree property update (UI mutation), so
// callers must ensure this runs on the message thread.
void MainComponent::handleNoteOn(juce::MidiKeyboardState*, int, int, float velocity) {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (velocity > 0.0f) {
        notifyMidiActivity();
    }
}
void MainComponent::handleNoteOff(juce::MidiKeyboardState*, int, int, float) {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
}

void MainComponent::timerCallback() {
    audioEngine.dispatchPendingDisplayEvents();
    recordingSessionController->checkPlaybackEnded();
    if (timelineBarRef != nullptr) {
        const auto timeline = recordingSessionController->getPlaybackTimelineSnapshot();
        timelineBarRef->setTimeline(timeline.positionSamples, timeline.lengthSamples, timeline.sampleRate,
                                    timeline.loopRange);
        timelineBarRef->setEnabled(timeline.enabled);
    }

    // Metronome beat sequence pulse observation (Phase 35-A)
    const auto currentBeatSeq = audioEngine.getMetronomeBeatSequence();
    if (currentBeatSeq != lastObservedBeatSequence) {
        lastObservedBeatSequence = currentBeatSeq;
        if (audioEngine.isMetronomeEnabled()) {
            metronomePulseBrightness = 1.0f;
            updateStatusBar();
        }
    } else if (metronomePulseBrightness > 0.05f) {
        metronomePulseBrightness *= 0.75f;
        if (metronomePulseBrightness <= 0.05f) {
            metronomePulseBrightness = 0.0f;
            updateStatusBar();
        }
    }

    // Decay status bar MIDI activity dot
    if (auto* dot = getStatusBarMidiDot()) {
        dot->decayFrame();
    }

    // Step status toast timer
    if (statusToastTicksRemaining > 0) {
        if (--statusToastTicksRemaining == 0) {
            statusToastText.clear();
            updateStatusBar();
        }
    }

    // Throttle status bar refresh (~2Hz, every 15 ticks at 30Hz)
    if (++statusBarThrottleCounter >= 15) {
        statusBarThrottleCounter = 0;
        updateStatusBar();
    }

    // Diagnostics read parent counters (consumeRealtimeOverflowCount and old consumePluginBufferResizeCount now
    // geometry rejects), log only message thread.
    if (const auto overflowCount = audioEngine.consumeRealtimeOverflowCount(); overflowCount > 0) {
        DP_LOG_WARN("AudioEngine: realtime queue overflow " + juce::String(overflowCount) + " event(s) dropped");
    }
    if (const auto resizeCount = audioEngine.consumePluginBufferResizeCount(); resizeCount > 0) {
        DP_LOG_WARN("AudioEngine: pluginBuffer geometry fault rejected " + juce::String(resizeCount)
                    + " time(s) in audio callback");
    }
    if (audioEngine.consumeLatencyFaultPending()) {
        DP_LOG_ERROR("AudioEngine: plugin reported dynamic latency exceeding preallocated delay line capacity");
        showStatusMessage(TRANS("Plugin latency exceeds supported delay capacity"), 4000);
        if (!latencyFaultReprepareTriggered) {
            latencyFaultReprepareTriggered = true;
            prepareForAudioDeviceRebuild();
            finishAudioDeviceRebuild();
        }
    }
    // Drain preset-change notifications from playback (independent of active playing; final block consumed)
    {
        auto changes = recordingEngine.drainPendingPresetChanges();
        for (const auto& change : changes) {
            if (change.snapshot != nullptr) {
                if (presetFlowSupport != nullptr) {
                    presetFlowSupport->applyRecordedPresetUi(*change.snapshot);
                }
            } else if (const auto* snapshot = recordingEngine.getPlaybackPreset(change.presetId)) {
                if (presetFlowSupport != nullptr) {
                    presetFlowSupport->applyRecordedPresetUi(*snapshot);
                }
            }
        }
    }

    // Aggressively reclaim keyboard focus from child components that don't
    // consume text input. This ensures piano keys always work immediately
    // after slider/button/combobox interaction without requiring every
    // child component to explicitly release focus.
    if (auto* f = juce::Component::getCurrentlyFocusedComponent()) {
        if (f != this && isParentOf(f) && dynamic_cast<const juce::TextEditor*>(f) == nullptr
            && !(dynamic_cast<const juce::Label*>(f) && static_cast<const juce::Label*>(f)->isBeingEdited())) {
            grabKeyboardFocus();
        }
    }

#if DEBUG
    // Check file modification time every ~1 second (30 ticks at 30Hz) in debug builds
    if (++hotReloadCheckCounter >= 30) {
        const auto tokensFile
            = devpiano::ui::jive::StyleBootstrap::resolveSourceFile("source/UI/jive/design_tokens.json");
        const auto styleFile
            = devpiano::ui::jive::StyleBootstrap::resolveSourceFile("source/UI/jive/style_sheets.json");
        const bool tokensChanged
            = tokensFile.existsAsFile() && tokensFile.getLastModificationTime() > lastTokensModTime;
        const bool stylesChanged = styleFile.existsAsFile() && styleFile.getLastModificationTime() > lastStylesModTime;
        if (tokensChanged || stylesChanged) {
            reloadStylesAndTokens();
        }
    }
#endif
}

void MainComponent::paint(juce::Graphics& g) {
    // The JIVE root (#window) covers the entire component with an opaque background.
    // Fill with DesignTokens::mainBg() as a clean fallback before the JIVE tree renders.
    g.fillAll(devpiano::jive::DesignTokens::get().mainBg());
}

void MainComponent::resized() {
    // The entire layout is a single JIVE FlexBox tree; resizing the root
    // component propagates to every panel.
    if (viewHost.isValid()) {
        viewHost.setBounds(getLocalBounds());
        // Layout just recomputed the status label's width — re-truncate the
        // status text to it (TextComponents never clip their text).
        refreshPluginStatusEllipsis();
    }
}

void MainComponent::paintOverChildren(juce::Graphics& g) {
    if (dropActive) {
        g.setColour(juce::Colour(0x40aaddff));
        g.drawRect(getLocalBounds(), 3);
    }
}

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    return std::ranges::any_of(files, [](const auto& f) {
        const auto file = juce::File(f);
        const auto ext = file.getFileExtension().toLowerCase();
        return ext == ".devpiano" || ext == ".mid" || ext == ".midi" || ext == ".vst3"
            || file.getFileName().endsWithIgnoreCase(".devpiano.preset") || ext == ".preset";
    });
}

void MainComponent::fileDragEnter(const juce::StringArray&, int, int) {
    dropActive = true;
    repaint();
}

void MainComponent::fileDragExit(const juce::StringArray&) {
    dropActive = false;
    repaint();
}

void MainComponent::dispatchDroppedFile(const juce::File& file) {
    const auto ext = file.getFileExtension().toLowerCase();

    if (ext == ".devpiano") {
        if (recordingSessionController != nullptr) {
            recordingSessionController->handleOpenPerformanceFile(file);
        }
        return;
    }
    if (ext == ".mid" || ext == ".midi") {
        if (recordingSessionController != nullptr) {
            recordingSessionController->handleImportMidiFile(file);
        }
        return;
    }
    if (file.getFileName().endsWithIgnoreCase(".devpiano.preset") || ext == ".preset") {
        if (presetFlowSupport != nullptr) {
            presetFlowSupport->handleImportPresetFile(file);
        }
        return;
    }
    if (ext == ".vst3") {
        if (pluginOperationController != nullptr) {
            latencyFaultReprepareTriggered = false;
            pluginOperationController->handleImportVst3File(file);
        }
    }
}

void MainComponent::filesDropped(const juce::StringArray& files, int, int) {
    dropActive = false;
    repaint();

    for (const auto& f : files) {
        dispatchDroppedFile(juce::File(f));
    }
}

void MainComponent::visibilityChanged() {
    if (isShowing()) {
        suppressTextInputMethods();
        restoreKeyboardFocus();
    }
}

bool MainComponent::keyPressed(const juce::KeyPress& key) {
    // Ctrl+R (or Cmd+R) hot reload styles & design tokens
    if (key.getModifiers().isCtrlDown() && (key.getKeyCode() == 'r' || key.getKeyCode() == 'R')) {
        reloadStylesAndTokens();
        return true;
    }
    // Ctrl+M toggle metronome (Phase 35-A)
    if (key.getModifiers().isCtrlDown() && (key.getKeyCode() == 'm' || key.getKeyCode() == 'M')) {
        const bool newState = !audioEngine.isMetronomeEnabled();
        audioEngine.setMetronomeEnabled(newState);
        appSettings.metronomeEnabled = newState;
        updateMetronomeUi();
        updateStatusBar();
        saveSettingsSoon();
        return true;
    }

    if (isKeyboardInputSuppressed()) {
        return false;
    }

    // F1-F12 preset shortcuts (no modifiers)
    if (!key.getModifiers().isAnyModifierKeyDown()) {
        for (int i = 0; i < 12; ++i) {
            if (key == juce::KeyPress(static_cast<int>(juce::KeyPress::F1Key) + i)) {
                handlePresetShortcut(i);
                return true;
            }
        }
    }

    const auto handled = keyboardMidiMapper.handleKeyPressed(key, audioEngine.getKeyboardState());

    if (handled) {
        getCustomKeyboard().notifyNoteActivity();
        updateQwertyVisualizer();
        notifyMidiActivity();
        suppressTextInputMethods();
    }
    return handled;
}

void MainComponent::reloadStylesAndTokens() {
    bool tokensLoaded = false;
    bool stylesLoaded = false;

    // 1. Reload design tokens
    const auto tokensFile = devpiano::ui::jive::StyleBootstrap::resolveSourceFile("source/UI/jive/design_tokens.json");
    if (tokensFile.existsAsFile()) {
        lastTokensModTime = tokensFile.getLastModificationTime();
        if (auto stream = tokensFile.createInputStream()) {
            auto json = juce::JSON::parse(*stream);
            if (!json.isVoid()) {
                devpiano::jive::DesignTokens::get().loadFromJSON(json);
                tokensLoaded = true;
            } else {
                DP_LOG_ERROR("[Style] design_tokens.json failed to parse: " + tokensFile.getFullPathName());
            }
        }
    }

    // 2. Refresh LookAndFeel
    if (lookAndFeel != nullptr) {
        lookAndFeel->refreshColours();
        sendLookAndFeelChange();
    }

    // 3. Reload StyleCatalog & apply to live JIVE tree
    const auto styleFile = devpiano::ui::jive::StyleBootstrap::resolveSourceFile("source/UI/jive/style_sheets.json");
    if (styleFile.existsAsFile()) {
        lastStylesModTime = styleFile.getLastModificationTime();
        if (auto stream = styleFile.createInputStream()) {
            auto json = juce::JSON::parse(*stream);
            if (!json.isVoid()) {
                devpiano::ui::jive::StyleCatalog::get().loadFromJSON(json);
                stylesLoaded = true;
            } else {
                DP_LOG_ERROR("[Style] style_sheets.json failed to parse: " + styleFile.getFullPathName());
            }
        }
    }

    if (viewHost.isValid()) {
        viewHost.refreshStyles();
        // Update settings button icon colours with newly loaded tokens
        if (auto* btn = viewHost.find<juce::DrawableButton>("settings-btn")) {
            btn->setImages(
                devpiano::ui::jive::VectorIconFactory::createGearIcon(
                    devpiano::jive::DesignTokens::get().textSecondary())
                    .get(),
                devpiano::ui::jive::VectorIconFactory::createGearIcon(devpiano::jive::DesignTokens::get().primary())
                    .get(),
                nullptr);
        }
    }

    repaint();

    DP_LOG_INFO("MainComponent: Hot reload completed (tokens: " + juce::String(tokensLoaded ? "ok" : "failed") + " ["
                + tokensFile.getFullPathName() + "], styles: " + juce::String(stylesLoaded ? "ok" : "failed") + " ["
                + styleFile.getFullPathName() + "])");
}

bool MainComponent::keyStateChanged(bool isKeyDown) {
    juce::ignoreUnused(isKeyDown);

    if (isKeyboardInputSuppressed()) {
        return false;
    }

    const auto handled = keyboardMidiMapper.handleKeyStateChanged(audioEngine.getKeyboardState());

    updateQwertyVisualizer();

    if (handled) {
        getCustomKeyboard().notifyNoteActivity();
        notifyMidiActivity();
        suppressTextInputMethods();
    }
    return handled;
}

void MainComponent::modifierKeysChanged(const juce::ModifierKeys& modifiers) {
    if (isKeyboardInputSuppressed()) {
        return;
    }

    const auto handled = keyboardMidiMapper.handleModifierKeysChanged(modifiers, audioEngine.getKeyboardState());

    updateQwertyVisualizer();

    if (handled) {
        getCustomKeyboard().notifyNoteActivity();
        notifyMidiActivity();
        suppressTextInputMethods();
    }
}

bool MainComponent::isKeyboardInputSuppressed() const noexcept {
    // Only suppress keyboard input when focus is on an actively-edited
    // text component. Sliders, buttons, comboboxes and other child
    // components that don't consume text keys should not block piano input.
    if (auto* focused = juce::Component::getCurrentlyFocusedComponent()) {
        if (focused == this || !isParentOf(focused)) {
            return false;
        }
        if (dynamic_cast<const juce::TextEditor*>(focused) != nullptr) {
            return true;
        }
        if (const auto* label = dynamic_cast<const juce::Label*>(focused)) {
            return label->isBeingEdited();
        }
        return false;
    }
    return false;
}

bool MainComponent::shouldTakeKeyboardFocus() const noexcept {
    if (auto* mcm = juce::ModalComponentManager::getInstanceWithoutCreating();
        mcm != nullptr && mcm->getNumModalComponents() > 0) {
        return false;
    }

    if (isSettingsWindowOpen()) {
        return false;
    }

    if (pluginOperationController != nullptr && pluginOperationController->hasEditorWindowOpen()) {
        return false;
    }

    return true;
}

void MainComponent::focusGained(juce::Component::FocusChangeType cause) {
    juce::AudioAppComponent::focusGained(cause);

    if (!shouldTakeKeyboardFocus()) {
        return;
    }

    // Windows may have already given us focus via WM_SETFOCUS before grabKeyboardFocus ran,
    // causing takeKeyboardFocus's early-return check to fire. Call grabKeyboardFocus() to
    // synchronize the global state. The early-return in takeKeyboardFocus will safely fire
    // (because currentlyFocusedComponent will already be set after the first call).
    if (juce::Component::getCurrentlyFocusedComponent() != this) {
        grabKeyboardFocus();
    }
}

void MainComponent::reconcileHeldPerformanceInput() {
    // 内部窗口关闭时缓存修饰键可能仍停留在旧状态；使用 OS 实时修饰键，
    // 并禁止补发 note-on，只对账已松开的键与踏板。
    keyboardMidiMapper.reconcileReleasedKeys(juce::ComponentPeer::getCurrentModifiersRealtime(),
                                             audioEngine.getKeyboardState());
    updateQwertyVisualizer();
}

void MainComponent::handleWindowFocusLost() {
    // 失焦不等于要打断演奏，分两种情况处理（行为矩阵详见
    // docs/reference/features/keyboard-mapping.md）：
    // 1. 焦点转移到本进程其他顶层窗口（插件编辑器、设置窗口）——应用内部
    //    切换，键盘演奏与 MIDI 回放都继续，不做任何处理；
    // 2. 焦点真正离开应用（Alt+Tab 到其他程序）——只释放交互演奏音
    //    （电脑键盘 heldKeys + 虚拟键盘鼠标按住的音符）防悬挂。MIDI 回放
    //    由纯时间线驱动（RecordingEngine），不能调用 requestAllNotesOff：
    //    全引擎静音会杀掉回放中正在发声的音符，且回放引擎不会重新发
    //    noteOn，声音会断到时间线上的下一个音符。
    // 判定延迟到消息循环：X11 焦点切换时 FocusOut 先于 FocusIn 到达，
    // 必须等新窗口的激活状态更新后才能可靠区分内部/外部切换。
    juce::MessageManager::callAsync([weak = juce::Component::SafePointer<MainComponent>(this)] {
        if (weak == nullptr) {
            return;
        }
        // 若主窗口自身仍然激活，属于主窗口内部组件交互，不释放演奏音
        if (auto* top = weak->getTopLevelComponent()) {
            if (auto* tlw = dynamic_cast<juce::TopLevelWindow*>(top); tlw != nullptr && tlw->isActiveWindow()) {
                return;
            }
        }
        for (auto index = 0; index < juce::TopLevelWindow::getNumTopLevelWindows(); ++index) {
            auto* window = juce::TopLevelWindow::getTopLevelWindow(index);
            if (window != weak->getTopLevelComponent() && window->isVisible() && window->isActiveWindow()) {
                // 应用内部窗口切换：不打断任何演奏，但需要对账 heldKeys——
                // 焦点在内部窗口（插件编辑器/设置窗口）期间松开的键收不到
                // key-up 事件（按键事件只发给聚焦组件链），滞留条目会悬挂音。
                // reconcileReleasedKeys 以 OS 实时按键状态（isKeyCurrentlyDown）
                // 为准：松开的键补发 note-off，仍按住的键保持原状。
                weak->reconcileHeldPerformanceInput();
                return;
            }
        }
        weak->keyboardMidiMapper.releaseAllHeldKeys(weak->audioEngine.getKeyboardState());
        weak->releaseAllActivePedals();
        weak->audioEngine.resetSyncPedal();
        weak->getCustomKeyboard().releaseHeldMouseNote();
        if (weak->qwertyComponentRef != nullptr) {
            weak->qwertyComponentRef->releaseHeldMouseNote();
        }
        weak->updateQwertyVisualizer();
    });
}
void MainComponent::focusLost(juce::Component::FocusChangeType cause) {
    juce::AudioAppComponent::focusLost(cause);
    handleWindowFocusLost();
}

SettingsModel::PerformanceSettingsView MainComponent::getPerformanceSettingsFromUi() const {
    return { .masterGain = getMasterGain(),
             .adsrAttack = getAttack(),
             .adsrDecay = getDecay(),
             .adsrSustain = getSustain(),
             .adsrRelease = getRelease(),
             .builtinTone = getBuiltinToneFromSettings(),
             .pianoBrightness = getPianoBrightness(),
             .pianoHammerHardness = getPianoHammerHardness(),
             .hammerVoicing = appSettings.hammerVoicing,
             .pianoResonance = getPianoResonance(),
             .lidPosition = appSettings.lidPosition,
             .touchVelocityCurve = appSettings.touchVelocityCurve,
             .unaCorda = keyboardMidiMapper.isSoftPedalDown(),
             .temperament = appSettings.temperament,
             .referencePitchA4 = appSettings.referencePitchA4,
             .soundPerspective = appSettings.soundPerspective,
             .reverbSpace = appSettings.reverbSpace,
             .reverbWet = appSettings.reverbWet,
             .pedalNoiseLevel = appSettings.pedalNoiseLevel,
             .feltAgeingAmount = appSettings.feltAgeingAmount,
             .stretchTuningEnabled = appSettings.stretchTuningEnabled,
             .duplexResonance = appSettings.duplexResonance,
             .layers = appSettings.layers };
}

juce::String MainComponent::getLastPluginIdentifierForRecoveryStateFromUi() const {
    return pluginHost.hasLoadedPlugin() ? pluginHost.getCurrentPluginIdentifier() : appSettings.lastPluginIdentifier;
}

SettingsModel::PluginRecoverySettingsView MainComponent::getPluginRecoverySettingsFromUi() const {
    return devpiano::plugin::makePluginRecoverySettings(getPluginPathText().trim(),
                                                        getLastPluginIdentifierForRecoveryStateFromUi());
}

SettingsModel::PluginRecoverySettingsView MainComponent::getPluginRecoverySettingsWithFallback() const {
    return devpiano::plugin::withPluginRecoveryPathFallback(appSettings.getPluginRecoverySettingsView(),
                                                            pluginHost.getDefaultVst3SearchPath());
}

void MainComponent::applyPerformanceSettingsToUi(const SettingsModel::PerformanceSettingsView& performance) {
    setControlsValues(performance.masterGain, performance.adsrAttack, performance.adsrDecay, performance.adsrSustain,
                      performance.adsrRelease);
    setControlsPianoValues(performance.builtinTone, performance.pianoBrightness, performance.pianoHammerHardness,
                           performance.pianoResonance);
    appSettings.layers = performance.layers;
    audioEngine.setInstrumentLayers(performance.layers);
    if (settingsWindowManager != nullptr) {
        settingsWindowManager->refreshAcousticControls();
    }
}

void MainComponent::applyPerformanceSettingsToAudioEngine(const SettingsModel::PerformanceSettingsView& performance) {
    audioEngine.setInstrumentLayers(performance.layers);
    audioEngine.setMasterGain(performance.masterGain);
    audioEngine.setAdsr(performance.adsrAttack, performance.adsrDecay, performance.adsrSustain,
                        performance.adsrRelease);
    audioEngine.setBuiltinSynthTone(performance.builtinTone == SettingsModel::BuiltinTone::piano
                                        ? AudioEngine::BuiltinSynthTone::piano
                                        : AudioEngine::BuiltinSynthTone::sine);
    audioEngine.setPianoParameters(performance.pianoBrightness, performance.pianoHammerHardness,
                                   performance.pianoResonance);
    (void)audioEngine.setHammerVoicing(performance.hammerVoicing);
    audioEngine.setPianoTuning(performance.stretchTuningEnabled, performance.duplexResonance);
    audioEngine.setLidPosition(static_cast<AudioEngine::LidPosition>(performance.lidPosition));
    audioEngine.setTemperament(performance.temperament);
    audioEngine.setReferencePitchA4(performance.referencePitchA4);
    audioEngine.setSoundPerspective(performance.soundPerspective);
    audioEngine.setReverbSpace(performance.reverbSpace);
    audioEngine.setReverbWet(performance.reverbWet);
    audioEngine.setPedalNoiseLevel(performance.pedalNoiseLevel);
    audioEngine.setFeltAgeingAmount(performance.feltAgeingAmount);
}
void MainComponent::setBuiltinSynthTone(SettingsModel::BuiltinTone tone) {
    appSettings.builtinTone = tone;
    runPluginActionWithAudioDeviceRebuild([this, tone] {
        audioEngine.setBuiltinSynthTone(tone == SettingsModel::BuiltinTone::piano
                                            ? AudioEngine::BuiltinSynthTone::piano
                                            : AudioEngine::BuiltinSynthTone::sine);
    });
}

void MainComponent::applyPluginRecoverySettings(const SettingsModel::PluginRecoverySettingsView& pluginRecovery) {
    appSettings.applyPluginRecoverySettingsView(pluginRecovery);
}

void MainComponent::handlePerformanceUiChanged() {
    applyPerformanceSettingsToAudioEngine(getPerformanceSettingsFromUi());
    saveSettingsSoon();
    if (settingsWindowManager != nullptr) {
        settingsWindowManager->refreshAcousticControls();
    }
}

void MainComponent::applyUiStateToAudioEngine() {
    audioEngine.setPianoVoiceCount(appSettings.pianoVoiceCount);
    applyPerformanceSettingsToAudioEngine(getPerformanceSettingsFromUi());
    audioEngine.setMetronomeEnabled(appSettings.metronomeEnabled);
    audioEngine.setMetronomeBpm(appSettings.metronomeBpm);
    audioEngine.setMetronomeTimeSignature(appSettings.metronomeTimeSignature);
    audioEngine.setMetronomeVolume(appSettings.metronomeVolume);
}

void MainComponent::updateMetronomeUi() {
    if (!viewHost.isValid()) {
        return;
    }
    const bool isMetroOn = audioEngine.isMetronomeEnabled();
    if (auto* btn = viewHost.find<juce::Button>("metronome-toggle-btn")) {
        btn->setToggleState(isMetroOn, juce::dontSendNotification);
    }
    viewHost.setProperty("metronome-toggle-btn", "toggled", isMetroOn);
    viewHost.setButtonLabel("metronome-toggle-btn", isMetroOn ? TRANS("Metro On") : TRANS("Metro Off"));

    const auto* const sigName = devpiano::core::getTimeSignatureName(audioEngine.getMetronomeTimeSignature());
    const auto bpmLabel = juce::String(juce::roundToInt(audioEngine.getMetronomeBpm())) + " BPM";
    viewHost.setButtonLabel("metronome-bpm-btn", bpmLabel);
    viewHost.setProperty("metronome-bpm-btn", "tooltip", TRANS("Adjust Tempo / Time Signature") + " (" + sigName + ")");
}

void MainComponent::showMetronomeTempoMenu() {
    juce::PopupMenu menu;
    menu.addSectionHeader(TRANS("Tempo"));
    const double currentBpm = audioEngine.getMetronomeBpm();

    const std::array<int, 7> commonTempos = { 60, 80, 100, 120, 140, 160, 180 };
    for (int tempo : commonTempos) {
        menu.addItem(tempo, juce::String(tempo) + " BPM", true, std::abs(currentBpm - tempo) < 0.5);
    }

    menu.addSeparator();
    menu.addSectionHeader(TRANS("Time Signature:"));
    const auto currentSig = audioEngine.getMetronomeTimeSignature();
    menu.addItem(1001, "2/4", true, currentSig == devpiano::core::TimeSignature::twoFour);
    menu.addItem(1002, "3/4", true, currentSig == devpiano::core::TimeSignature::threeFour);
    menu.addItem(1003, "4/4", true, currentSig == devpiano::core::TimeSignature::fourFour);
    menu.addItem(1004, "6/8", true, currentSig == devpiano::core::TimeSignature::sixEight);

    menu.addSeparator();
    menu.addSectionHeader(TRANS("Count-in:"));
    menu.addItem(2001, TRANS("None"), true, appSettings.metronomeCountIn == devpiano::core::CountInBars::none);
    menu.addItem(2002, "1 " + TRANS("Bar"), true, appSettings.metronomeCountIn == devpiano::core::CountInBars::oneBar);
    menu.addItem(2003, "2 " + TRANS("Bars"), true,
                 appSettings.metronomeCountIn == devpiano::core::CountInBars::twoBars);

    menu.showMenuAsync(juce::PopupMenu::Options {},
                       [safe = juce::Component::SafePointer<MainComponent>(this)](int result) {
                           if (safe == nullptr) {
                               return;
                           }

                           if (result >= 40 && result <= 280) {
                               safe->tapTempoCalculator.reset();
                               safe->audioEngine.setMetronomeBpm(static_cast<double>(result));
                               safe->appSettings.metronomeBpm = static_cast<double>(result);
                               safe->updateMetronomeUi();
                               safe->updateStatusBar();
                               safe->saveSettingsSoon();
                           } else if (result >= 1001 && result <= 1004) {
                               const auto sig = static_cast<devpiano::core::TimeSignature>(result - 1001);
                               safe->audioEngine.setMetronomeTimeSignature(sig);
                               safe->appSettings.metronomeTimeSignature = sig;
                               safe->updateMetronomeUi();
                               safe->updateStatusBar();
                               safe->saveSettingsSoon();
                           } else if (result >= 2001 && result <= 2003) {
                               const auto countIn = static_cast<devpiano::core::CountInBars>(result - 2001);
                               safe->appSettings.metronomeCountIn = countIn;
                               safe->saveSettingsSoon();
                           }
                       });
}

void MainComponent::handleMetronomeTap() {
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    tapTempoCalculator.recordTap(now);
    if (auto calculated = tapTempoCalculator.calculateBpm()) {
        const double newBpm = std::round(*calculated);
        audioEngine.setMetronomeBpm(newBpm);
        appSettings.metronomeBpm = newBpm;
        updateMetronomeUi();
        updateStatusBar();
        saveSettingsSoon();
    }
}

void MainComponent::syncUiFromSettings(bool publishPerformanceEvents) {
    applyPerformanceSettingsToUi(appSettings.getPerformanceSettingsView());
    keyboardMidiMapper.setTouchVelocityCurve(appSettings.touchVelocityCurve);
    keyboardMidiMapper.setSoftPedalDown(appSettings.unaCorda, publishPerformanceEvents);
    audioEngine.setSoftPedalDown(appSettings.unaCorda);
    keyboardMidiMapper.setCadenceDynamicsEnabled(appSettings.cadenceDynamicsEnabled);
    keyboardMidiMapper.setVelocityHumanizerEnabled(appSettings.velocityHumanizeAmount > 0.0001f);
    keyboardMidiMapper.setVelocityHumanizeAmount(appSettings.velocityHumanizeAmount);
    keyboardMidiMapper.setBaseVelocityBias(appSettings.baseVelocityBias);
    keyboardMidiMapper.setPartitionMode(appSettings.partitionMode);
    if (keyboardMidiMapper.getLayout().regionA != appSettings.regionA
        || keyboardMidiMapper.getLayout().regionB != appSettings.regionB) {
        auto layout = keyboardMidiMapper.getLayout();
        layout.regionA = appSettings.regionA;
        layout.regionB = appSettings.regionB;
        keyboardMidiMapper.setLayout(std::move(layout), false);
    }
    audioEngine.setInstrumentLayers(appSettings.layers);
    if (presetFlowSupport != nullptr) {
        setControlsPresets(presetFlowSupport->getPresetIds(), presetFlowSupport->getCurrentPresetId(),
                           presetFlowSupport->getPresetDisplayNames());
    }

    updateQwertyVisualizer();
    {
        auto kbs = appSettings.getKeyboardDisplaySettingsView();
        getCustomKeyboard().setKeyboardSettings(makeKeyboardSettings(kbs, appSettings.keySignature));
        setInstrumentFilterVisible(kbs.showInstrumentFilter);
    }
    if (appSettings.keyboardScrollOffsetX >= 0) {
        setKeyboardViewPosition(-1, appSettings.keyboardScrollOffsetX);
    } else {
        setKeyboardViewPosition(24); // default: align note 24 (C1) at left edge
    }
    updateMetronomeUi();
    updateStatusBar();
}
void MainComponent::syncSettingsFromUi() {
    audioEngine.setPianoVoiceCount(appSettings.pianoVoiceCount);
    appSettings.applyPerformanceSettingsView(getPerformanceSettingsFromUi());
    appSettings.regionA = keyboardMidiMapper.getLayout().regionA;
    appSettings.regionB = keyboardMidiMapper.getLayout().regionB;
    applyPluginRecoverySettings(getPluginRecoverySettingsFromUi());
}

void MainComponent::suppressTextInputMethods() {
    if (auto* peer = getPeer()) {
        peer->refreshTextInputTarget();

#if JUCE_WINDOWS
        suppressImeForPeer(peer);
#endif
    }
}

void MainComponent::restoreKeyboardFocus() {
    if (!shouldTakeKeyboardFocus()) {
        return;
    }

    if (isShowing() && juce::Component::getCurrentlyFocusedComponent() != this) {
        grabKeyboardFocus();
    }

    suppressTextInputMethods();
}

void MainComponent::initialiseAudioDevice() {
    const auto audioSettings = appSettings.getAudioSettingsView();
    const auto* savedState = (audioSettings.hasSerializedDeviceState && appSettings.audioDeviceState != nullptr)
        ? appSettings.audioDeviceState.get()
        : nullptr;

    setAudioChannels(0, 2, savedState);

    // 首次启动（无持久化状态）时，以现代专业黄金标准（48000 Hz / 128 samples）为首选。
    // 若声卡原生不支持（如部分仅支持 44100 Hz 的设备），setAudioDeviceSetup 会自动回退至设备支持的有效参数。
    if (savedState == nullptr) {
        if (deviceManager.getCurrentAudioDevice() != nullptr) {
            juce::AudioDeviceManager::AudioDeviceSetup setup;
            deviceManager.getAudioDeviceSetup(setup);
            setup.sampleRate = 48000.0;
            setup.bufferSize = 128;
            deviceManager.setAudioDeviceSetup(setup, true);
        }
    }

    if (deviceManager.getCurrentAudioDevice() == nullptr) {
        DP_LOG_ERROR("[AudioDevice] initialiseAudioDevice: no device available after initialization");
    }

    captureAudioDeviceState();
    logCurrentAudioDeviceDiagnostics("initialiseAudioDevice");
}

void MainComponent::captureAudioDeviceState() {
    if (auto xml = deviceManager.createStateXml()) {
        appSettings.setSerializedAudioDeviceState(std::move(xml));
        return;
    }

    // JUCE v8: initialise/initialiseDefault 路径（treatAsChosenDevice=false）不更新
    // lastExplicitSettings，createStateXml() 恒为 null（仅用户经设置 UI 显式改设备后有效）。
    // 按 updateXml 同款格式手工构造，保证默认设备启动路径的设备状态可持久化/恢复。
    if (auto* device = deviceManager.getCurrentAudioDevice()) {
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        deviceManager.getAudioDeviceSetup(setup);
        appSettings.setSerializedAudioDeviceState(devpiano::audio::createDeviceStateXml(*device, setup));
    }
}

void MainComponent::prepareForAudioDeviceRebuild() {
    captureAudioDeviceState();
    if (pluginOperationController) {
        pluginOperationController->closePluginEditorWindow();
    }
    // latencyFaultReprepareTriggered is retained across this automatic recovery
    // attempt and cleared when the user changes plugins or audio device configuration.
    shutdownAudio();
}

void MainComponent::finishAudioDeviceRebuild() {
    initialiseAudioDevice();
    refreshReadOnlyUiStateFromCurrentSnapshot();
    restoreKeyboardFocus();
    updateStatusBar();
}
void MainComponent::collectCurrentSettingsState() {
    syncSettingsFromUi();
    captureAudioDeviceState();
}

void MainComponent::saveSettingsNow() {
    collectCurrentSettingsState();
    settingsStore.save(appSettings);
    logCurrentAudioDeviceDiagnostics("saveSettingsNow");
}

void MainComponent::saveSettingsSoon() {
    collectCurrentSettingsState();
    settingsStore.scheduleSave(appSettings);
}

void MainComponent::schedulePresetAutoSave() {
    // 快速连续切组只保存最后一次：避免每组一次 JSON 写盘与目录扫描，
    // 同时保证最终状态仍落到预设文件（安全网见 autoSaveCurrentPreset）。
    const auto serial = ++presetAutoSaveSerial;
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::Timer::callAfterDelay(250, [safeThis, serial] {
        if (safeThis == nullptr || safeThis->presetAutoSaveSerial != serial) {
            return;
        }
        if (safeThis->presetFlowSupport != nullptr) {
            safeThis->presetFlowSupport->autoSaveCurrentPreset();
        }
    });
}

void MainComponent::persistSettingsModelSnapshot() {
    settingsStore.save(appSettings);
}

void MainComponent::showSettingsDialog() {
    settingsWindowManager->showFor(*this);
}

bool MainComponent::isSettingsWindowOpen() const {
    return settingsWindowManager != nullptr && settingsWindowManager->isOpen();
}

void MainComponent::renderReadOnlyUiState(const devpiano::core::AppState& appState) {
    updatePluginPanelState(
        buildPluginPanelState(pluginHost, appState.plugin.lastPluginIdentifier, appState.plugin.isEditorOpen));
}

void MainComponent::refreshReadOnlyUiStateFromCurrentSnapshot() {
    renderReadOnlyUiState(buildAppStateSnapshot());
}

void MainComponent::refreshPluginUiState() {
    renderReadOnlyUiState(buildAppStateSnapshot());
}

std::vector<int> MainComponent::getActivePerformanceChannels() const {
    const auto mask = keyboardMidiMapper.createQwertySnapshot().outputChannelMask;
    std::vector<int> channels;
    channels.reserve(16);
    for (int channel = 1; channel <= 16; ++channel) {
        if ((mask & (1U << (channel - 1))) != 0) {
            channels.push_back(channel);
        }
    }
    return channels;
}

void MainComponent::handlePedalStateChanged(int controllerNumber, bool isDown) {
    if (controllerNumber == 67) {
        audioEngine.setSoftPedalDown(isDown);
    }
    auto* channelTargets = &softActiveChannels;
    if (controllerNumber == 64) {
        channelTargets = &sustainActiveChannels;
    } else if (controllerNumber == 66) {
        channelTargets = &sostenutoActiveChannels;
    }
    auto& activeChannels = *channelTargets;

    if (isDown) {
        const auto targets = getActivePerformanceChannels();
        for (int ch : targets) {
            const auto alreadyTargeted = std::ranges::find(activeChannels, ch) != activeChannels.end();
            const auto syncSustain = controllerNumber == 64
                && keyboardMidiMapper.getSustainPolicy() == devpiano::core::SustainPolicy::syncPedal;
            if (!alreadyTargeted || syncSustain) {
                audioEngine.sendController(ch, controllerNumber, 127);
            }
            if (!alreadyTargeted) {
                activeChannels.push_back(ch);
            }
        }
    } else {
        if (controllerNumber == 64
            && keyboardMidiMapper.getSustainPolicy() == devpiano::core::SustainPolicy::syncPedal) {
            audioEngine.setSustainPedalDown(false);
            activeChannels.clear();
        } else {
            for (int ch : activeChannels) {
                audioEngine.sendController(ch, controllerNumber, 0);
            }
            activeChannels.clear();
        }
    }
    notifyMidiActivity();
    updateStatusBar();
}

void MainComponent::releaseAllActivePedals() {
    for (int ch : sustainActiveChannels) {
        audioEngine.sendController(ch, 64, 0);
    }
    sustainActiveChannels.clear();

    for (int ch : sostenutoActiveChannels) {
        audioEngine.sendController(ch, 66, 0);
    }
    sostenutoActiveChannels.clear();

    for (int ch : softActiveChannels) {
        audioEngine.sendController(ch, 67, 0);
    }
    softActiveChannels.clear();
}

void MainComponent::handleNoteStarted(int outputChannel) {
    if (keyboardMidiMapper.isSustainPedalDown()) {
        if (std::ranges::find(sustainActiveChannels, outputChannel) == sustainActiveChannels.end()) {
            audioEngine.sendController(outputChannel, 64, 127);
            sustainActiveChannels.push_back(outputChannel);
        }
    }
    if (keyboardMidiMapper.isSostenutoPedalDown()) {
        if (std::ranges::find(sostenutoActiveChannels, outputChannel) == sostenutoActiveChannels.end()) {
            audioEngine.sendController(outputChannel, 66, 127);
            sostenutoActiveChannels.push_back(outputChannel);
        }
    }
    if (keyboardMidiMapper.isSoftPedalDown()) {
        if (std::ranges::find(softActiveChannels, outputChannel) == softActiveChannels.end()) {
            audioEngine.sendController(outputChannel, 67, 127);
            softActiveChannels.push_back(outputChannel);
        }
    }
}

// JIVE component accessors now live in their own TU (MainComponentJiveAccessors.cpp).
