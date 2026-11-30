#include "Settings/SettingsComponent.h"

#include "Audio/AudioDeviceDiagnostics.h"
#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Diagnostics/DevPianoLogger.h"
#include "Locale/LocaleManager.h"
#include "Settings/PianoAcousticParameterMapping.h"
#include "Settings/jive/SettingsLayoutModel.h"
#include "UI/jive/DesignTokens.h"
#include "UI/jive/JiveUtils.h"
#include "UI/jive/StyleCatalog.h"

#include <cmath>

namespace {
using namespace devpiano::ui::jive;
using devpiano::audio::PianoAcousticId;

[[nodiscard]] juce::String acousticUiId(PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return { descriptor.settingsUiControlId.data(), descriptor.settingsUiControlId.size() };
}

[[nodiscard]] juce::Identifier acousticProperty(PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    const juce::Identifier property(juce::String(descriptor.editingProperty.data(), descriptor.editingProperty.size()));
    return property;
}

[[nodiscard]] double acousticValue(const SettingsModel::PerformanceSettingsView& view, PianoAcousticId id) {
    return devpiano::settings::readPianoAcousticValue(view, id);
}

[[nodiscard]] double acousticValue(const SettingsModel& model, PianoAcousticId id) {
    return acousticValue(model.getPerformanceSettingsView(), id);
}

[[nodiscard]] double acousticMax(PianoAcousticId id) {
    return devpiano::audio::pianoAcousticDescriptor(id).maxValue;
}
} // namespace

SettingsComponent::SettingsComponent(juce::AudioDeviceManager& dm, const juce::XmlElement* savedAudioDeviceState,
                                     SettingsModel* displayModel)
    : deviceManager(dm)
    , model(displayModel) {
    setOpaque(true);
    if (savedAudioDeviceState != nullptr) {
        savedStateSnapshot = std::make_unique<juce::XmlElement>(*savedAudioDeviceState);
    }

    buildJiveUi();
    viewport.setViewedComponent(viewHost.getRootComponent(), false);
    viewport.setScrollBarsShown(true, false, true, false);
    viewport.setSingleStepSizes(0, 20);
    viewport.addMouseListener(this, true);
    addAndMakeVisible(viewport);

    setSize(680, 720);
    updateContentBounds();
    deviceManager.addChangeListener(this);

    refreshAllAudioControls();
    updateDiagnostics();
}

SettingsComponent::~SettingsComponent() {
    deviceManager.removeChangeListener(this);
    viewport.setViewedComponent(nullptr, false);
    viewHost.reset();
}

void SettingsComponent::buildJiveUi() {
    viewport.setViewedComponent(nullptr, false);
    viewHost.reset();

    viewHost.registerDefaultComponents();

    auto layoutTree = devpiano::ui::jive::makeSettingsLayoutTree();
    if (viewHost.loadLayout(layoutTree, true)) {
        // Find audio component references
        audioDeviceTypeCombo = viewHost.find<juce::ComboBox>("audio-device-type-combo");
        audioOutputDeviceCombo = viewHost.find<juce::ComboBox>("audio-output-device-combo");
        audioActiveChannelsCombo = viewHost.find<juce::ComboBox>("audio-active-channels-combo");
        audioTestButton = viewHost.find<juce::Button>("audio-test-button");
        audioSampleRateCombo = viewHost.find<juce::ComboBox>("audio-sample-rate-combo");
        audioBufferSizeCombo = viewHost.find<juce::ComboBox>("audio-buffer-size-combo");
        pianoVoiceCountCombo = viewHost.find<juce::ComboBox>("piano-voice-count-combo");
        asioControlPanelButton = viewHost.find<juce::Button>("asio-control-panel-button");

        // Find other settings references
        keySignatureCombo = viewHost.find<juce::ComboBox>("key-signature-combo");
        midiTransposeToggle = viewHost.find<juce::ToggleButton>("midi-transpose-toggle");
        colourModeCombo = viewHost.find<juce::ComboBox>("colour-mode-combo");
        noteDisplayCombo = viewHost.find<juce::ComboBox>("note-display-combo");
        fadeSpeedSlider = viewHost.find<juce::Slider>("fade-speed-slider");
        instrumentFilterToggle = viewHost.find<juce::ToggleButton>("instrument-filter-toggle");
        sustainPolicyCombo = viewHost.find<juce::ComboBox>("sustain-policy-combo");
        languageCombo = viewHost.find<juce::ComboBox>("language-combo");
        partitionModeCombo = viewHost.find<juce::ComboBox>("partition-mode-combo");
        layersEnabledToggle = viewHost.find<juce::ToggleButton>("layers-enabled-toggle");
        layersPianoToggle = viewHost.find<juce::ToggleButton>("layers-piano-toggle");
        layersPianoGainSlider = viewHost.find<juce::Slider>("layers-piano-gain-slider");
        layersPluginToggle = viewHost.find<juce::ToggleButton>("layers-plugin-toggle");
        layersPluginGainSlider = viewHost.find<juce::Slider>("layers-plugin-gain-slider");
        regionAChannelCombo = viewHost.find<juce::ComboBox>("region-a-channel-combo");
        regionATransposeSlider = viewHost.find<juce::Slider>("region-a-transpose-slider");
        regionAOctaveSlider = viewHost.find<juce::Slider>("region-a-octave-slider");
        regionBChannelCombo = viewHost.find<juce::ComboBox>("region-b-channel-combo");
        regionBTransposeSlider = viewHost.find<juce::Slider>("region-b-transpose-slider");
        regionBOctaveSlider = viewHost.find<juce::Slider>("region-b-octave-slider");
        pianoStyleCombo = viewHost.find<juce::ComboBox>("piano-style-combo");
        lidPositionCombo = viewHost.find<juce::ComboBox>(acousticUiId(PianoAcousticId::lidPosition));
        stretchTuningToggle = viewHost.find<juce::ToggleButton>(acousticUiId(PianoAcousticId::stretchTuningEnabled));
        duplexResonanceSlider = viewHost.find<juce::Slider>(acousticUiId(PianoAcousticId::duplexResonance));
        touchCurveCombo = viewHost.find<juce::ComboBox>(acousticUiId(PianoAcousticId::touchVelocityCurve));
        temperamentCombo = viewHost.find<juce::ComboBox>(acousticUiId(PianoAcousticId::temperament));
        referencePitchSlider = viewHost.find<juce::Slider>(acousticUiId(PianoAcousticId::referencePitchA4));
        perspectiveCombo = viewHost.find<juce::ComboBox>(acousticUiId(PianoAcousticId::soundPerspective));
        reverbSpaceCombo = viewHost.find<juce::ComboBox>(acousticUiId(PianoAcousticId::reverbSpace));
        reverbWetSlider = viewHost.find<juce::Slider>(acousticUiId(PianoAcousticId::reverbWet));
        pedalNoiseSlider = viewHost.find<juce::Slider>(acousticUiId(PianoAcousticId::pedalNoiseLevel));
        feltAgeingSlider = viewHost.find<juce::Slider>(acousticUiId(PianoAcousticId::feltAgeingAmount));
        diagnosticsEditor = viewHost.find<juce::TextEditor>("diagnostics-editor");
        openLogDirButton = viewHost.find<juce::Button>("open-log-dir-button");
        saveButton = viewHost.find<juce::Button>("save-button");

        for (int ch = 0; ch < 16; ++ch) {
            followKeyToggles[static_cast<size_t>(ch)]
                = viewHost.find<juce::ToggleButton>("follow-key-" + juce::String(ch));
        }

        wireAudioControls();
        wireMidiControls();
        wireAppearanceAndLocaleControls();
        syncEditingStateFromModel();
    }
}

void SettingsComponent::wireAudioControls() {
    const auto wireComboChange = [this](juce::ComboBox* combo, const std::function<void(int)>& handler) {
        if (combo != nullptr) {
            combo->onChange = [this, combo, handler] {
                if (!isUpdatingAudioControls) {
                    handler(combo->getSelectedId());
                }
            };
        }
    };

    wireComboChange(audioDeviceTypeCombo, [this](int selId) {
        const auto& types = deviceManager.getAvailableDeviceTypes();
        if (selId >= 1 && selId <= types.size()) {
            const auto newType = types[selId - 1]->getTypeName();
            if (newType != deviceManager.getCurrentAudioDeviceType()) {
                deviceManager.setCurrentAudioDeviceType(newType, true);
                refreshAllAudioControls();
                setDirty(true);
            }
        }
    });

    wireComboChange(audioOutputDeviceCombo, [this](int selId) {
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.outputDeviceName = (selId < 0) ? juce::String() : audioOutputDeviceCombo->getText();
        setup.useDefaultOutputChannels = true;
        deviceManager.setAudioDeviceSetup(setup, true);
        populateAudioActiveChannels();
        populateAudioSampleRates();
        populateAudioBufferSizes();
        setDirty(true);
    });

    wireComboChange(audioActiveChannelsCombo, [this](int selPairId) {
        if (selPairId > 0) {
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.useDefaultOutputChannels = false;
            setup.outputChannels.clear();
            const int chStart = (selPairId - 1) * 2;
            setup.outputChannels.setBit(chStart, true);
            setup.outputChannels.setBit(chStart + 1, true);
            deviceManager.setAudioDeviceSetup(setup, true);
            setDirty(true);
        }
    });

    if (audioTestButton != nullptr) {
        audioTestButton->onClick = [this] { deviceManager.playTestSound(); };
    }

    wireComboChange(audioSampleRateCombo, [this](int selRate) {
        if (selRate > 0) {
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.sampleRate = selRate;
            deviceManager.setAudioDeviceSetup(setup, true);
            populateAudioBufferSizes();
            setDirty(true);
        }
    });

    wireComboChange(audioBufferSizeCombo, [this](int selBs) {
        if (selBs > 0) {
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.bufferSize = selBs;
            deviceManager.setAudioDeviceSetup(setup, true);
            setDirty(true);
        }
    });

    if (pianoVoiceCountCombo != nullptr) {
        pianoVoiceCountCombo->setTooltip(TRANS("24 voices is opt-in; use 12/16 on low-end CPUs or at 96 kHz."));
        pianoVoiceCountCombo->clear(juce::dontSendNotification);
        for (const auto count : devpiano::audio::kSupportedPianoVoiceCounts) {
            pianoVoiceCountCombo->addItem(juce::String(count), count);
        }
        if (model != nullptr) {
            pianoVoiceCountCombo->setSelectedId(model->pianoVoiceCount, juce::dontSendNotification);
        }
        pianoVoiceCountCombo->onChange = [this] {
            if (isUpdatingAudioControls) {
                return;
            }
            const auto count = pianoVoiceCountCombo->getSelectedId();
            if (devpiano::audio::isSupportedPianoVoiceCount(count)) {
                editingState.setProperty("pianoVoiceCount", count, nullptr);
            }
        };
    }

    if (asioControlPanelButton != nullptr) {
        asioControlPanelButton->onClick = [this] {
            if (auto* currentDevice = deviceManager.getCurrentAudioDevice()) {
                if (currentDevice->hasControlPanel()) {
                    currentDevice->showControlPanel();
                }
            }
        };
    }

    refreshAllAudioControls();
}

void SettingsComponent::wireMidiControls() {
    if (keySignatureCombo != nullptr) {
        rebuildKeySignatureCombo();
        if (model != nullptr) {
            keySignatureCombo->setSelectedId(keySignatureToComboId(model->keySignature), juce::dontSendNotification);
        }
        keySignatureCombo->onChange = [this] {
            auto ks = comboKeyMapping[static_cast<size_t>(keySignatureCombo->getSelectedId())];
            editingState.setProperty("keySignature", ks, nullptr);
        };
    }

    if (midiTransposeToggle != nullptr) {
        midiTransposeToggle->setToggleable(true);
        midiTransposeToggle->setClickingTogglesState(true);
        if (model != nullptr) {
            midiTransposeToggle->setToggleState(model->midiTranspose, juce::dontSendNotification);
        }
        midiTransposeToggle->onStateChange
            = [this] { editingState.setProperty("midiTranspose", midiTransposeToggle->getToggleState(), nullptr); };
    }

    for (int ch = 0; ch < 16; ++ch) {
        if (auto* tb = followKeyToggles[static_cast<size_t>(ch)]) {
            tb->setToggleable(true);
            tb->setClickingTogglesState(true);
            tb->setButtonText("Ch" + juce::String(ch + 1));
            tb->setTooltip(TRANS("Follow Key"));
            if (model != nullptr) {
                tb->setToggleState(model->channelMatrix.channels[static_cast<size_t>(ch)].followKey,
                                   juce::dontSendNotification);
            }
            tb->onStateChange = [this, ch] {
                editingState.setProperty("followKey_" + juce::String(ch),
                                         followKeyToggles[static_cast<size_t>(ch)]->getToggleState(), nullptr);
            };
        }
    }
    updateFollowKeyTogglesEnablement();
}

void SettingsComponent::wireAppearanceControls() {
    if (colourModeCombo != nullptr) {
        rebuildColourModeCombo();
        if (model != nullptr) {
            colourModeCombo->setSelectedId(1 + static_cast<int>(model->keyboardDisplay.colourMode),
                                           juce::dontSendNotification);
        }
        colourModeCombo->onChange
            = [this] { editingState.setProperty("colourMode", colourModeCombo->getSelectedId(), nullptr); };
    }

    if (noteDisplayCombo != nullptr) {
        rebuildNoteDisplayCombo();
        if (model != nullptr) {
            noteDisplayCombo->setSelectedId(1 + static_cast<int>(model->keyboardDisplay.noteDisplay),
                                            juce::dontSendNotification);
        }
        noteDisplayCombo->onChange
            = [this] { editingState.setProperty("noteDisplay", noteDisplayCombo->getSelectedId(), nullptr); };
    }

    if (fadeSpeedSlider != nullptr) {
        fadeSpeedSlider->setRange(devpiano::ui::KeyboardSettings::kMinFadeSpeed,
                                  devpiano::ui::KeyboardSettings::kMaxFadeSpeed, 0.01);
        fadeSpeedSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        fadeSpeedSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            fadeSpeedSlider->setValue(model->keyboardDisplay.fadeSpeed, juce::dontSendNotification);
        }
        fadeSpeedSlider->onValueChange
            = [this] { editingState.setProperty("fadeSpeed", fadeSpeedSlider->getValue(), nullptr); };
    }

    if (instrumentFilterToggle != nullptr) {
        if (model != nullptr) {
            instrumentFilterToggle->setToggleState(model->keyboardDisplay.showInstrumentFilter,
                                                   juce::dontSendNotification);
        }
        instrumentFilterToggle->onStateChange = [this] {
            editingState.setProperty("showInstrumentFilter", instrumentFilterToggle->getToggleState(), nullptr);
        };
    }
    if (sustainPolicyCombo != nullptr) {
        rebuildSustainPolicyCombo();
        if (model != nullptr) {
            sustainPolicyCombo->setSelectedId(1 + static_cast<int>(model->sustainPolicy), juce::dontSendNotification);
        }
        sustainPolicyCombo->onChange
            = [this] { editingState.setProperty("sustainPolicy", sustainPolicyCombo->getSelectedId(), nullptr); };
    }

    if (partitionModeCombo != nullptr) {
        rebuildPartitionModeCombo();
        if (model != nullptr) {
            partitionModeCombo->setSelectedId(1 + static_cast<int>(model->partitionMode), juce::dontSendNotification);
        }
        partitionModeCombo->onChange = [this] {
            if (model != nullptr) {
                const auto selectedId = partitionModeCombo->getSelectedId();
                if (selectedId >= 1) {
                    model->partitionMode = static_cast<devpiano::core::KeyboardPartitionMode>(selectedId - 1);
                    setDirty(true);
                    if (onDisplaySettingsChanged) {
                        onDisplaySettingsChanged();
                    }
                }
            }
        };
    }
}

void SettingsComponent::wireLocaleAndActionControls() {
    if (languageCombo != nullptr) {
        languageCombo->clear(juce::dontSendNotification);
        languageCombo->addItem("English", 1);
        languageCombo->addItem(devpiano::locale::languageDisplayName(devpiano::locale::Language::zhCN), 2);
        if (model != nullptr) {
            languageCombo->setSelectedId(model->languageCode == "zh-CN" ? 2 : 1, juce::dontSendNotification);
        }
        languageCombo->onChange = [this] {
            editingState.setProperty("languageCode",
                                     languageCombo->getSelectedId() == 2 ? juce::String("zh-CN") : juce::String("en"),
                                     nullptr);
        };
    }

    if (openLogDirButton != nullptr) {
        openLogDirButton->onClick = [] {
            const auto targetFile = [] {
                if (auto* logger = devpiano::diagnostics::DevPianoLogger::getCurrentDevPianoLogger()) {
                    return logger->getLogFile();
                }
                return juce::FileLogger::getSystemLogFileFolder().getChildFile("DevPiano").getChildFile("devpiano.log");
            }();

            if (targetFile.existsAsFile()) {
                targetFile.revealToUser();
            } else {
                const auto parentDir = targetFile.getParentDirectory();
                if (!parentDir.exists()) {
                    parentDir.createDirectory();
                }
                parentDir.startAsProcess();
            }
        };
    }

    if (saveButton != nullptr) {
        saveButton->onClick = [this] {
            dirty = false;
            if (onSaveRequested) {
                onSaveRequested();
            }
        };
    }
}

void SettingsComponent::wireAcousticControls() {
    const auto wirePercentSlider = [this](juce::Slider* slider, PianoAcousticId id) {
        if (slider == nullptr) {
            return;
        }
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
        slider->setRange(descriptor.minValue * descriptor.uiScale, descriptor.maxValue * descriptor.uiScale,
                         descriptor.uiStep * descriptor.uiScale);
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 55, 20);
        slider->setTextValueSuffix("%");
        if (model != nullptr) {
            slider->setValue(acousticValue(*model, id) * descriptor.uiScale, juce::dontSendNotification);
        }
        slider->onValueChange = [this, slider, id] {
            const auto& current = devpiano::audio::pianoAcousticDescriptor(id);
            editingState.setProperty(acousticProperty(id), static_cast<float>(slider->getValue() / current.uiScale),
                                     nullptr);
        };
    };

    if (pianoStyleCombo != nullptr) {
        rebuildPianoStyleCombo();
        updatePianoStyleComboFromModel();
        pianoStyleCombo->onChange = [this] {
            if (isApplyingStyle) {
                return;
            }
            const int selectedId = pianoStyleCombo->getSelectedId();
            if (selectedId >= 2) {
                const auto style = static_cast<devpiano::audio::PianoStyle>(selectedId - 1);
                applyPianoStyle(style);
            }
        };
    }
    if (lidPositionCombo != nullptr) {
        rebuildLidPositionCombo();
        if (model != nullptr) {
            lidPositionCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::lidPosition)),
                                            juce::dontSendNotification);
        }
        lidPositionCombo->onChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::lidPosition), lidPositionCombo->getSelectedId(),
                                     nullptr);
        };
    }
    if (stretchTuningToggle != nullptr) {
        stretchTuningToggle->setToggleable(true);
        stretchTuningToggle->setClickingTogglesState(true);
        if (model != nullptr) {
            stretchTuningToggle->setToggleState(acousticValue(*model, PianoAcousticId::stretchTuningEnabled) != 0.0,
                                                juce::dontSendNotification);
        }
        stretchTuningToggle->onStateChange = [this] {
            if (isApplyingStyle) {
                return;
            }
            editingState.setProperty(acousticProperty(PianoAcousticId::stretchTuningEnabled),
                                     stretchTuningToggle->getToggleState(), nullptr);
        };
    }
    if (duplexResonanceSlider != nullptr) {
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(PianoAcousticId::duplexResonance);
        duplexResonanceSlider->setRange(descriptor.minValue, descriptor.maxValue, descriptor.uiStep);
        duplexResonanceSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        duplexResonanceSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 55, 20);
        duplexResonanceSlider->setNumDecimalPlacesToDisplay(2);
        if (model != nullptr) {
            duplexResonanceSlider->setValue(acousticValue(*model, PianoAcousticId::duplexResonance),
                                            juce::dontSendNotification);
        }
        duplexResonanceSlider->onValueChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::duplexResonance),
                                     static_cast<float>(duplexResonanceSlider->getValue()), nullptr);
        };
    }
    if (touchCurveCombo != nullptr) {
        rebuildTouchCurveCombo();
        if (model != nullptr) {
            touchCurveCombo->setSelectedId(
                1 + static_cast<int>(acousticValue(*model, PianoAcousticId::touchVelocityCurve)),
                juce::dontSendNotification);
        }
        touchCurveCombo->onChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::touchVelocityCurve),
                                     touchCurveCombo->getSelectedId(), nullptr);
        };
    }
    if (temperamentCombo != nullptr) {
        rebuildTemperamentCombo();
        if (model != nullptr) {
            temperamentCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::temperament)),
                                            juce::dontSendNotification);
        }
        temperamentCombo->onChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::temperament), temperamentCombo->getSelectedId(),
                                     nullptr);
        };
    }
    if (referencePitchSlider != nullptr) {
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(PianoAcousticId::referencePitchA4);
        referencePitchSlider->setRange(descriptor.minValue, descriptor.maxValue, descriptor.uiStep);
        referencePitchSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        referencePitchSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 65, 20);
        referencePitchSlider->setTextValueSuffix(" Hz");
        if (model != nullptr) {
            referencePitchSlider->setValue(acousticValue(*model, PianoAcousticId::referencePitchA4),
                                           juce::dontSendNotification);
        }
        referencePitchSlider->onValueChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::referencePitchA4),
                                     referencePitchSlider->getValue(), nullptr);
        };
    }
    if (perspectiveCombo != nullptr) {
        rebuildPerspectiveCombo();
        if (model != nullptr) {
            perspectiveCombo->setSelectedId(
                1 + static_cast<int>(acousticValue(*model, PianoAcousticId::soundPerspective)),
                juce::dontSendNotification);
        }
        perspectiveCombo->onChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::soundPerspective),
                                     perspectiveCombo->getSelectedId(), nullptr);
        };
    }
    if (reverbSpaceCombo != nullptr) {
        rebuildReverbSpaceCombo();
        if (model != nullptr) {
            reverbSpaceCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::reverbSpace)),
                                            juce::dontSendNotification);
        }
        reverbSpaceCombo->onChange = [this] {
            editingState.setProperty(acousticProperty(PianoAcousticId::reverbSpace), reverbSpaceCombo->getSelectedId(),
                                     nullptr);
        };
    }
    wirePercentSlider(reverbWetSlider, PianoAcousticId::reverbWet);
    wirePercentSlider(pedalNoiseSlider, PianoAcousticId::pedalNoiseLevel);
    wirePercentSlider(feltAgeingSlider, PianoAcousticId::feltAgeingAmount);
}
void SettingsComponent::wireAppearanceAndLocaleControls() {
    wireAppearanceControls();
    wireLocaleAndActionControls();
    wireLayerControls();
    wireRegionControls();
    wireAcousticControls();
}

void SettingsComponent::wireLayerControls() {
    if (layersEnabledToggle != nullptr) {
        if (model != nullptr) {
            layersEnabledToggle->setToggleState(model->layers.enabled, juce::dontSendNotification);
        }
        layersEnabledToggle->onClick = [this] {
            if (model != nullptr) {
                const auto newState = layersEnabledToggle->getToggleState();
                if (model->layers.enabled != newState) {
                    model->layers.enabled = newState;
                    setDirty(true);
                    if (onDisplaySettingsChanged) {
                        onDisplaySettingsChanged();
                    }
                }
            }
        };
    }
    if (layersPianoToggle != nullptr) {
        if (model != nullptr) {
            layersPianoToggle->setToggleState(model->layers.pianoEnabled, juce::dontSendNotification);
        }
        layersPianoToggle->onClick = [this] {
            if (model != nullptr) {
                const auto newState = layersPianoToggle->getToggleState();
                if (model->layers.pianoEnabled != newState) {
                    model->layers.pianoEnabled = newState;
                    setDirty(true);
                    if (onDisplaySettingsChanged) {
                        onDisplaySettingsChanged();
                    }
                }
            }
        };
    }
    if (layersPianoGainSlider != nullptr) {
        layersPianoGainSlider->setRange(0.0, 1.0, 0.01);
        layersPianoGainSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        layersPianoGainSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            layersPianoGainSlider->setValue(model->layers.pianoGain, juce::dontSendNotification);
        }
        layersPianoGainSlider->onValueChange = [this] {
            if (model != nullptr) {
                model->layers.pianoGain = static_cast<float>(layersPianoGainSlider->getValue());
                setDirty(true);
                if (onDisplaySettingsChanged) {
                    onDisplaySettingsChanged();
                }
            }
        };
    }
    if (layersPluginToggle != nullptr) {
        if (model != nullptr) {
            layersPluginToggle->setToggleState(model->layers.pluginEnabled, juce::dontSendNotification);
        }
        layersPluginToggle->onClick = [this] {
            if (model != nullptr) {
                const auto newState = layersPluginToggle->getToggleState();
                if (model->layers.pluginEnabled != newState) {
                    model->layers.pluginEnabled = newState;
                    setDirty(true);
                    if (onDisplaySettingsChanged) {
                        onDisplaySettingsChanged();
                    }
                }
            }
        };
    }
    if (layersPluginGainSlider != nullptr) {
        layersPluginGainSlider->setRange(0.0, 1.0, 0.01);
        layersPluginGainSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        layersPluginGainSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            layersPluginGainSlider->setValue(model->layers.pluginGain, juce::dontSendNotification);
        }
        layersPluginGainSlider->onValueChange = [this] {
            if (model != nullptr) {
                model->layers.pluginGain = static_cast<float>(layersPluginGainSlider->getValue());
                setDirty(true);
                if (onDisplaySettingsChanged) {
                    onDisplaySettingsChanged();
                }
            }
        };
    }
}

void SettingsComponent::wireRegionControls() {
    rebuildRegionChannelCombos();

    if (regionAChannelCombo != nullptr) {
        if (model != nullptr) {
            regionAChannelCombo->setSelectedId(1 + static_cast<int>(model->regionA.channel),
                                               juce::dontSendNotification);
        }
        regionAChannelCombo->onChange = [this] {
            if (model != nullptr) {
                const auto selectedId = regionAChannelCombo->getSelectedId();
                if (selectedId >= 1) {
                    model->regionA.channel = static_cast<std::uint8_t>(selectedId - 1);
                    updateGroupOverrideHint();
                    setDirty(true);
                    if (onDisplaySettingsChanged) {
                        onDisplaySettingsChanged();
                    }
                }
            }
        };
    }
    if (regionATransposeSlider != nullptr) {
        regionATransposeSlider->setRange(-12.0, 12.0, 1.0);
        regionATransposeSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        regionATransposeSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            regionATransposeSlider->setValue(model->regionA.transposeOffset, juce::dontSendNotification);
        }
        regionATransposeSlider->onValueChange = [this] {
            if (model != nullptr) {
                model->regionA.transposeOffset = static_cast<std::int8_t>(regionATransposeSlider->getValue());
                setDirty(true);
                if (onDisplaySettingsChanged) {
                    onDisplaySettingsChanged();
                }
            }
        };
    }
    if (regionAOctaveSlider != nullptr) {
        regionAOctaveSlider->setRange(-3.0, 3.0, 1.0);
        regionAOctaveSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        regionAOctaveSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            regionAOctaveSlider->setValue(model->regionA.octaveShift, juce::dontSendNotification);
        }
        regionAOctaveSlider->onValueChange = [this] {
            if (model != nullptr) {
                model->regionA.octaveShift = static_cast<std::int8_t>(regionAOctaveSlider->getValue());
                setDirty(true);
                if (onDisplaySettingsChanged) {
                    onDisplaySettingsChanged();
                }
            }
        };
    }

    if (regionBChannelCombo != nullptr) {
        if (model != nullptr) {
            regionBChannelCombo->setSelectedId(1 + static_cast<int>(model->regionB.channel),
                                               juce::dontSendNotification);
        }
        regionBChannelCombo->onChange = [this] {
            if (model != nullptr) {
                const auto selectedId = regionBChannelCombo->getSelectedId();
                if (selectedId >= 1) {
                    model->regionB.channel = static_cast<std::uint8_t>(selectedId - 1);
                    updateGroupOverrideHint();
                    setDirty(true);
                    if (onDisplaySettingsChanged) {
                        onDisplaySettingsChanged();
                    }
                }
            }
        };
    }
    if (regionBTransposeSlider != nullptr) {
        regionBTransposeSlider->setRange(-12.0, 12.0, 1.0);
        regionBTransposeSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        regionBTransposeSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            regionBTransposeSlider->setValue(model->regionB.transposeOffset, juce::dontSendNotification);
        }
        regionBTransposeSlider->onValueChange = [this] {
            if (model != nullptr) {
                model->regionB.transposeOffset = static_cast<std::int8_t>(regionBTransposeSlider->getValue());
                setDirty(true);
                if (onDisplaySettingsChanged) {
                    onDisplaySettingsChanged();
                }
            }
        };
    }
    if (regionBOctaveSlider != nullptr) {
        regionBOctaveSlider->setRange(-3.0, 3.0, 1.0);
        regionBOctaveSlider->setSliderStyle(juce::Slider::LinearHorizontal);
        regionBOctaveSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
        if (model != nullptr) {
            regionBOctaveSlider->setValue(model->regionB.octaveShift, juce::dontSendNotification);
        }
        regionBOctaveSlider->onValueChange = [this] {
            if (model != nullptr) {
                model->regionB.octaveShift = static_cast<std::int8_t>(regionBOctaveSlider->getValue());
                setDirty(true);
                if (onDisplaySettingsChanged) {
                    onDisplaySettingsChanged();
                }
            }
        };
    }
}

void SettingsComponent::rebuildRegionChannelCombos() {
    const auto populate = [](juce::ComboBox* combo) {
        if (combo == nullptr) {
            return;
        }
        combo->clear(juce::dontSendNotification);
        combo->addItem(TRANS("0: Inherit (Per-Key)"), 1);
        for (int ch = 1; ch <= 16; ++ch) {
            combo->addItem(juce::String(ch), ch + 1);
        }
    };
    populate(regionAChannelCombo);
    populate(regionBChannelCombo);
}

void SettingsComponent::updateGroupOverrideHint() {
    const auto hint = performanceRoutingHint.isNotEmpty() ? performanceRoutingHint : TRANS("Channel routing");
    viewHost.setText("group-override-hint-label", hint);
}

void SettingsComponent::setPerformanceRoutingHint(const juce::String& hint) {
    performanceRoutingHint = hint;
    updateGroupOverrideHint();
}

void SettingsComponent::syncEditingStateFromModel() {
    if (model == nullptr) {
        return;
    }

    editingState.removeListener(this);
    if (pianoVoiceCountCombo != nullptr) {
        pianoVoiceCountCombo->setSelectedId(model->pianoVoiceCount, juce::dontSendNotification);
        editingState.setProperty("pianoVoiceCount", model->pianoVoiceCount, nullptr);
    }
    if (colourModeCombo != nullptr) {
        editingState.setProperty("colourMode", colourModeCombo->getSelectedId(), nullptr);
    }
    if (noteDisplayCombo != nullptr) {
        editingState.setProperty("noteDisplay", noteDisplayCombo->getSelectedId(), nullptr);
    }
    if (fadeSpeedSlider != nullptr) {
        editingState.setProperty("fadeSpeed", static_cast<double>(model->keyboardDisplay.fadeSpeed), nullptr);
    }
    if (instrumentFilterToggle != nullptr) {
        editingState.setProperty("showInstrumentFilter", model->keyboardDisplay.showInstrumentFilter, nullptr);
    }
    if (sustainPolicyCombo != nullptr) {
        editingState.setProperty("sustainPolicy", 1 + static_cast<int>(model->sustainPolicy), nullptr);
    }
    const auto syncAcousticValue = [this](PianoAcousticId id) {
        editingState.setProperty(acousticProperty(id), acousticValue(*model, id), nullptr);
    };

    if (lidPositionCombo != nullptr) {
        lidPositionCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::lidPosition)),
                                        juce::dontSendNotification);
        editingState.setProperty(acousticProperty(PianoAcousticId::lidPosition),
                                 1 + static_cast<int>(acousticValue(*model, PianoAcousticId::lidPosition)), nullptr);
    }
    if (stretchTuningToggle != nullptr) {
        stretchTuningToggle->setToggleState(acousticValue(*model, PianoAcousticId::stretchTuningEnabled) != 0.0,
                                            juce::dontSendNotification);
        editingState.setProperty(acousticProperty(PianoAcousticId::stretchTuningEnabled),
                                 stretchTuningToggle->getToggleState(), nullptr);
    }
    if (duplexResonanceSlider != nullptr) {
        duplexResonanceSlider->setValue(acousticValue(*model, PianoAcousticId::duplexResonance),
                                        juce::dontSendNotification);
        syncAcousticValue(PianoAcousticId::duplexResonance);
    }
    syncAcousticValue(PianoAcousticId::brightness);
    syncAcousticValue(PianoAcousticId::hammerHardness);
    syncAcousticValue(PianoAcousticId::resonance);
    updatePianoStyleComboFromModel();
    if (touchCurveCombo != nullptr) {
        touchCurveCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::touchVelocityCurve)),
                                       juce::dontSendNotification);
        editingState.setProperty(acousticProperty(PianoAcousticId::touchVelocityCurve),
                                 1 + static_cast<int>(acousticValue(*model, PianoAcousticId::touchVelocityCurve)),
                                 nullptr);
    }
    if (temperamentCombo != nullptr) {
        temperamentCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::temperament)),
                                        juce::dontSendNotification);
        editingState.setProperty(acousticProperty(PianoAcousticId::temperament),
                                 1 + static_cast<int>(acousticValue(*model, PianoAcousticId::temperament)), nullptr);
    }
    if (referencePitchSlider != nullptr) {
        referencePitchSlider->setValue(acousticValue(*model, PianoAcousticId::referencePitchA4),
                                       juce::dontSendNotification);
        syncAcousticValue(PianoAcousticId::referencePitchA4);
    }
    if (perspectiveCombo != nullptr) {
        perspectiveCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::soundPerspective)),
                                        juce::dontSendNotification);
        editingState.setProperty(acousticProperty(PianoAcousticId::soundPerspective),
                                 1 + static_cast<int>(acousticValue(*model, PianoAcousticId::soundPerspective)),
                                 nullptr);
    }
    if (reverbSpaceCombo != nullptr) {
        reverbSpaceCombo->setSelectedId(1 + static_cast<int>(acousticValue(*model, PianoAcousticId::reverbSpace)),
                                        juce::dontSendNotification);
        editingState.setProperty(acousticProperty(PianoAcousticId::reverbSpace),
                                 1 + static_cast<int>(acousticValue(*model, PianoAcousticId::reverbSpace)), nullptr);
    }
    if (reverbWetSlider != nullptr) {
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(PianoAcousticId::reverbWet);
        reverbWetSlider->setValue(acousticValue(*model, PianoAcousticId::reverbWet) * descriptor.uiScale,
                                  juce::dontSendNotification);
        syncAcousticValue(PianoAcousticId::reverbWet);
    }
    if (pedalNoiseSlider != nullptr) {
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(PianoAcousticId::pedalNoiseLevel);
        pedalNoiseSlider->setValue(acousticValue(*model, PianoAcousticId::pedalNoiseLevel) * descriptor.uiScale,
                                   juce::dontSendNotification);
        syncAcousticValue(PianoAcousticId::pedalNoiseLevel);
    }
    if (feltAgeingSlider != nullptr) {
        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(PianoAcousticId::feltAgeingAmount);
        feltAgeingSlider->setValue(acousticValue(*model, PianoAcousticId::feltAgeingAmount) * descriptor.uiScale,
                                   juce::dontSendNotification);
        syncAcousticValue(PianoAcousticId::feltAgeingAmount);
    }
    editingState.setProperty("languageCode", model->languageCode, nullptr);
    editingState.setProperty("keySignature", model->keySignature, nullptr);
    editingState.setProperty("midiTranspose", model->midiTranspose, nullptr);
    for (int ch = 0; ch < 16; ++ch) {
        editingState.setProperty("followKey_" + juce::String(ch),
                                 model->channelMatrix.channels[static_cast<size_t>(ch)].followKey, nullptr);
    }
    if (partitionModeCombo != nullptr) {
        partitionModeCombo->setSelectedId(1 + static_cast<int>(model->partitionMode), juce::dontSendNotification);
    }
    if (layersEnabledToggle != nullptr) {
        layersEnabledToggle->setToggleState(model->layers.enabled, juce::dontSendNotification);
    }
    if (layersPianoToggle != nullptr) {
        layersPianoToggle->setToggleState(model->layers.pianoEnabled, juce::dontSendNotification);
    }
    if (layersPianoGainSlider != nullptr) {
        layersPianoGainSlider->setValue(model->layers.pianoGain, juce::dontSendNotification);
    }
    if (layersPluginToggle != nullptr) {
        layersPluginToggle->setToggleState(model->layers.pluginEnabled, juce::dontSendNotification);
    }
    if (layersPluginGainSlider != nullptr) {
        layersPluginGainSlider->setValue(model->layers.pluginGain, juce::dontSendNotification);
    }
    if (regionAChannelCombo != nullptr) {
        regionAChannelCombo->setSelectedId(1 + static_cast<int>(model->regionA.channel), juce::dontSendNotification);
    }
    if (regionATransposeSlider != nullptr) {
        regionATransposeSlider->setValue(model->regionA.transposeOffset, juce::dontSendNotification);
    }
    if (regionAOctaveSlider != nullptr) {
        regionAOctaveSlider->setValue(model->regionA.octaveShift, juce::dontSendNotification);
    }
    if (regionBChannelCombo != nullptr) {
        regionBChannelCombo->setSelectedId(1 + static_cast<int>(model->regionB.channel), juce::dontSendNotification);
    }
    if (regionBTransposeSlider != nullptr) {
        regionBTransposeSlider->setValue(model->regionB.transposeOffset, juce::dontSendNotification);
    }
    if (regionBOctaveSlider != nullptr) {
        regionBOctaveSlider->setValue(model->regionB.octaveShift, juce::dontSendNotification);
    }
    updateGroupOverrideHint();
    editingState.addListener(this);
}

void SettingsComponent::rebuildColourModeCombo() {
    if (colourModeCombo == nullptr) {
        return;
    }
    colourModeCombo->clear(juce::dontSendNotification);
    colourModeCombo->addItem(TRANS("Classic"), 1 + static_cast<int>(devpiano::ui::KeyColourMode::classic));
    colourModeCombo->addItem(TRANS("Channel"), 1 + static_cast<int>(devpiano::ui::KeyColourMode::channel));
    colourModeCombo->addItem(TRANS("Velocity"), 1 + static_cast<int>(devpiano::ui::KeyColourMode::velocity));
    colourModeCombo->addItem(TRANS("Harmony"), 1 + static_cast<int>(devpiano::ui::KeyColourMode::harmony));
}

void SettingsComponent::rebuildNoteDisplayCombo() {
    if (noteDisplayCombo == nullptr) {
        return;
    }
    noteDisplayCombo->clear(juce::dontSendNotification);
    noteDisplayCombo->addItem(TRANS("Do Re Mi"), 1 + static_cast<int>(devpiano::ui::NoteDisplayMode::doReMi));
    noteDisplayCombo->addItem(TRANS("Fixed Do"), 1 + static_cast<int>(devpiano::ui::NoteDisplayMode::fixedDo));
    noteDisplayCombo->addItem(TRANS("Note Name"), 1 + static_cast<int>(devpiano::ui::NoteDisplayMode::noteName));
}

void SettingsComponent::rebuildKeySignatureCombo() {
    if (keySignatureCombo == nullptr) {
        return;
    }
    keySignatureCombo->clear(juce::dontSendNotification);
    keySignatureCombo->addItem("C", 1);
    keySignatureCombo->addItem("C# / Db", 2);
    keySignatureCombo->addItem("D", 3);
    keySignatureCombo->addItem("D# / Eb", 4);
    keySignatureCombo->addItem("E", 5);
    keySignatureCombo->addItem("F", 6);
    keySignatureCombo->addItem("F# / Gb", 7);
    keySignatureCombo->addItem("G", 8);
    keySignatureCombo->addItem("G# / Ab", 9);
    keySignatureCombo->addItem("A", 10);
    keySignatureCombo->addItem("A# / Bb", 11);
    keySignatureCombo->addItem("B", 12);
}
void SettingsComponent::rebuildSustainPolicyCombo() {
    if (sustainPolicyCombo == nullptr) {
        return;
    }
    sustainPolicyCombo->clear(juce::dontSendNotification);
    sustainPolicyCombo->addItem(TRANS("Normal (Direct Hold)"),
                                1 + static_cast<int>(devpiano::core::SustainPolicy::normal));
    sustainPolicyCombo->addItem(TRANS("Syncopated Legato (Sync Pedal)"),
                                1 + static_cast<int>(devpiano::core::SustainPolicy::syncPedal));
}
void SettingsComponent::rebuildPartitionModeCombo() {
    if (partitionModeCombo == nullptr) {
        return;
    }
    partitionModeCombo->clear(juce::dontSendNotification);
    partitionModeCombo->addItem(TRANS("Off (Standard Keyboard)"), 1);
    partitionModeCombo->addItem(TRANS("Main Keyboard Split"), 2);
    partitionModeCombo->addItem(TRANS("Main Keyboard + Numeric Keypad"), 3);
    updateGroupOverrideHint();
}

void SettingsComponent::rebuildLidPositionCombo() {
    if (lidPositionCombo == nullptr) {
        return;
    }
    lidPositionCombo->clear(juce::dontSendNotification);
    lidPositionCombo->addItem(TRANS("Full Open"), 1 + static_cast<int>(SettingsModel::LidPosition::fullOpen));
    lidPositionCombo->addItem(TRANS("Half Stick"), 1 + static_cast<int>(SettingsModel::LidPosition::halfStick));
    lidPositionCombo->addItem(TRANS("Closed"), 1 + static_cast<int>(SettingsModel::LidPosition::closed));
}
void SettingsComponent::rebuildPianoStyleCombo() {
    if (pianoStyleCombo == nullptr) {
        return;
    }
    pianoStyleCombo->clear(juce::dontSendNotification);
    pianoStyleCombo->addItem(TRANS("Custom"), 1 + static_cast<int>(devpiano::audio::PianoStyle::custom));
    pianoStyleCombo->addItem(TRANS("Standard"), 1 + static_cast<int>(devpiano::audio::PianoStyle::standard));
    pianoStyleCombo->addItem(TRANS("Bright"), 1 + static_cast<int>(devpiano::audio::PianoStyle::bright));
    pianoStyleCombo->addItem(TRANS("Warm"), 1 + static_cast<int>(devpiano::audio::PianoStyle::warm));
    pianoStyleCombo->addItem(TRANS("Intimate"), 1 + static_cast<int>(devpiano::audio::PianoStyle::intimate));
    pianoStyleCombo->addItem(TRANS("Vintage"), 1 + static_cast<int>(devpiano::audio::PianoStyle::vintage));
    pianoStyleCombo->addItem(TRANS("NY Steinway D Classical"),
                             1 + static_cast<int>(devpiano::audio::PianoStyle::nySteinwayDClassical));
}

void SettingsComponent::updatePianoStyleFromModel() {
    const juce::ScopedValueSetter<bool> styleGuard(isApplyingStyle, true);
    syncEditingStateFromModel();
}

void SettingsComponent::updatePianoStyleComboFromModel() {
    if (pianoStyleCombo == nullptr || model == nullptr) {
        return;
    }
    const auto currentParams = devpiano::settings::pianoStyleParametersFromView(*model);
    const auto style = devpiano::audio::identifyPianoStyle(currentParams);
    pianoStyleCombo->setSelectedId(1 + static_cast<int>(style), juce::dontSendNotification);
}

void SettingsComponent::applyPianoStyle(devpiano::audio::PianoStyle style) {
    if (model == nullptr || style == devpiano::audio::PianoStyle::custom) {
        return;
    }

    const auto* params = devpiano::audio::getPianoStyleParameters(style);
    if (params == nullptr) {
        return;
    }
    const juce::ScopedValueSetter<bool> styleGuard(isApplyingStyle, true);

    devpiano::settings::applyPianoStyleParametersToView(*model, *params);

    if (lidPositionCombo != nullptr) {
        lidPositionCombo->setSelectedId(1 + static_cast<int>(model->lidPosition), juce::dontSendNotification);
    }
    if (reverbSpaceCombo != nullptr) {
        reverbSpaceCombo->setSelectedId(1 + static_cast<int>(model->reverbSpace), juce::dontSendNotification);
    }
    if (reverbWetSlider != nullptr) {
        reverbWetSlider->setValue(model->reverbWet * 100.0f, juce::dontSendNotification);
    }
    if (stretchTuningToggle != nullptr) {
        stretchTuningToggle->setToggleState(model->stretchTuningEnabled, juce::dontSendNotification);
    }
    if (duplexResonanceSlider != nullptr) {
        duplexResonanceSlider->setValue(model->duplexResonance, juce::dontSendNotification);
    }
    if (feltAgeingSlider != nullptr) {
        feltAgeingSlider->setValue(model->feltAgeingAmount * 100.0f, juce::dontSendNotification);
    }

    editingState.removeListener(this);
    editingState.setProperty("pianoBrightness", model->pianoBrightness, nullptr);
    editingState.setProperty("pianoHammerHardness", model->pianoHammerHardness, nullptr);
    editingState.setProperty("pianoResonance", model->pianoResonance, nullptr);
    editingState.setProperty("stretchTuningEnabled", model->stretchTuningEnabled, nullptr);
    editingState.setProperty("duplexResonance", model->duplexResonance, nullptr);
    editingState.setProperty("lidPosition", 1 + static_cast<int>(model->lidPosition), nullptr);
    editingState.setProperty("feltAgeingAmount", model->feltAgeingAmount, nullptr);
    editingState.setProperty("reverbSpace", 1 + static_cast<int>(model->reverbSpace), nullptr);
    editingState.setProperty("reverbWet", model->reverbWet, nullptr);
    editingState.addListener(this);

    setDirty(true);
    if (onDisplaySettingsChanged) {
        onDisplaySettingsChanged();
    }
}
void SettingsComponent::rebuildTouchCurveCombo() {
    if (touchCurveCombo == nullptr) {
        return;
    }
    touchCurveCombo->clear(juce::dontSendNotification);
    touchCurveCombo->addItem(TRANS("Standard (Linear)"),
                             1 + static_cast<int>(devpiano::input::TouchVelocityCurve::standard));
    touchCurveCombo->addItem(TRANS("Light (Soft Action)"),
                             1 + static_cast<int>(devpiano::input::TouchVelocityCurve::light));
    touchCurveCombo->addItem(TRANS("Heavy (Firm Action)"),
                             1 + static_cast<int>(devpiano::input::TouchVelocityCurve::heavy));
    touchCurveCombo->addItem(TRANS("Wide Dynamic (S-Curve)"),
                             1 + static_cast<int>(devpiano::input::TouchVelocityCurve::wideDynamic));
}
void SettingsComponent::rebuildTemperamentCombo() {
    if (temperamentCombo == nullptr) {
        return;
    }
    temperamentCombo->clear(juce::dontSendNotification);
    temperamentCombo->addItem(TRANS("Equal (12-EDO)"), 1 + static_cast<int>(devpiano::audio::Temperament::equal));
    temperamentCombo->addItem(TRANS("Just Intonation"), 1 + static_cast<int>(devpiano::audio::Temperament::just));
    temperamentCombo->addItem(TRANS("Pythagorean"), 1 + static_cast<int>(devpiano::audio::Temperament::pythagorean));
    temperamentCombo->addItem(TRANS("Meantone (1/4 comma)"),
                              1 + static_cast<int>(devpiano::audio::Temperament::meantone));
    temperamentCombo->addItem(TRANS("Werckmeister III"),
                              1 + static_cast<int>(devpiano::audio::Temperament::werckmeister3));
    temperamentCombo->addItem(TRANS("Kirnberger III"), 1 + static_cast<int>(devpiano::audio::Temperament::kirnberger3));
}
void SettingsComponent::rebuildPerspectiveCombo() {
    if (perspectiveCombo == nullptr) {
        return;
    }
    perspectiveCombo->clear(juce::dontSendNotification);
    perspectiveCombo->addItem(TRANS("Player (Near-field)"),
                              1 + static_cast<int>(devpiano::audio::SoundPerspective::player));
    perspectiveCombo->addItem(TRANS("Audience (Hall Flipped)"),
                              1 + static_cast<int>(devpiano::audio::SoundPerspective::audience));
}

void SettingsComponent::rebuildReverbSpaceCombo() {
    if (reverbSpaceCombo == nullptr) {
        return;
    }
    reverbSpaceCombo->clear(juce::dontSendNotification);
    reverbSpaceCombo->addItem(TRANS("Studio (0.6 s)"), 1 + static_cast<int>(devpiano::audio::ReverbSpace::studio));
    reverbSpaceCombo->addItem(TRANS("Chamber (1.5 s)"), 1 + static_cast<int>(devpiano::audio::ReverbSpace::chamber));
    reverbSpaceCombo->addItem(TRANS("Concert Hall (2.4 s)"),
                              1 + static_cast<int>(devpiano::audio::ReverbSpace::concertHall));
}

void SettingsComponent::refreshTexts() {
    const auto savedViewPos = viewport.getViewPosition();
    buildJiveUi();
    if (viewport.getViewedComponent() != viewHost.getRootComponent()) {
        viewport.setViewedComponent(viewHost.getRootComponent(), false);
    }
    resized();
    updateDiagnostics();
    viewport.setViewPosition(savedViewPos);
    if (onRefreshTexts) {
        onRefreshTexts();
    }
}

void SettingsComponent::paint(juce::Graphics& g) {
    g.fillAll(devpiano::jive::DesignTokens::get().mainBg());
}

void SettingsComponent::resized() {
    viewport.setBounds(getLocalBounds());
    updateContentBounds();
}

void SettingsComponent::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (e.eventComponent != nullptr) {
        if (dynamic_cast<const juce::Slider*>(e.eventComponent) != nullptr
            || e.eventComponent->findParentComponentOfClass<juce::Slider>() != nullptr
            || dynamic_cast<const juce::ComboBox*>(e.eventComponent) != nullptr
            || e.eventComponent->findParentComponentOfClass<juce::ComboBox>() != nullptr
            || dynamic_cast<const juce::TextEditor*>(e.eventComponent) != nullptr) {
            return;
        }
    }
    viewport.useMouseWheelMoveIfNeeded(e, wheel);
}

void SettingsComponent::populateAudioDeviceTypes() {
    if (audioDeviceTypeCombo == nullptr) {
        return;
    }
    audioDeviceTypeCombo->clear(juce::dontSendNotification);
    const auto& types = deviceManager.getAvailableDeviceTypes();
    for (int i = 0; i < types.size(); ++i) {
        audioDeviceTypeCombo->addItem(types[i]->getTypeName(), i + 1);
    }
    const auto currentType = deviceManager.getCurrentAudioDeviceType();
    for (int i = 0; i < types.size(); ++i) {
        if (types[i]->getTypeName() == currentType) {
            audioDeviceTypeCombo->setSelectedId(i + 1, juce::dontSendNotification);
            break;
        }
    }
}

void SettingsComponent::populateAudioOutputDevices() {
    if (audioOutputDeviceCombo == nullptr) {
        return;
    }
    audioOutputDeviceCombo->clear(juce::dontSendNotification);

    auto* currentTypeObj = deviceManager.getCurrentDeviceTypeObject();
    if (currentTypeObj == nullptr) {
        return;
    }

    currentTypeObj->scanForDevices();
    auto deviceNames = currentTypeObj->getDeviceNames(false); // false = output devices

    audioOutputDeviceCombo->addItem("<< " + TRANS("none") + " >>", -1);

    for (int i = 0; i < deviceNames.size(); ++i) {
        audioOutputDeviceCombo->addItem(deviceNames[i], i + 1);
    }

    auto setup = deviceManager.getAudioDeviceSetup();
    if (setup.outputDeviceName.isEmpty()) {
        audioOutputDeviceCombo->setSelectedId(-1, juce::dontSendNotification);
    } else {
        const int index = deviceNames.indexOf(setup.outputDeviceName);
        if (index >= 0) {
            audioOutputDeviceCombo->setSelectedId(index + 1, juce::dontSendNotification);
        } else if (deviceNames.size() > 0) {
            audioOutputDeviceCombo->setSelectedId(1, juce::dontSendNotification);
        }
    }
    populateAudioActiveChannels();
}

void SettingsComponent::populateAudioActiveChannels() {
    if (audioActiveChannelsCombo == nullptr) {
        return;
    }
    audioActiveChannelsCombo->clear(juce::dontSendNotification);

    auto* currentDevice = deviceManager.getCurrentAudioDevice();
    if (currentDevice == nullptr) {
        return;
    }

    auto channelNames = currentDevice->getOutputChannelNames();
    if (channelNames.isEmpty()) {
        audioActiveChannelsCombo->addItem(TRANS("(no audio output channels found)"), -1);
        audioActiveChannelsCombo->setSelectedId(-1, juce::dontSendNotification);
        return;
    }

    // Build stereo pairs (1+2, 3+4, ...)
    int pairId = 1;
    for (int i = 0; i < channelNames.size(); i += 2) {
        juce::String pairName;
        if (i + 1 < channelNames.size()) {
            pairName = channelNames[i].trim() + " + " + channelNames[i + 1].trim();
        } else {
            pairName = channelNames[i].trim();
        }
        audioActiveChannelsCombo->addItem(pairName, pairId);
        ++pairId;
    }

    auto setup = deviceManager.getAudioDeviceSetup();
    int activePairId = 1;
    for (int i = 0; i < channelNames.size(); i += 2) {
        if (setup.outputChannels[i] || (i + 1 < channelNames.size() && setup.outputChannels[i + 1])) {
            activePairId = (i / 2) + 1;
            break;
        }
    }
    audioActiveChannelsCombo->setSelectedId(activePairId, juce::dontSendNotification);
}

void SettingsComponent::populateAudioSampleRates() {
    if (audioSampleRateCombo == nullptr) {
        return;
    }
    audioSampleRateCombo->clear(juce::dontSendNotification);

    auto* currentDevice = deviceManager.getCurrentAudioDevice();
    if (currentDevice == nullptr) {
        return;
    }

    auto rates = currentDevice->getAvailableSampleRates();
    for (auto r : rates) {
        const int intRate = juce::roundToInt(r);
        audioSampleRateCombo->addItem(juce::String(intRate) + " Hz", intRate);
    }

    const int currentRate = juce::roundToInt(currentDevice->getCurrentSampleRate());
    audioSampleRateCombo->setSelectedId(currentRate, juce::dontSendNotification);
}

void SettingsComponent::populateAudioBufferSizes() {
    if (audioBufferSizeCombo == nullptr) {
        return;
    }
    audioBufferSizeCombo->clear(juce::dontSendNotification);

    auto* currentDevice = deviceManager.getCurrentAudioDevice();
    if (currentDevice == nullptr) {
        return;
    }

    const double currentRate
        = currentDevice->getCurrentSampleRate() > 0.0 ? currentDevice->getCurrentSampleRate() : 48000.0;
    auto bufferSizes = currentDevice->getAvailableBufferSizes();

    for (auto bs : bufferSizes) {
        const double ms = static_cast<double>(bs) * 1000.0 / currentRate;
        auto text = juce::String(bs) + " samples (" + juce::String(ms, 1) + " ms)";
        if (bs == 128) {
            text += " " + juce::String::charToString(0x2022) + " " + TRANS("Recommended");
        }
        audioBufferSizeCombo->addItem(text, bs);
    }

    const int currentBs = currentDevice->getCurrentBufferSizeSamples();
    audioBufferSizeCombo->setSelectedId(currentBs, juce::dontSendNotification);
}

void SettingsComponent::updateAsioControlPanelVisibility() {
    const bool isAsio = deviceManager.getCurrentAudioDeviceType().containsIgnoreCase("ASIO");
    viewHost.setVisible("asio-control-panel-row", isAsio);
    viewHost.setProperty("asio-control-panel-row", "height", isAsio ? 28 : 0);
    viewHost.setProperty("asio-control-panel-row", "max-height", isAsio ? 28 : 0);
    viewHost.setProperty("asio-control-panel-row", "margin", isAsio ? "0 0 6 0" : "0 0 0 0");

    if (asioControlPanelButton != nullptr) {
        asioControlPanelButton->setVisible(isAsio);
    }
}

void SettingsComponent::refreshAllAudioControls() {
    if (isUpdatingAudioControls) {
        return;
    }
    const juce::ScopedValueSetter<bool> updatingSetter(isUpdatingAudioControls, true);

    populateAudioDeviceTypes();
    populateAudioOutputDevices();
    populateAudioActiveChannels();
    populateAudioSampleRates();
    populateAudioBufferSizes();
    updateAsioControlPanelVisibility();
}

int SettingsComponent::keySignatureToComboId(int ks) {
    for (int id = 1; id <= 12; ++id) {
        if (comboKeyMapping[static_cast<size_t>(id)] == ks) {
            return id;
        }
    }
    return 1; // default C
}

void SettingsComponent::updateContentBounds() {
    if (viewHost.isValid()) {
        const auto previousViewPos = viewport.getViewPosition();
        const auto availableWidth = viewport.getMaximumVisibleWidth();
        const auto contentWidth = juce::jmax(640, availableWidth);
        // 由 JIVE 按当前宽度重新测量内容自然高度，新增设置行时无需再同步维护固定高度常量。
        viewHost.fitToContent(contentWidth);
        viewport.setViewPosition(previousViewPos);
    }
}

void SettingsComponent::updateFollowKeyTogglesEnablement() {
    const auto enabled = midiTransposeToggle != nullptr && midiTransposeToggle->getToggleState();
    viewHost.setEnabled("channel-follow-key-area", enabled);
    for (int ch = 0; ch < 16; ++ch) {
        if (auto* tb = followKeyToggles[static_cast<size_t>(ch)]) {
            tb->setEnabled(enabled);
        }
    }
}

void SettingsComponent::updateDiagnostics() {
    if (diagnosticsEditor != nullptr) {
        const auto diagnostics = devpiano::audio::buildAudioDeviceDiagnostics(savedStateSnapshot.get(), deviceManager);
        auto summary = diagnostics.detailedSummary;

        const auto logFile = [] {
            if (auto* logger = devpiano::diagnostics::DevPianoLogger::getCurrentDevPianoLogger()) {
                return logger->getLogFile();
            }
            return juce::FileLogger::getSystemLogFileFolder().getChildFile("DevPiano").getChildFile("devpiano.log");
        }();

        summary << "\nLog file: " << logFile.getFullPathName();
        if (logFile.existsAsFile()) {
            summary << " (" << juce::String(logFile.getSize()) << " bytes)";
        } else {
            summary << " (not yet created)";
        }

        diagnosticsEditor->setText(summary, juce::dontSendNotification);
    }
}

void SettingsComponent::changeListenerCallback(juce::ChangeBroadcaster* source) {
    if (source == &deviceManager) {
        dirty = true;
        refreshAllAudioControls();
        updateDiagnostics();
    }
}

bool SettingsComponent::applyDisplayProperty(const juce::Identifier& prop) {
    const auto& propName = prop.toString();
    if (propName == "pianoVoiceCount") {
        const int count = editingState[prop];
        if (devpiano::audio::isSupportedPianoVoiceCount(count)) {
            model->pianoVoiceCount = count;
            return true;
        }
        return false;
    }
    if (propName == "colourMode") {
        model->keyboardDisplay.colourMode = static_cast<devpiano::ui::KeyColourMode>((int)editingState[prop] - 1);
        return true;
    }
    if (propName == "noteDisplay") {
        model->keyboardDisplay.noteDisplay = static_cast<devpiano::ui::NoteDisplayMode>((int)editingState[prop] - 1);
        return true;
    }
    if (propName == "fadeSpeed") {
        model->keyboardDisplay.fadeSpeed
            = devpiano::ui::KeyboardSettings::clampFadeSpeed(static_cast<float>((double)editingState[prop]));
        return true;
    }
    if (propName == "showInstrumentFilter") {
        model->keyboardDisplay.showInstrumentFilter = (bool)editingState[prop];
        return true;
    }
    if (propName == "sustainPolicy") {
        const int id = editingState[prop];
        if (id >= 1 && id <= 2) {
            model->sustainPolicy = static_cast<devpiano::core::SustainPolicy>(id - 1);
            return true;
        }
    }
    const auto applyComboAcoustic = [this](PianoAcousticId id) {
        const auto selectedId = static_cast<int>(editingState[acousticProperty(id)]);
        const auto maxSelectedId = static_cast<int>(acousticMax(id)) + 1;
        if (selectedId < 1 || selectedId > maxSelectedId) {
            return false;
        }
        devpiano::settings::writePianoAcousticValue(*model, id, selectedId - 1);
        return true;
    };

    if (propName == "lidPosition") {
        if (applyComboAcoustic(PianoAcousticId::lidPosition)) {
            updatePianoStyleComboFromModel();
            return true;
        }
    }
    if (propName == "touchVelocityCurve") {
        if (applyComboAcoustic(PianoAcousticId::touchVelocityCurve)) {
            return true;
        }
    }
    if (propName == "temperament") {
        if (applyComboAcoustic(PianoAcousticId::temperament)) {
            return true;
        }
    }
    if (propName == "referencePitchA4") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::referencePitchA4,
                                                    static_cast<double>(editingState[prop]));
        return true;
    }
    if (propName == "soundPerspective") {
        if (applyComboAcoustic(PianoAcousticId::soundPerspective)) {
            return true;
        }
    }
    if (propName == "reverbSpace") {
        if (applyComboAcoustic(PianoAcousticId::reverbSpace)) {
            updatePianoStyleComboFromModel();
            return true;
        }
    }
    if (propName == "reverbWet") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::reverbWet,
                                                    static_cast<double>(editingState[prop]));
        updatePianoStyleComboFromModel();
        return true;
    }
    if (propName == "pedalNoiseLevel") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::pedalNoiseLevel,
                                                    static_cast<double>(editingState[prop]));
        return true;
    }
    if (propName == "feltAgeingAmount") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::feltAgeingAmount,
                                                    static_cast<double>(editingState[prop]));
        updatePianoStyleComboFromModel();
        return true;
    }
    if (propName == "stretchTuningEnabled") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::stretchTuningEnabled,
                                                    static_cast<bool>(editingState[prop]) ? 1.0 : 0.0);
        updatePianoStyleComboFromModel();
        return true;
    }
    if (propName == "duplexResonance") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::duplexResonance,
                                                    static_cast<double>(editingState[prop]));
        updatePianoStyleComboFromModel();
        return true;
    }
    if (propName == "pianoBrightness") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::brightness,
                                                    static_cast<double>(editingState[prop]));
        updatePianoStyleComboFromModel();
        return true;
    }
    if (propName == "pianoHammerHardness") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::hammerHardness,
                                                    static_cast<double>(editingState[prop]));
        updatePianoStyleComboFromModel();
        return true;
    }
    if (propName == "pianoResonance") {
        devpiano::settings::writePianoAcousticValue(*model, PianoAcousticId::resonance,
                                                    static_cast<double>(editingState[prop]));
        updatePianoStyleComboFromModel();
        return true;
    }
    return false;
}

bool SettingsComponent::applyMidiProperty(const juce::Identifier& prop) {
    const auto& propName = prop.toString();
    if (propName == "keySignature") {
        model->keySignature = (int)editingState[prop];
        return true;
    }
    if (propName == "midiTranspose") {
        model->midiTranspose = (bool)editingState[prop];
        updateFollowKeyTogglesEnablement();
        return true;
    }
    if (propName.startsWith("followKey_")) {
        const auto chIdx = propName.substring(10).getIntValue();
        if (chIdx >= 0 && chIdx < 16) {
            model->channelMatrix.channels[static_cast<size_t>(chIdx)].followKey = (bool)editingState[prop];
            return true;
        }
    }
    return false;
}

void SettingsComponent::valueTreePropertyChanged(juce::ValueTree& tree, const juce::Identifier& prop) {
    if (tree != editingState || model == nullptr) {
        return;
    }

    if (prop == juce::Identifier("languageCode")) {
        model->languageCode = editingState[prop].toString();
        if (onLanguageChanged) {
            onLanguageChanged(model->languageCode);
        }
        refreshTexts();
        return;
    }

    const bool handled = applyDisplayProperty(prop) || applyMidiProperty(prop);
    if (!handled) {
        return;
    }

    setDirty(true);
    if (onDisplaySettingsChanged) {
        onDisplaySettingsChanged();
    }
}
