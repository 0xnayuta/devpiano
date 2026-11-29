#pragma once

#include "HammerVoicing.h"
#include "TemperamentEngine.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace devpiano::audio {

// 47-2a: single metadata source for piano acoustic parameters. It carries
// stable storage/UI identifiers and ranges only; no settings, UI or preset
// headers may be included here.
enum class PianoAcousticId : std::uint8_t {
    brightness,
    hammerHardness,
    hammerVoicing,
    resonance,
    lidPosition,
    touchVelocityCurve,
    unaCorda,
    temperament,
    referencePitchA4,
    soundPerspective,
    reverbSpace,
    reverbWet,
    pedalNoiseLevel,
    feltAgeingAmount,
    stretchTuningEnabled,
    duplexResonance,
    count
};

enum class PianoAcousticKind : std::uint8_t { float32, float64, boolean, enumeration, hammerVoicing };

struct PianoAcousticDescriptor {
    PianoAcousticId id;
    PianoAcousticKind kind;
    std::string_view canonicalId;
    std::string_view settingsKey;
    std::string_view presetKey;
    std::string_view snapshotKey;
    std::string_view editingProperty;
    std::string_view mainUiControlId;
    std::string_view settingsUiControlId;
    std::string_view mainLocaleKey;
    std::string_view settingsLocaleKey;
    double defaultValue;
    double minValue;
    double maxValue;
    // uiScale converts the model domain to display units. uiStep is the
    // model-domain quantum (display step = uiStep * uiScale). This covers
    // percent controls such as reverbWet/feltAgeing without changing storage.
    double uiScale;
    double uiStep;
    bool styleIdentity;
};

inline constexpr double kPianoAcousticNoUiScale = 1.0;
inline constexpr double kPianoAcousticNoUiStep = 0.0;

inline constexpr std::array<PianoAcousticDescriptor, static_cast<std::size_t>(PianoAcousticId::count)>
    pianoAcousticDescriptors { {
        { PianoAcousticId::brightness, PianoAcousticKind::float32, "brightness", "pianoBrightness", "brightness",
          "brightness", "pianoBrightness", "brightness-knob", "", "Brightness", "", 0.5, 0.0, 1.0, 100.0, 0.01, true },
        { PianoAcousticId::hammerHardness, PianoAcousticKind::float32, "hammerHardness", "pianoHammerHardness",
          "hammerHardness", "hammerHardness", "pianoHammerHardness", "hardness-knob", "", "Hammer", "", 0.5, 0.0, 1.0,
          100.0, 0.01, true },
        { PianoAcousticId::hammerVoicing, PianoAcousticKind::hammerVoicing, "hammerVoicing", "hammerVoicing",
          "hammerVoicing", "hammerVoicing", "", "", "", "", "", 0.0, 0.0, 0.0, kPianoAcousticNoUiScale,
          kPianoAcousticNoUiStep, true },
        { PianoAcousticId::resonance, PianoAcousticKind::float32, "resonance", "pianoResonance", "resonance",
          "resonance", "pianoResonance", "resonance-knob", "", "Resonance", "", 0.5, 0.0, 1.0, 100.0, 0.01, true },
        { PianoAcousticId::lidPosition, PianoAcousticKind::enumeration, "lidPosition", "pianoLidPosition",
          "lidPosition", "lidPosition", "lidPosition", "", "lid-position-combo", "", "Lid Position:", 0.0, 0.0, 2.0,
          kPianoAcousticNoUiScale, 1.0, true },
        { PianoAcousticId::touchVelocityCurve, PianoAcousticKind::enumeration, "touchVelocityCurve",
          "touchVelocityCurve", "touchVelocityCurve", "", "touchVelocityCurve", "", "touch-curve-combo", "",
          "Touch Curve:", 0.0, 0.0, 3.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::unaCorda, PianoAcousticKind::boolean, "unaCorda", "unaCorda", "unaCorda", "unaCorda",
          "unaCorda", "", "", "", "", 0.0, 0.0, 1.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::temperament, PianoAcousticKind::enumeration, "temperament", "temperament", "temperament",
          "temperament", "temperament", "", "temperament-combo", "", "Temperament:", 0.0, 0.0,
          static_cast<double>(TemperamentEngine::kNumTemperaments) - 1.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::referencePitchA4, PianoAcousticKind::float64, "referencePitchA4", "referencePitchA4",
          "referencePitchA4", "referencePitchA4", "referencePitchA4", "", "reference-pitch-slider", "",
          "A4 Reference Pitch:", TemperamentEngine::kDefaultReferencePitch, TemperamentEngine::kMinReferencePitch,
          TemperamentEngine::kMaxReferencePitch, kPianoAcousticNoUiScale, 0.1, false },
        { PianoAcousticId::soundPerspective, PianoAcousticKind::enumeration, "soundPerspective", "soundPerspective",
          "soundPerspective", "soundPerspective", "soundPerspective", "", "perspective-combo", "",
          "Sound Perspective:", 0.0, 0.0, 1.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::reverbSpace, PianoAcousticKind::enumeration, "reverbSpace", "reverbSpace", "reverbSpace",
          "reverbSpace", "reverbSpace", "", "reverb-space-combo", "", "Reverb Space:", 1.0, 0.0, 2.0,
          kPianoAcousticNoUiScale, 1.0, true },
        { PianoAcousticId::reverbWet, PianoAcousticKind::float32, "reverbWet", "reverbWet", "reverbWet", "reverbWet",
          "reverbWet", "", "reverb-wet-slider", "", "Reverb Level:", 0.0, 0.0, 1.0, 100.0, 0.01, true },
        { PianoAcousticId::pedalNoiseLevel, PianoAcousticKind::float32, "pedalNoiseLevel", "pedalNoiseLevel",
          "pedalNoiseLevel", "pedalNoiseLevel", "pedalNoiseLevel", "", "pedal-noise-slider", "",
          "Mechanical Noise:", 0.6, 0.0, 1.0, 100.0, 0.01, false },
        { PianoAcousticId::feltAgeingAmount, PianoAcousticKind::float32, "feltAgeingAmount", "feltAgeingAmount",
          "feltAgeingAmount", "feltAgeingAmount", "feltAgeingAmount", "", "felt-ageing-slider", "", "Felt Ageing:", 0.0,
          0.0, 1.0, 100.0, 0.01, true },
        { PianoAcousticId::stretchTuningEnabled, PianoAcousticKind::boolean, "stretchTuningEnabled",
          "stretchTuningEnabled", "stretchTuningEnabled", "stretchTuningEnabled", "stretchTuningEnabled", "",
          "stretch-tuning-toggle", "", "Stretch Tuning:", 1.0, 0.0, 1.0, kPianoAcousticNoUiScale, 1.0, true },
        { PianoAcousticId::duplexResonance, PianoAcousticKind::float32, "duplexResonance", "duplexResonance",
          "duplexResonance", "duplexResonance", "duplexResonance", "", "duplex-resonance-slider", "",
          "Duplex Resonance:", 0.15, 0.0, 1.0, kPianoAcousticNoUiScale, 0.01, true },
    } };

static_assert(pianoAcousticDescriptors.size() == static_cast<std::size_t>(PianoAcousticId::count),
              "piano acoustic descriptor table must cover every parameter id");

// Empty values are allowed for parameters without a direct UI/persistence
// surface. Only non-empty identifiers must be unique.
template <typename Selector>
[[nodiscard]] constexpr bool pianoAcousticNonEmptyValuesAreUnique(Selector selector) noexcept {
    for (std::size_t outer = 0; outer < pianoAcousticDescriptors.size(); ++outer) {
        const auto outerValue = selector(pianoAcousticDescriptors[outer]);
        if (outerValue.empty()) {
            continue;
        }
        for (std::size_t inner = outer + 1; inner < pianoAcousticDescriptors.size(); ++inner) {
            const auto innerValue = selector(pianoAcousticDescriptors[inner]);
            if (!innerValue.empty() && outerValue == innerValue) {
                return false;
            }
        }
    }
    return true;
}

static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.canonicalId;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.settingsKey;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.presetKey;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.snapshotKey;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.editingProperty;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.mainUiControlId;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.settingsUiControlId;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.mainLocaleKey;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.settingsLocaleKey;
}));

[[nodiscard]] constexpr const PianoAcousticDescriptor& pianoAcousticDescriptor(PianoAcousticId id) noexcept {
    return pianoAcousticDescriptors[static_cast<std::size_t>(id)];
}

[[nodiscard]] constexpr double clampPianoAcousticValue(const PianoAcousticDescriptor& descriptor,
                                                       double value) noexcept {
    if (value < descriptor.minValue) {
        return descriptor.minValue;
    }
    if (value > descriptor.maxValue) {
        return descriptor.maxValue;
    }
    return value;
}

} // namespace devpiano::audio
