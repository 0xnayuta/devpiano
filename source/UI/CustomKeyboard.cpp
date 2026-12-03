#include "UI/CustomKeyboard.h"
#include "DevPianoLookAndFeel.h"
#include "UI/jive/DesignTokens.h"

#include <cmath>

// ============================================================================
// Helpers
// ============================================================================

namespace {

// Colour helpers (classic mode: warm orange)
juce::Colour classicColourTop(float fade) {
    auto s = 0.3f + 0.7f * fade;
    return juce::Colour::fromHSV(27.0f / 360.0f, s, 1.0f, fade);
}

// Channel colour mode: 16 predefined hues
constexpr float channelHues[16] = { 30, 10, 350, 330, 310, 290, 270, 210, 190, 170, 150, 130, 110, 90, 70, 50 };

// Velocity colour mode: green (h=64) → red (h=0)
float velocityHue(float velocity) {
    return (1.0f - juce::jlimit(0.0f, 1.0f, velocity)) * 64.0f;
}

// Fade threshold below which we consider the key fully settled
constexpr float fadeEpsilon = 0.001f;

// Animation interval (~30 fps)
constexpr int timerIntervalMs = 33;

// Default size for the component
constexpr int defaultHeight = 138;
constexpr float whiteKeyLengthRatio = 6.4f;
constexpr float blackKeyWidthRatio = 0.58f;
constexpr float blackKeyLengthRatio = 0.63f;

// Map each black-key semitone to the MIDI note of the white key immediately
// to its left.  Indexed by (semitone % 12).  -1 = not a black key.
//  C# (1) → C (0),  D# (3) → D (2),  F# (6) → F (5),
//  G# (8) → G (7),  A# (10) → A (9)
constexpr int blackKeyLeftWhiteNote[12] = { -1, 0, -1, 2, -1, -1, 5, -1, 7, -1, 9, -1 };

int countWhiteKeysInRange(int rangeLow, int rangeHigh) {
    int count = 0;
    for (int n = rangeLow; n <= rangeHigh; ++n) {
        if (devpiano::ui::isWhiteKey(n)) {
            ++count;
        }
    }
    return count;
}

void layoutWhiteKeys(std::vector<devpiano::ui::KeyGeometry>& keys, int rangeLow, int rangeHigh, float keybedOffsetX,
                     float keybedOffsetY, float whiteKeyWidth, float whiteKeyHeight) {
    int whiteIdx = 0;
    for (int n = rangeLow; n <= rangeHigh; ++n) {
        if (!devpiano::ui::isWhiteKey(n)) {
            continue;
        }

        devpiano::ui::KeyGeometry k;
        k.midiNote = n;
        k.isWhite = true;
        k.bounds = { keybedOffsetX + whiteKeyWidth * static_cast<float>(whiteIdx), keybedOffsetY, whiteKeyWidth,
                     whiteKeyHeight };
        keys.push_back(k);
        ++whiteIdx;
    }
}

void layoutBlackKeys(std::vector<devpiano::ui::KeyGeometry>& keys, int rangeLow, int rangeHigh, float blackKeyWidth,
                     float blackKeyHeight, float keybedOffsetY) {
    for (int n = rangeLow; n <= rangeHigh; ++n) {
        if (devpiano::ui::isWhiteKey(n) || n <= 0 || n > 127) {
            continue;
        }

        const auto semi = n % 12;
        const auto leftWhiteNote = blackKeyLeftWhiteNote[semi];
        if (leftWhiteNote < 0) {
            continue;
        }

        const auto octaveBase = n - semi;
        const auto leftWhiteMidi = octaveBase + leftWhiteNote;

        int whiteVecIdx = 0;
        for (int m = rangeLow; m <= leftWhiteMidi; ++m) {
            if (devpiano::ui::isWhiteKey(m)) {
                ++whiteVecIdx;
            }
        }

        const auto idx = static_cast<std::size_t>(whiteVecIdx - 1);
        if (whiteVecIdx > 0 && idx < keys.size()) {
            const auto leftX = keys[idx].bounds.getX();
            const auto leftWidth = keys[idx].bounds.getWidth();
            const auto centreX = leftX + leftWidth;

            devpiano::ui::KeyGeometry k;
            k.midiNote = n;
            k.isWhite = false;
            k.bounds = { centreX - blackKeyWidth * 0.5f, keybedOffsetY, blackKeyWidth, blackKeyHeight };
            keys.push_back(k);
        }
    }
}

devpiano::ui::KeyGeometry* findKeyGeometry(std::vector<devpiano::ui::KeyGeometry>& keys, int midiNote) {
    for (auto& key : keys) {
        if (key.midiNote == midiNote) {
            return &key;
        }
    }
    return nullptr;
}

// 数字小键盘绑定 "Num 1" 在 21.5 px 键宽下无法完整显示；
// 虚拟键盘改用 "N1" 紧凑记号，完整文本仍由 QWERTY 看板展示。
juce::String compactPianoKeyLabel(const juce::String& label) {
    return label.startsWith("Num ") ? juce::String("N") + label.substring(4) : label;
}

void drawStackedPianoKeyLabel(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                              float lineHeight) {
    auto lines = juce::StringArray::fromLines(text);
    lines.removeEmptyStrings();
    if (lines.isEmpty()) {
        return;
    }

    // 按标签区域高度决定可显示行数；容量内全部显示，超出时保留最后一行
    // 作为独立 "+N" 折叠提示，避免读成 "K+1" 这样的键名。
    const auto layout = devpiano::ui::computeStackedKeyLabelLayout(lines.size(), area.getHeight(), lineHeight);
    if (layout.totalLines <= 0) {
        return;
    }
    const auto blockHeight = lineHeight * static_cast<float>(layout.totalLines);
    auto y = area.getY() + (area.getHeight() - blockHeight) * 0.5f;
    const auto inlineOverflow = layout.overflowBindings > 0 && layout.totalLines == layout.visibleBindings;
    for (int i = 0; i < layout.visibleBindings; ++i) {
        auto label = compactPianoKeyLabel(lines[i]);
        if (inlineOverflow && i == layout.visibleBindings - 1) {
            // 极端窄高比下没有独立行可放折叠提示，只能附在末行。
            label << "+" << juce::String(layout.overflowBindings);
        }
        g.drawText(label, juce::Rectangle<float>(area.getX(), y, area.getWidth(), lineHeight),
                   juce::Justification::centred, false);
        y += lineHeight;
    }
    if (layout.overflowBindings > 0 && !inlineOverflow) {
        g.drawText(juce::String("+") + juce::String(layout.overflowBindings),
                   juce::Rectangle<float>(area.getX(), y, area.getWidth(), lineHeight), juce::Justification::centred,
                   false);
    }
}

void drawWhiteKeyLabel(juce::Graphics& g, const devpiano::ui::KeyGeometry& k, float fade,
                       const juce::String& customLabel, const devpiano::ui::KeyboardSettings& settings) {
    const auto fontH = static_cast<float>(juce::jlimit(9, 13, static_cast<int>(settings.keyWidth * 0.42f)));
    g.setFont(devpiano::jive::DesignTokens::getUnifiedUiFont(fontH));

    // Adaptive text color for high contrast against cyan glow
    const auto labelColor = (fade > 0.45f) ? juce::Colour(0xFF0C2B38) : juce::Colour(0xFF606674);
    g.setColour(labelColor);

    if (customLabel.isNotEmpty()) {
        const auto area = k.bounds.withTrimmedTop(k.bounds.getHeight() * 0.65f).reduced(1, 3);
        g.drawText(customLabel, area, juce::Justification::centred, false);
    } else if (k.keyLabel.isNotEmpty()) {
        const auto area = k.bounds.withTrimmedTop(k.bounds.getHeight() * 0.65f).reduced(1, 2);
        drawStackedPianoKeyLabel(g, k.keyLabel, area, fontH * 1.15f);
    } else if (k.midiNote >= 0) {
        const auto name = devpiano::ui::getNoteDisplayName(k.midiNote, settings.noteDisplay, settings.keySignature);
        const auto plusPos = name.indexOfChar('+');
        const auto minusPos = name.indexOfChar('-');
        const auto splitPos = (plusPos >= 0) ? plusPos : minusPos;

        if (splitPos > 0) {
            const auto topLine = name.substring(0, splitPos);
            const auto bottomLine = name.substring(splitPos);
            const auto area = k.bounds.withTrimmedTop(k.bounds.getHeight() * 0.65f).reduced(1, 2);
            const auto lineH = fontH * 1.15f;
            const auto topArea = area.withHeight(lineH).translated(0, (area.getHeight() - lineH * 2.0f) * 0.5f);
            const auto bottomArea = topArea.translated(0, lineH);
            g.drawText(topLine, topArea, juce::Justification::centred, false);
            g.drawText(bottomLine, bottomArea, juce::Justification::centred, false);
        } else {
            const auto area = k.bounds.withTrimmedTop(k.bounds.getHeight() * 0.65f).reduced(1, 3);
            g.drawText(name, area, juce::Justification::centred, false);
        }
    }
}

void drawBlackKeyLabel(juce::Graphics& g, const devpiano::ui::KeyGeometry& k, const juce::String& customLabel,
                       const devpiano::ui::KeyboardSettings& settings) {
    if (customLabel.isEmpty() && k.keyLabel.isEmpty()) {
        return;
    }

    const auto bkFontH = static_cast<float>(juce::jmin(10, static_cast<int>(settings.keyWidth * 0.38f)));
    g.setFont(devpiano::jive::DesignTokens::getUnifiedUiFont(bkFontH));
    g.setColour(juce::Colour(0xFFD4D8E0));
    const auto area = k.bounds.withTrimmedBottom(k.bounds.getHeight() * 0.4f).reduced(0, 2);
    if (customLabel.isNotEmpty()) {
        g.drawText(customLabel, area, juce::Justification::centred, false);
    } else {
        drawStackedPianoKeyLabel(g, k.keyLabel, area, bkFontH * 1.15f);
    }
}

bool isNoteHeldOnAnyChannel(const juce::MidiKeyboardState& keyboardState, int midiNote) {
    for (int ch = 1; ch <= 16; ++ch) {
        if (keyboardState.isNoteOn(ch, midiNote)) {
            return true;
        }
    }
    return false;
}

juce::Colour computeKeyActiveColour(int midiNote, std::size_t customizationIndex, float fade,
                                    const devpiano::ui::KeyboardSettings& settings,
                                    const std::array<std::atomic<uint8_t>, 128>& perKeyChannel,
                                    const std::array<juce::Atomic<float>, 128>& perKeyVelocity) {
    const auto customColour = settings.customKeyColours[customizationIndex];
    if (!customColour.isTransparent()) {
        return customColour.withAlpha(fade);
    }

    switch (settings.colourMode) {
    case devpiano::ui::KeyColourMode::channel:
        if (midiNote >= 0 && midiNote < 128) {
            const auto idx = static_cast<std::size_t>(midiNote);
            const auto ch = perKeyChannel[idx].load() % 16;
            return juce::Colour::fromHSV(channelHues[ch] / 360.0f, 0.7f, 1.0f, fade);
        }
        break;

    case devpiano::ui::KeyColourMode::velocity:
        if (midiNote >= 0 && midiNote < 128) {
            const auto idx = static_cast<std::size_t>(midiNote);
            const auto h = velocityHue(perKeyVelocity[idx].get());
            return juce::Colour::fromHSV(h / 360.0f, 0.7f, 1.0f, fade);
        }
        break;

    case devpiano::ui::KeyColourMode::harmony:
        if (midiNote >= 0 && midiNote < 128) {
            return devpiano::core::getPitchClassHarmonyColour(midiNote, 0.85f, 1.0f, fade);
        }
        break;

    case devpiano::ui::KeyColourMode::classic:
    default:
        return classicColourTop(fade);
    }

    return classicColourTop(fade);
}

} // namespace

// ============================================================================
// Construction
// ============================================================================

CustomKeyboard::CustomKeyboard(juce::MidiKeyboardState& state)
    : keyboardState(state) {
    setOpaque(false);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    setSize(800, defaultHeight); // reasonable default, resized by parent
    setAvailableRange(21, 108); // standard 88-key grand piano range (A0 to C8)
    keyboardState.addListener(this);
    startTimer(timerIntervalMs);
}

CustomKeyboard::~CustomKeyboard() {
    releaseHeldMouseNote();
    keyboardState.removeListener(this);
}

void CustomKeyboard::setKeyboardSettings(const devpiano::ui::KeyboardSettings& s) {
    settings = s;
    settings.fadeSpeed = devpiano::ui::KeyboardSettings::clampFadeSpeed(settings.fadeSpeed);
    settings.previewAlpha = juce::jlimit(0.0f, 1.0f, settings.previewAlpha);
    recalculateKeyBounds();
    repaint();
}

const devpiano::ui::KeyboardSettings& CustomKeyboard::getKeyboardSettings() const noexcept {
    return settings;
}
void CustomKeyboard::setAvailableRange(int low, int high) {
    rangeLow = juce::jlimit(0, 127, low);
    rangeHigh = juce::jlimit(0, 127, high);
    // Keys outside the new range are no longer drawn. Drop the animation state
    // of released keys so a later range expansion cannot resurrect a frozen
    // mid-decay glow; genuinely held notes keep their state.
    for (int note = 0; note < 128; ++note) {
        if ((note < rangeLow || note > rangeHigh) && !isNoteHeldOnAnyChannel(keyboardState, note)) {
            keyVisuals[static_cast<std::size_t>(note)] = {};
        }
    }
    recalculateKeyBounds();
    repaint();
}

void CustomKeyboard::setKeyboardLayout(const devpiano::core::QwertyViewModel& viewModel) {
    if (pianoMapping == viewModel.pianoKeys) {
        return;
    }
    pianoMapping = viewModel.pianoKeys;
    for (std::size_t note = 0; note < pianoMapping.size(); ++note) {
        perKeyChannel[note].store(static_cast<uint8_t>(pianoMapping[note].mappedMidiChannel - 1));
        perKeyVelocity[note] = pianoMapping[note].velocity;
    }
    for (auto& key : keys) {
        key.keyLabel = pianoMapping[static_cast<std::size_t>(key.midiNote)].keyLabel;
    }
    repaint();
}

// ============================================================================
// Geometry
// ============================================================================

void CustomKeyboard::recalculateKeyBounds() {
    keys.clear();

    const auto viewportHeight = static_cast<float>(lastVisibleHeight > 0 ? lastVisibleHeight : getHeight());
    const auto availableHeight = (viewportHeight > 0.0f) ? viewportHeight : static_cast<float>(defaultHeight);

    const int whiteKeyCount = countWhiteKeysInRange(rangeLow, rangeHigh);
    if (whiteKeyCount == 0) {
        return;
    }

    const auto whiteKeyWidth = settings.keyWidth;
    const auto whiteKeyHeight = whiteKeyWidth * whiteKeyLengthRatio;
    const auto blackKeyWidth = whiteKeyWidth * blackKeyWidthRatio;
    const auto blackKeyHeight = whiteKeyHeight * blackKeyLengthRatio;
    const auto totalContentWidth = whiteKeyWidth * static_cast<float>(whiteKeyCount);
    const auto availableWidth = static_cast<float>(lastVisibleWidth > 0 ? lastVisibleWidth : getWidth());

    keybedOffsetX = (availableWidth > totalContentWidth) ? (availableWidth - totalContentWidth) * 0.5f : 0.0f;
    keybedOffsetY = (availableHeight > whiteKeyHeight) ? (availableHeight - whiteKeyHeight) * 0.5f : 0.0f;
    const auto targetComponentWidth = std::max(totalContentWidth, availableWidth);
    const auto targetComponentHeight = std::max(whiteKeyHeight, availableHeight);

    layoutWhiteKeys(keys, rangeLow, rangeHigh, keybedOffsetX, keybedOffsetY, whiteKeyWidth, whiteKeyHeight);
    layoutBlackKeys(keys, rangeLow, rangeHigh, blackKeyWidth, blackKeyHeight, keybedOffsetY);

    std::ranges::sort(keys, [](const auto& a, const auto& b) { return a.midiNote < b.midiNote; });
    for (auto& key : keys) {
        key.keyLabel = pianoMapping[static_cast<std::size_t>(key.midiNote)].keyLabel;
    }

    // Match the viewed component to the keybed and viewport; prevent resize recursion.
    isResizing = true;
    setSize(juce::roundToInt(targetComponentWidth), juce::roundToInt(targetComponentHeight));
    isResizing = false;
}

int CustomKeyboard::findNoteAt(juce::Point<int> position) const {
    auto pos = position.toFloat();

    // Check black keys first (they render above white keys).
    for (const auto& k : keys) {
        if (!k.isWhite && k.bounds.contains(pos)) {
            return k.midiNote;
        }
    }
    // Then white keys.
    for (const auto& k : keys) {
        if (k.isWhite && k.bounds.contains(pos)) {
            return k.midiNote;
        }
    }
    return -1;
}

// ============================================================================
// Painting
// ============================================================================

void CustomKeyboard::paint(juce::Graphics& g) {
    paintWhiteKeys(g);
    paintBlackKeys(g);
    paintKeyLabels(g);
}

void CustomKeyboard::paintWhiteKeys(juce::Graphics& g) {
    const auto clip = g.getClipBounds();
    for (const auto& k : keys) {
        if (!k.isWhite) {
            continue;
        }
        if (!clip.intersects(k.bounds.toNearestInt().expanded(2))) {
            continue;
        }
        const auto& visual = keyVisuals[static_cast<std::size_t>(k.midiNote)];
        const auto& b = k.bounds;
        juce::Path keyPath;
        keyPath.addRoundedRectangle(b.getX(), b.getY(), b.getWidth(), b.getHeight(), 2.5f, 2.5f, false, false, true,
                                    true);

        // Base fill: custom colour or realistic ivory-white gradient
        auto customColour = settings.customKeyColours[customizationIndex(k.midiNote)];
        if (!customColour.isTransparent()) {
            g.setColour(customColour);
            g.fillPath(keyPath);
        } else {
            juce::ColourGradient whiteGrad(juce::Colour(0xFFFAFBFC), b.getX(), b.getY(), juce::Colour(0xFFDDE1E8),
                                           b.getX(), b.getBottom(), false);
            g.setGradientFill(whiteGrad);
            g.fillPath(keyPath);
        }

        // Neon Cyan Glow bloom on key press
        if (visual.fade > fadeEpsilon) {
            float vel = perKeyVelocity[static_cast<std::size_t>(k.midiNote)].get();
            if (vel <= 0.001f) {
                vel = 0.8f;
            }
            const auto baseGlow = (settings.colourMode == devpiano::ui::KeyColourMode::classic)
                ? devpiano::jive::DesignTokens::get().primary()
                : visual.colour1;
            auto glowColour
                = baseGlow.interpolatedWith(juce::Colours::white, vel * 0.45f).withAlpha(visual.fade * 0.85f);

            // Soft bloom from bottom upward
            juce::ColourGradient glowGrad(glowColour, b.getCentreX(), b.getBottom() - 10.0f,
                                          glowColour.withAlpha(0.05f), b.getCentreX(), b.getY() + 10.0f, false);
            g.setGradientFill(glowGrad);
            g.fillPath(keyPath);

            // Pressed key top sink shadow (simulating physical mechanical dip)
            if (visual.fade > 0.3f) {
                const float shadowH = juce::jmin(14.0f, b.getHeight() * 0.18f);
                juce::ColourGradient sinkGrad(juce::Colours::black.withAlpha(0.32f * visual.fade), b.getX(), b.getY(),
                                              juce::Colours::black.withAlpha(0.0f), b.getX(), b.getY() + shadowH,
                                              false);
                g.setGradientFill(sinkGrad);
                g.fillRect(juce::Rectangle<float>(b.getX() + 1.0f, b.getY(), b.getWidth() - 2.0f, shadowH));
            }
        }

        // Subtle key border outline
        g.setColour(juce::Colour(0xFFB4BAC6));
        g.strokePath(keyPath, juce::PathStrokeType(0.8f));
    }
}

void CustomKeyboard::paintBlackKeys(juce::Graphics& g) {
    const auto clip = g.getClipBounds();
    for (const auto& k : keys) {
        if (k.isWhite) {
            continue;
        }
        if (!clip.intersects(k.bounds.toNearestInt().expanded(4))) {
            continue;
        }
        const auto& visual = keyVisuals[static_cast<std::size_t>(k.midiNote)];
        const auto& b = k.bounds;

        // Gradual shrink proportional to fade (0→2px)
        auto keyRect = b.withHeight(b.getHeight() - visual.fade * 2.0f);

        // Shadow: two soft layers beneath the key (sides + bottom)
        for (int layer = 0; layer < 2; ++layer) {
            float expand = 1.0f + static_cast<float>(layer) * 0.5f;
            float alpha = 0.12f - static_cast<float>(layer) * 0.05f;
            juce::Path shadowPath;
            shadowPath.addRoundedRectangle(keyRect.getX() - expand, keyRect.getY() + 1.5f + static_cast<float>(layer),
                                           keyRect.getWidth() + expand * 2.0f, keyRect.getHeight() + expand,
                                           2.0f + expand, 2.0f + expand, false, false, true, true);
            g.setColour(juce::Colours::black.withAlpha(alpha));
            g.fillPath(shadowPath);
        }

        // Key path with bottom-only rounded corners
        juce::Path keyPath;
        keyPath.addRoundedRectangle(keyRect.getX(), keyRect.getY(), keyRect.getWidth(), keyRect.getHeight(), 2.0f, 2.0f,
                                    false, false, true, true);

        // Base fill: custom colour or obsidian matte gradient
        auto customColour = settings.customKeyColours[customizationIndex(k.midiNote)];
        if (!customColour.isTransparent()) {
            g.setColour(customColour);
            g.fillPath(keyPath);
        } else {
            juce::ColourGradient blackGrad(juce::Colour(0xFF383C45), keyRect.getX(), keyRect.getY(),
                                           juce::Colour(0xFF131417), keyRect.getX(), keyRect.getBottom(), false);
            g.setGradientFill(blackGrad);
            g.fillPath(keyPath);
        }

        // Glow on key press
        if (visual.fade > fadeEpsilon) {
            float vel = perKeyVelocity[static_cast<std::size_t>(k.midiNote)].get();
            if (vel <= 0.001f) {
                vel = 0.8f;
            }
            const auto baseGlow = (settings.colourMode == devpiano::ui::KeyColourMode::classic)
                ? devpiano::jive::DesignTokens::get().primary()
                : visual.colour1;
            auto glowColour
                = baseGlow.interpolatedWith(juce::Colours::white, vel * 0.4f).withAlpha(visual.fade * 0.75f);

            juce::ColourGradient fadeGrad(glowColour, keyRect.getCentreX(), keyRect.getBottom() - 6.0f,
                                          glowColour.withAlpha(0.0f), keyRect.getCentreX(), keyRect.getY(), false);
            g.setGradientFill(fadeGrad);
            g.fillPath(keyPath);
        }

        // Border outline
        g.setColour(juce::Colour(0xFF2B2F38));
        g.strokePath(keyPath, juce::PathStrokeType(0.8f));
        // Top edge bevel highlight
        g.setColour(juce::Colour(0xFF606674));
        g.drawHorizontalLine(static_cast<int>(keyRect.getY()), keyRect.getX() + 1.0f, keyRect.getRight() - 1.0f);
    }
}

void CustomKeyboard::paintKeyLabels(juce::Graphics& g) {
    const auto clip = g.getClipBounds();
    for (const auto& k : keys) {
        if (!clip.intersects(k.bounds.toNearestInt().expanded(2))) {
            continue;
        }
        const auto& visual = keyVisuals[static_cast<std::size_t>(k.midiNote)];
        const auto& customLabel = settings.customKeyLabels[customizationIndex(k.midiNote)];
        if (k.isWhite) {
            drawWhiteKeyLabel(g, k, visual.fade, customLabel, settings);
        } else {
            drawBlackKeyLabel(g, k, customLabel, settings);
        }
    }
}

std::size_t CustomKeyboard::customizationIndex(int midiNote) const noexcept {
    const auto bindingNote = pianoMapping[static_cast<std::size_t>(midiNote)].bindingMidiNote;
    return static_cast<std::size_t>(bindingNote >= 0 ? bindingNote : midiNote);
}

// ============================================================================
// Mouse interaction
// ============================================================================

void CustomKeyboard::mouseDown(const juce::MouseEvent& e) {
    auto note = findNoteAt(e.getPosition());
    if (note < 0) {
        return;
    }

    // 右键单击：打开按键绑定编辑器，不触发发音。
    // 左键双击容易与快速连按同一键冲突（第一击会先发一个音，连按会误开
    // 编辑器），因此编辑器改由右键独占触发，左键只负责弹琴。
    if (e.mods.isRightButtonDown()) {
        if (onBindingEditRequested) {
            const auto& input = pianoMapping[static_cast<std::size_t>(note)];
            const auto bindingNote = input.bindingMidiNote >= 0 ? input.bindingMidiNote : note;
            onBindingEditRequested(bindingNote, input.physicalKeyCode);
        }
        return;
    }

    // 仅左键参与弹琴；中键等其它按钮不发声、不改变状态。
    if (!e.mods.isLeftButtonDown()) {
        return;
    }

    lastMouseDownNote = note;

    // Immediately visualise the press
    if (auto* key = findKeyGeometry(keys, note)) {
        auto& visual = keyVisuals[static_cast<std::size_t>(note)];
        visual.fade = 1.0f;
        visual.colour1 = classicColourTop(1.0f);
        repaintKey(*key);
    }
    const auto& input = pianoMapping[static_cast<std::size_t>(note)];
    lastMouseDownPhysicalKeyCode = input.physicalKeyCode;
    if (input.velocity > 0.0f) {
        if (onPhysicalNoteOn) {
            lastMouseDownIdentity
                = onPhysicalNoteOn(input.physicalKeyCode, input.inputMidiNote >= 0 ? input.inputMidiNote : note,
                                   input.inputMidiChannel, input.inputVelocity);
        } else if (onNoteOn) {
            lastMouseDownIdentity = onNoteOn(input.inputMidiNote >= 0 ? input.inputMidiNote : note,
                                             input.inputMidiChannel, input.inputVelocity);
        }
    }

    ensureTimerRunning();
}

void CustomKeyboard::mouseUp(const juce::MouseEvent& e) {
    juce::ignoreUnused(e);
    releaseHeldMouseNote();
}

void CustomKeyboard::releaseHeldMouseNote() {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (lastMouseDownNote < 0) {
        return;
    }

    const auto physicalCode = lastMouseDownPhysicalKeyCode;
    const auto identity = lastMouseDownIdentity;
    lastMouseDownNote = -1;
    lastMouseDownIdentity.reset();
    lastMouseDownPhysicalKeyCode = 0;

    // Let fade decay naturally; timer will handle it.
    ensureTimerRunning();

    if (identity.has_value()) {
        if (onPhysicalNoteOff) {
            onPhysicalNoteOff(*identity, physicalCode);
        } else if (onNoteOff) {
            onNoteOff(*identity);
        }
    }
}

void CustomKeyboard::mouseDrag(const juce::MouseEvent& e) {
    if (lastMouseDownNote < 0) {
        return;
    }

    auto note = findNoteAt(e.getPosition());
    if (note == lastMouseDownNote || note < 0) {
        return;
    }

    releaseHeldMouseNote();

    // Press the new note
    lastMouseDownNote = note;
    if (auto* key = findKeyGeometry(keys, note)) {
        auto& visual = keyVisuals[static_cast<std::size_t>(note)];
        visual.fade = 1.0f;
        visual.colour1 = classicColourTop(1.0f);
        repaintKey(*key);
    }
    const auto& input = pianoMapping[static_cast<std::size_t>(note)];
    lastMouseDownPhysicalKeyCode = input.physicalKeyCode;
    if (input.velocity > 0.0f) {
        if (onPhysicalNoteOn) {
            lastMouseDownIdentity
                = onPhysicalNoteOn(input.physicalKeyCode, input.inputMidiNote >= 0 ? input.inputMidiNote : note,
                                   input.inputMidiChannel, input.inputVelocity);
        } else if (onNoteOn) {
            lastMouseDownIdentity = onNoteOn(input.inputMidiNote >= 0 ? input.inputMidiNote : note,
                                             input.inputMidiChannel, input.inputVelocity);
        }
    }
    ensureTimerRunning();
}

// ============================================================================
// Fade animation
// ============================================================================

void CustomKeyboard::repaintKey(const devpiano::ui::KeyGeometry& k) {
    const auto extra = k.isWhite ? 2 : 4;
    repaint(k.bounds.toNearestInt().expanded(extra));
}

void CustomKeyboard::timerCallback() {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    bool anyActive = false;
    for (const auto& k : keys) {
        auto& visual = keyVisuals[static_cast<std::size_t>(k.midiNote)];
        const auto before = visual.fade;
        const bool noteHeld = isNoteHeldOnAnyChannel(keyboardState, k.midiNote);

        if (noteHeld) {
            visual.fade = 1.0f;
        } else {
            visual.fade = settings.previewAlpha + settings.fadeSpeed * (visual.fade - settings.previewAlpha);
        }

        const auto target = noteHeld ? 1.0f : settings.previewAlpha;
        if (std::abs(visual.fade - target) <= fadeEpsilon) {
            visual.fade = target;
        }
        if (noteHeld || std::abs(visual.fade - target) > fadeEpsilon) {
            anyActive = true;
        }
        const bool changed = std::abs(visual.fade - before) > fadeEpsilon;

        if (visual.fade > fadeEpsilon) {
            visual.colour1 = computeKeyActiveColour(k.midiNote, customizationIndex(k.midiNote), visual.fade, settings,
                                                    perKeyChannel, perKeyVelocity);
        }

        if (changed) {
            repaintKey(k);
        }
    }

    if (!anyActive) {
        stopTimer();
    }
}
void CustomKeyboard::ensureTimerRunning() {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (!isTimerRunning()) {
        startTimer(timerIntervalMs);
    }
}
void CustomKeyboard::notifyNoteActivity() {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    ensureTimerRunning();
}

void CustomKeyboard::handleNoteOn(juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (midiNoteNumber >= 0 && midiNoteNumber < 128) {
        if (velocity > 0.0f) {
            perKeyVelocity[static_cast<std::size_t>(midiNoteNumber)] = velocity;
        }
        if (midiChannel >= 1 && midiChannel <= 16) {
            perKeyChannel[static_cast<std::size_t>(midiNoteNumber)].store(static_cast<uint8_t>(midiChannel - 1));
        }
    }
    ensureTimerRunning();
}

void CustomKeyboard::handleNoteOff(juce::MidiKeyboardState*, int, int, float) {
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    ensureTimerRunning();
}
// ============================================================================
// Resize
// ============================================================================

void CustomKeyboard::resized() {
    if (!isResizing) {
        recalculateKeyBounds();
    }
}

void CustomKeyboard::updateViewportBounds(int visibleWidth, int visibleHeight) {
    const auto nextVisibleWidth = juce::jmax(visibleWidth, 0);
    const auto nextVisibleHeight = (visibleHeight > 0) ? visibleHeight : lastVisibleHeight;
    if (nextVisibleWidth == lastVisibleWidth && nextVisibleHeight == lastVisibleHeight) {
        return;
    }

    lastVisibleWidth = nextVisibleWidth;
    lastVisibleHeight = nextVisibleHeight;
    recalculateKeyBounds();
    repaint();
}
