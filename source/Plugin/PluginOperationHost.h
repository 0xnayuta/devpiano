#pragma once

#include <functional>
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Audio/RuntimeAudioConfig.h"

namespace devpiano::plugin {

// Narrow UI/persistence surface used by PluginOperationController. Keeping the
// controller on this interface prevents it from reaching back into the whole
// MainComponent for unrelated state.
class PluginOperationHost {
public:
    virtual ~PluginOperationHost() = default;

    virtual void finishPluginUiAction(bool shouldSaveSettings) = 0;
    virtual void setPluginPathText(const juce::String& text) = 0;
    [[nodiscard]] virtual juce::String getPluginPathText() const = 0;
    [[nodiscard]] virtual juce::String getSelectedPluginIdentifier() const = 0;
    virtual void persistSettingsModelSnapshot() = 0;
    virtual void refreshReadOnlyUiStateFromCurrentSnapshot() = 0;
    virtual void
    runPluginActionWithAudioDeviceRebuild(const std::function<void(const devpiano::audio::RuntimeAudioConfig&)>& action)
        = 0;
    virtual void runPluginActionWithAudioDeviceRebuild(const std::function<void()>& action) = 0;

    // Async editor callbacks need a Component lifetime token and a way to close
    // the controller-owned editor without exposing MainComponent itself.
    [[nodiscard]] virtual juce::Component& getUiComponent() = 0;
    virtual void closePluginEditorWindowForAsyncClose() = 0;
    virtual void requestPluginEditorWindowClosedAsync() = 0;
};

} // namespace devpiano::plugin
