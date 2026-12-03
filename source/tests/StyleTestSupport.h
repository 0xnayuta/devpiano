#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Locale/LocaleManager.h"
#include "TestHelpers.h"
#include "UI/ComboSelection.h"
#include "UI/DevPianoLookAndFeel.h"
#include "UI/PluginPanelLayout.h"
#include "UI/QwertyComponent.h"
#include "UI/ViewHost.h"
#include "UI/jive/DesignTokens.h"
#include "UI/jive/JiveUtils.h"
#include "UI/jive/LayoutModel.h"
#include "UI/jive/StyleCatalog.h"
#include "UI/native/StatusBarMidiDot.h"
#include "UI/native/TimelineBar.h"

#include "UI/jive/core/jive_layouts.h"
#include "UI/jive/core/style/jive_BackgroundCanvas.h"

// =============================================================================
// StyleTestSupport: shared JIVE test fixture helpers.
//
// StyleCatalog once stored plain juce::DynamicObject style values as raw
// vars, which jive::VariantConverter<jive::Object::Ptr> rejects (jassert +
// nullptr) -- so no styles ever applied and text stayed invisible (black on
// dark). These tests lock in the fix: StyleCatalog emits owned jive::Object
// style values, and interpretation must yield styled components.
//
// Self-contained style rules are used (no cwd dependence in tests).
// =============================================================================

namespace {

// Registers all component types needed for full root layout.
void registerRootComponentFactory(::jive::Interpreter& interpreter) {
    auto& factory = interpreter.getComponentFactory();
    factory.set("SettingsButton",
                [] { return std::make_unique<juce::DrawableButton>("s", juce::DrawableButton::ImageFitted); });
    factory.set("PathEditor", [] { return std::make_unique<juce::TextEditor>(); });
    factory.set("ListEditor", [] { return std::make_unique<juce::TextEditor>(); });
    factory.set("DevKnob", [] { return std::make_unique<juce::Slider>(); });
    factory.set("SpeedSlider", [] {
        auto slider = std::make_unique<juce::Slider>();
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        return slider;
    });
    factory.set("AdsrCurve", [] { return std::make_unique<juce::Component>(); });
    factory.set("TimelineBar", [] { return std::make_unique<TimelineBar>(); });
    for (const char* type : { "RecordButton", "PlayButton", "StopButton", "BackButton" }) {
        factory.set(type, [] { return std::make_unique<juce::TextButton>(); });
    }
    factory.set("CustomKeyboard", [] {
        auto viewport = std::make_unique<juce::Viewport>();
        viewport->setScrollBarsShown(false, true, false, true);
        auto keyboard = std::make_unique<jive::TextComponent>();
        viewport->setViewedComponent(keyboard.release(), true);
        return viewport;
    });
    factory.set("StatusBarMidiDot", [] { return std::make_unique<juce::Component>(); });
    factory.set("QwertyVisualizer", [] { return std::make_unique<devpiano::ui::QwertyComponent>(); });
}

// Locates the actual style_sheets.json in the repository: prefers __FILE__ relative path (TEST-014),
// falling back to CWD / executable directory traversal for legacy environments.
[[maybe_unused]] juce::File findShippedStyleSheet() {
    return devpiano::test::findRepoRoot().getChildFile("source/UI/jive/style_sheets.json");
}
using devpiano::ui::jive::findNodeById;
} // namespace
