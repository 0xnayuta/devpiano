#include "SettingsWindowManager.h"

#include "MainComponent.h"
#include "Settings/SettingsComponent.h"
#include "UI/CustomKeyboard.h"
#include "UI/DevPianoLookAndFeel.h"
#include "UI/WindowIconUtils.h"
#include "UI/jive/DesignTokens.h"

#include <cstdint>

namespace devpiano::settings {
namespace {

class SettingsDialogWindow final : public juce::DialogWindow {
public:
    SettingsDialogWindow(const juce::String& title, juce::Colour background, std::function<void()> onClose)
        : juce::DialogWindow(title, background, true, false)
        , closeCallback(std::move(onClose)) {
    }

    void closeButtonPressed() override {
        if (closeCallback) {
            closeCallback();
        }
    }

    bool escapeKeyPressed() override {
        closeButtonPressed();
        return true;
    }

private:
    std::function<void()> closeCallback;
};
} // namespace

struct SettingsWindowManager::State {
    std::unique_ptr<juce::DialogWindow> window;
    std::function<void()> onSaveRequested;
    std::function<void()> onClosed;
    bool closePending = false;
    std::uint64_t windowSerial = 0;
};

SettingsWindowManager::SettingsWindowManager()
    : state(std::make_shared<State>()) {
}

SettingsWindowManager::~SettingsWindowManager() {
    if (state->window != nullptr) {
        state->window->setVisible(false);
    }

    state->window.reset();
}

void SettingsWindowManager::show(ShowOptions options) {
    if (isOpen()) {
        // 取消已经排队的旧关闭：同一窗口重新显示后，旧 lambda 不得再隐藏它。
        ++state->windowSerial;
        state->closePending = false;
        state->window->toFront(true);
        return;
    }

    state->onSaveRequested = std::move(options.onSaveRequested);
    state->onClosed = std::move(options.onClosed);
    state->closePending = false;
    ++state->windowSerial;

    auto closeWindow = [this, weakState = std::weak_ptr<State>(state)] {
        if (auto lockedState = weakState.lock()) {
            if (lockedState->window == nullptr || lockedState->closePending) {
                return;
            }

            if (auto* content = dynamic_cast<SettingsComponent*>(
                    lockedState->window != nullptr ? lockedState->window->getContentComponent() : nullptr)) {
                if (content->isDirty() && lockedState->onSaveRequested) {
                    lockedState->onSaveRequested();
                }
            }

            closeAsync();
        }
    };

    auto content = std::make_unique<SettingsComponent>(options.deviceManager, options.savedAudioDeviceState,
                                                       options.displaySettingsModel);
    auto* contentPtr = content.get();

    contentPtr->onSaveRequested = [this, weakState = std::weak_ptr<State>(state)] {
        if (auto lockedState = weakState.lock()) {
            if (lockedState->window == nullptr || lockedState->closePending) {
                return;
            }

            if (lockedState->onSaveRequested) {
                lockedState->onSaveRequested();
            }

            closeAsync();
        }
    };

    contentPtr->onDisplaySettingsChanged = options.onDisplaySettingsChanged;
    contentPtr->onLanguageChanged = options.onLanguageChanged;

    contentPtr->onRefreshTexts = [weakState = std::weak_ptr<State>(state)] {
        if (auto locked = weakState.lock()) {
            if (locked->window) {
                locked->window->setName(TRANS("Audio Settings"));
            }
        }
    };

    state->window = std::make_unique<SettingsDialogWindow>(TRANS("Audio Settings"),
                                                           devpiano::jive::DesignTokens::get().mainBg(), closeWindow);
    state->window->setLookAndFeel(&options.parent.getLookAndFeel());
    state->window->setUsingNativeTitleBar(true);
    state->window->setContentOwned(content.release(), true);
    state->window->setResizable(false, false);
    state->window->centreAroundComponent(&options.parent, 700, 720);
    state->window->addToDesktop(state->window->getDesktopWindowStyleFlags());
    devpiano::ui::applyAppWindowIcon(*state->window);
    state->window->setVisible(true);
    state->window->toFront(true);
}

bool SettingsWindowManager::isDirty() const {
    if (auto* settingsContent = getSettingsContent()) {
        return settingsContent->isDirty();
    }

    return false;
}

bool SettingsWindowManager::isOpen() const {
    return state->window != nullptr && state->window->isShowing();
}

void SettingsWindowManager::close() {
    if (state->window == nullptr || state->closePending) {
        return;
    }

    if (isDirty() && state->onSaveRequested) {
        state->onSaveRequested();
    }

    closeAsync();
}

void SettingsWindowManager::closeAsync() {
    if (state->window == nullptr || state->closePending) {
        return;
    }

    state->closePending = true;
    const auto closingSerial = state->windowSerial;

    auto weakState = std::weak_ptr<State>(state);
    juce::MessageManager::callAsync([weakState, closingSerial] {
        if (auto lockedState = weakState.lock()) {
            if (lockedState->window == nullptr || lockedState->windowSerial != closingSerial) {
                return;
            }

            lockedState->window->setVisible(false);
            lockedState->window.reset();
            lockedState->closePending = false;

            if (lockedState->onClosed) {
                lockedState->onClosed();
            }
        }
    });
}

void SettingsWindowManager::saveAndClose() {
    if (state->window == nullptr || state->closePending) {
        return;
    }

    if (state->onSaveRequested) {
        state->onSaveRequested();
    }

    closeAsync();
}

SettingsComponent* SettingsWindowManager::getSettingsContent() const {
    if (state->window == nullptr) {
        return nullptr;
    }

    return dynamic_cast<SettingsComponent*>(state->window->getContentComponent());
}

void SettingsWindowManager::refreshAcousticControls() {
    if (auto* content = getSettingsContent()) {
        content->updatePianoStyleFromModel();
    }
}

void SettingsWindowManager::refreshPerformanceRoutingHint(const juce::String& hint) {
    if (auto* content = getSettingsContent()) {
        content->setPerformanceRoutingHint(hint);
    }
}

void SettingsWindowManager::showFor(MainComponent& owner) {
    auto onDisplaySettingsChanged = [safe = juce::Component::SafePointer<MainComponent>(&owner),
                                     lastAppliedMetronomeEnabled = owner.appSettings.metronomeEnabled]() mutable {
        if (safe == nullptr) {
            return;
        }

        const auto metronomeSettingChanged = safe->appSettings.metronomeEnabled != lastAppliedMetronomeEnabled;
        lastAppliedMetronomeEnabled = safe->appSettings.metronomeEnabled;
        auto kbs = safe->appSettings.getKeyboardDisplaySettingsView();
        safe->resized();
        safe->getCustomKeyboard().setKeyboardSettings(makeKeyboardSettings(kbs, safe->appSettings.keySignature));
        safe->setInstrumentFilterVisible(kbs.showInstrumentFilter);
        safe->reconfigureChannelMapper();
        safe->keyboardMidiMapper.setPartitionMode(safe->appSettings.partitionMode);
        if (safe->keyboardMidiMapper.getLayout().regionA != safe->appSettings.regionA
            || safe->keyboardMidiMapper.getLayout().regionB != safe->appSettings.regionB) {
            auto layout = safe->keyboardMidiMapper.getLayout();
            layout.regionA = safe->appSettings.regionA;
            layout.regionB = safe->appSettings.regionB;
            safe->keyboardMidiMapper.setLayout(std::move(layout), false);
        }
        safe->audioEngine.setPianoVoiceCount(safe->appSettings.pianoVoiceCount);
        safe->audioEngine.setInstrumentLayers(safe->appSettings.layers);
        safe->setControlsPianoValues(safe->appSettings.builtinTone, safe->appSettings.pianoBrightness,
                                     safe->appSettings.pianoHammerHardness, safe->appSettings.pianoResonance);
        safe->audioEngine.setPianoParameters(safe->appSettings.pianoBrightness, safe->appSettings.pianoHammerHardness,
                                             safe->appSettings.pianoResonance);
        (void)safe->audioEngine.setHammerVoicing(safe->appSettings.hammerVoicing);
        safe->audioEngine.setPianoTuning(safe->appSettings.stretchTuningEnabled, safe->appSettings.duplexResonance);
        safe->audioEngine.setLidPosition(static_cast<AudioEngine::LidPosition>(safe->appSettings.lidPosition));
        safe->keyboardMidiMapper.setTouchVelocityCurve(safe->appSettings.touchVelocityCurve);
        safe->audioEngine.setTemperament(safe->appSettings.temperament);
        safe->audioEngine.setReferencePitchA4(safe->appSettings.referencePitchA4);
        safe->audioEngine.setSoundPerspective(safe->appSettings.soundPerspective);
        safe->audioEngine.setReverbSpace(safe->appSettings.reverbSpace);
        safe->audioEngine.setReverbWet(safe->appSettings.reverbWet);
        safe->audioEngine.setPedalNoiseLevel(safe->appSettings.pedalNoiseLevel);
        safe->audioEngine.setFeltAgeingAmount(safe->appSettings.feltAgeingAmount);
        safe->audioEngine.setSustainPolicy(safe->appSettings.sustainPolicy);
        safe->keyboardMidiMapper.setSustainPolicy(safe->appSettings.sustainPolicy);
        safe->updateQwertyVisualizer();
        safe->keyboardMidiMapper.setCadenceDynamicsEnabled(safe->appSettings.cadenceDynamicsEnabled);
        safe->keyboardMidiMapper.setVelocityHumanizerEnabled(safe->appSettings.velocityHumanizeAmount > 0.0001f);
        safe->keyboardMidiMapper.setVelocityHumanizeAmount(safe->appSettings.velocityHumanizeAmount);
        safe->keyboardMidiMapper.setBaseVelocityBias(safe->appSettings.baseVelocityBias);
        if (metronomeSettingChanged) {
            safe->audioEngine.setMetronomeEnabled(safe->appSettings.metronomeEnabled);
        }
        safe->audioEngine.setMetronomeBpm(safe->appSettings.metronomeBpm);
        safe->audioEngine.setMetronomeTimeSignature(safe->appSettings.metronomeTimeSignature);
        safe->audioEngine.setMetronomeVolume(safe->appSettings.metronomeVolume);
        safe->updateMetronomeUi();
    };
    show({ .parent = owner,
           .deviceManager = owner.deviceManager,
           .savedAudioDeviceState = owner.appSettings.audioDeviceState.get(),
           .displaySettingsModel = &owner.appSettings,
           .onSaveRequested =
               [safe = juce::Component::SafePointer<MainComponent>(&owner)] {
                   if (safe != nullptr) {
                       safe->saveSettingsNow();
                   }
               },
           .onClosed =
               [safe = juce::Component::SafePointer<MainComponent>(&owner)] {
                   if (safe != nullptr) {
                       safe->reconcileHeldPerformanceInput();
                       safe->restoreKeyboardFocus();
                   }
               },
           .onDisplaySettingsChanged = std::move(onDisplaySettingsChanged),
           .onLanguageChanged =
               [safe = juce::Component::SafePointer<MainComponent>(&owner)](const juce::String& code) {
                   if (safe != nullptr) {
                       safe->appSettings.languageCode = code;
                       safe->applyLanguage(code);
                       safe->saveSettingsSoon();
                   }
               } });
    owner.updateQwertyVisualizer();
}
} // namespace devpiano::settings
