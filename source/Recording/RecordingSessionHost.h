#pragma once

#include <functional>
#include <juce_core/juce_core.h>

#include "Audio/RuntimeAudioConfig.h"
#include "UI/RecordingTypes.h"

#include <juce_gui_basics/juce_gui_basics.h>

class KeyboardMidiMapper;

namespace devpiano::layout {
class PresetFlowSupport;
}

namespace devpiano::recording {

// Narrow UI/device-rebuild surface used by RecordingSessionController.
class RecordingSessionHost {
public:
    virtual ~RecordingSessionHost() = default;

    virtual void updateMetronomeUi() = 0;
    virtual void showStatusMessage(const juce::String& text, int timeoutMs) = 0;
    virtual void restoreKeyboardFocus() = 0;
    virtual void saveSettingsSoon() = 0;
    virtual void
    runPluginActionWithAudioDeviceRebuild(const std::function<void(const devpiano::audio::RuntimeAudioConfig&)>& action)
        = 0;
    virtual void runPluginActionWithAudioDeviceRebuild(const std::function<void()>& action) = 0;
    virtual void setControlsPlaybackSpeed(double speed) = 0;
    virtual void setRecordingControlsState(devpiano::ui::RecordingControlsState state) = 0;
    [[nodiscard]] virtual juce::Component& getUiComponent() = 0;
    [[nodiscard]] virtual double getCurrentRuntimeSampleRate() const = 0;
    [[nodiscard]] virtual int getCurrentRuntimeBlockSize() const = 0;
    [[nodiscard]] virtual KeyboardMidiMapper& getKeyboardMidiMapper() = 0;
    [[nodiscard]] virtual devpiano::layout::PresetFlowSupport& getPresetFlowSupport() = 0;
};

} // namespace devpiano::recording
