#pragma once

#include <array>
#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <optional>
#include <vector>

#include "../Audio/InstrumentLayers.h"
#include "../Audio/RoomReverbEngine.h"
#include "../Audio/TemperamentEngine.h"
#include "../Midi/ChannelMatrix.h"
#include "../Settings/SettingsModel.h"
#include "../UI/KeyboardTypes.h"
#include "Core/KeyMapTypes.h"

namespace devpiano::layout {

inline constexpr int performancePresetFormatVersion = 2;

struct PerformancePreset {
    juce::String uuid;
    juce::String name;

    devpiano::core::KeyboardLayout layout;
    devpiano::midi::ChannelMatrix channelMatrix;

    // Acoustic settings
    float brightness = 0.5f;
    float hammerHardness = 0.5f;
    devpiano::audio::HammerVoicing hammerVoicing = devpiano::audio::kCalibratedHammerVoicing;
    float resonance = 0.5f;
    SettingsModel::LidPosition lidPosition = SettingsModel::LidPosition::fullOpen;
    devpiano::input::TouchVelocityCurve touchVelocityCurve = devpiano::input::TouchVelocityCurve::standard;
    bool unaCorda = false;
    devpiano::audio::Temperament temperament = devpiano::audio::Temperament::equal;
    double referencePitchA4 = devpiano::audio::TemperamentEngine::kDefaultReferencePitch;
    devpiano::audio::SoundPerspective soundPerspective = devpiano::audio::SoundPerspective::player;
    devpiano::audio::ReverbSpace reverbSpace = devpiano::audio::ReverbSpace::chamber;
    float reverbWet = 0.0f;
    // Mechanical action noise and felt ageing (Phase 32-A/C)
    float pedalNoiseLevel = 0.6f;
    float feltAgeingAmount = 0.0f;
    bool stretchTuningEnabled = true;
    float duplexResonance = 0.15f;
    devpiano::audio::InstrumentLayers layers;
    // Keyboard display / musical settings subset.
    // Mirrors the JSON "keyboard" section -- maps directly to SettingsModel fields
    // without going through ui::KeyboardSettings indirection.
    int keySignature = 0;
    bool midiTranspose = false;
    devpiano::ui::KeyColourMode colourMode = devpiano::ui::KeyColourMode::classic;
    devpiano::ui::NoteDisplayMode noteDisplay = devpiano::ui::NoteDisplayMode::doReMi;
    float fadeSpeed = 0.92f;
    float previewAlpha = 0.0f;
    std::array<juce::String, 128> customKeyLabels;
    std::array<juce::Colour, 128> customKeyColours;
};
// ---- In-memory JSON conversion (no disk IO) ----

[[nodiscard]] juce::var performancePresetToVar(const PerformancePreset& preset);
[[nodiscard]] std::optional<PerformancePreset> performancePresetFromVar(const juce::var& v);

/// Builds the startup view of a preset: identity, mapping and display fields come
/// from the preset, while acoustic fields come from the persisted work state.
[[nodiscard]] PerformancePreset presetWithAcousticWorkState(const PerformancePreset& preset,
                                                            const SettingsModel::PerformanceSettingsView& workState);

/// Acoustic-only mappings between the preset, settings view and persisted model.
/// Layers travel with the acoustic block because presets own instrument layer
/// state; mapping, display and master/ADSR/tone stay caller-owned.
[[nodiscard]] SettingsModel::PerformanceSettingsView acousticSettingsFromPreset(const PerformancePreset& preset);
void applyAcousticSettingsToPreset(PerformancePreset& preset, const SettingsModel::PerformanceSettingsView& settings);
/// Writes acoustic fields into `model`, clamping every value to its descriptor
/// range so an in-memory preset cannot desynchronise Settings from AudioEngine.
void applyAcousticSettingsToModel(const PerformancePreset& preset, SettingsModel& model);

// ---- File management ----

[[nodiscard]] juce::File getPresetDirectory();
[[nodiscard]] juce::String sanitisePresetFileName(const juce::String& name);
[[nodiscard]] juce::String getPresetDisplayNameForFile(const juce::File& path);

// 预设 name → 磁盘文件的唯一推导点：dir 下规范命名（sanitisePresetFileName）路径。
// 所有读写删改均经此处，保证路径策略单点可控。
// dir 缺省为 getPresetDirectory()，与 scanPresetDirectory 保持同一约定。
[[nodiscard]] juce::File resolvePresetFile(const juce::String& name, const juce::File& dir = getPresetDirectory());

// ---- I/O ----

[[nodiscard]] std::optional<PerformancePreset> loadPreset(const juce::File& path);
[[nodiscard]] bool savePreset(const PerformancePreset& preset, const juce::File& path);

// ---- Rename ----

enum class PresetRenameResult {
    success,
    invalidName,
    sourceNotFound,
    targetAlreadyExists,
    saveFailed,
    sourceMoveFailed,
    sourceRestoreFailed
};

[[nodiscard]] PresetRenameResult renamePreset(const juce::String& oldName, const juce::String& newName,
                                              bool allowOverwriteExisting = false,
                                              const juce::File& dir = getPresetDirectory());

// ---- Directory scanning ----

[[nodiscard]] std::vector<PerformancePreset> scanPresetDirectory(const juce::File& dir = getPresetDirectory());

// ---- Built-in defaults ----

[[nodiscard]] PerformancePreset makeDefaultPreset();

} // namespace devpiano::layout
