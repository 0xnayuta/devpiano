#pragma once

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

class AudioEngine;
class CustomKeyboard;
class KeyboardMidiMapper;
struct SettingsModel;

namespace devpiano::recording {
class RecordingEngine;
}

namespace devpiano::layout {

// Narrow surface used by PresetFlowSupport for UI/model updates.
class PresetFlowHost {
public:
    virtual ~PresetFlowHost() = default;

    [[nodiscard]] virtual SettingsModel& getSettingsModel() = 0;
    [[nodiscard]] virtual AudioEngine& getAudioEngine() = 0;
    [[nodiscard]] virtual devpiano::recording::RecordingEngine& getRecordingEngine() = 0;
    [[nodiscard]] virtual KeyboardMidiMapper& getKeyboardMidiMapper() = 0;
    [[nodiscard]] virtual CustomKeyboard& getCustomKeyboard() = 0;
    [[nodiscard]] virtual juce::Component& getUiComponent() = 0;
    [[nodiscard]] virtual juce::String getSelectedPresetId() const = 0;
    virtual void reconfigureChannelMapper(bool publishAudio = true) = 0;
    virtual void saveSettingsSoon() = 0;
    virtual void showStatusMessage(const juce::String& text, int timeoutMs) = 0;
    virtual void syncUiFromSettings(bool publishPerformanceEvents = true) = 0;
};

} // namespace devpiano::layout
