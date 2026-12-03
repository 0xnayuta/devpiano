#pragma once

#include <array>
#include <cstdint>
#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

#include "Core/MusicTheory.h"
namespace devpiano::ui {

using devpiano::core::doReMiNames;
using devpiano::core::getContrastingTextColour;
using devpiano::core::getNoteDisplayName;
using devpiano::core::getPitchClassHarmonyColour;
using devpiano::core::isWhiteKey;
using devpiano::core::NoteDisplayMode;
using devpiano::core::noteLetterNames;
using devpiano::core::pitchClassHarmonyHues;
using devpiano::core::whiteKeyIndexForNote;
using devpiano::core::whiteKeysPerOctave;

// ============================================================================
// Keyboard rendering enums and data types
// ============================================================================

// Per-key colouring mode
enum class KeyColourMode : uint8_t {
    classic = 0, // warm orange hue
    channel = 1, // 16-channel hue palette
    velocity = 2, // green-red velocity gradient
    harmony = 3, // 12-TET pitch-class chromatic harmony palette
};
// Per-key geometry rebuilt from the keyboard layout. It carries no animation
// state, so rebuilding it on resize cannot reset a pressed key.
struct KeyGeometry {
    int midiNote = -1;
    juce::Rectangle<float> bounds;
    juce::String keyLabel; // computer-key binding label ("A", "S", …)
    bool isWhite = false;
};

// Per-key animation state, indexed by MIDI note. Kept separate from geometry
// so layout rebuilds never touch the press/fade animation.
struct KeyVisualState {
    float fade = 0.0f; // [0, 1], decays when key not pressed
    juce::Colour colour1 { 0x00000000 };
};

// 虚拟钢琴键多行标签的布局结果：容量内显示全部绑定，
// 超出时保留一行给 "+N" 折叠提示；totalLines 始终不超过可用高度。
struct StackedKeyLabelLayout {
    int visibleBindings = 0;
    int overflowBindings = 0;
    int totalLines = 0;
};

[[nodiscard]] inline StackedKeyLabelLayout computeStackedKeyLabelLayout(int bindingCount, float areaHeight,
                                                                        float lineHeight) noexcept {
    if (bindingCount <= 0 || areaHeight <= 0.0f || lineHeight <= 0.0f) {
        return {};
    }
    const auto maxLines = juce::jmax(1, static_cast<int>(areaHeight / lineHeight));
    if (bindingCount <= maxLines) {
        return { bindingCount, 0, bindingCount };
    }
    if (maxLines == 1) {
        // 极端窄高比下没有独立行可放折叠提示，退回把计数附在唯一标签上。
        return { 1, bindingCount - 1, 1 };
    }
    const auto visible = maxLines - 1;
    return { visible, bindingCount - visible, maxLines };
}

// Keyboard display settings (persisted via SettingsModel)
struct KeyboardSettings {
    static constexpr float kMinFadeSpeed = 0.50f;
    static constexpr float kMaxFadeSpeed = 0.99f;
    [[nodiscard]] static float clampFadeSpeed(float speed) noexcept {
        return juce::jlimit(kMinFadeSpeed, kMaxFadeSpeed, speed);
    }

    int lowNote = 21;
    int highNote = 108;
    float keyWidth = 21.5f;

    KeyColourMode colourMode = KeyColourMode::classic;
    NoteDisplayMode noteDisplay = NoteDisplayMode::doReMi;

    float fadeSpeed = 0.92f; // per-tick fade decay factor
    float previewAlpha = 0.0f; // fade floor after release
    int keySignature = 0; // semitone offset for fixedDo / noteName
    int baseOctave = 4; // reference octave for note names

    // Per-key custom colour (transparent = not set, use colourMode instead)
    std::array<juce::Colour, 128> customKeyColours;

    // Per-key custom label (empty = not set, use binding displayText or note name)
    std::array<juce::String, 128> customKeyLabels;
};

} // namespace devpiano::ui
