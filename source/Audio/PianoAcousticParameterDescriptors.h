#pragma once

#include "HammerVoicing.h"
#include "TemperamentEngine.h"

#include <algorithm>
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

// Storage type of a parameter. Drives scalar read/write dispatch and the
// arithmetic precision of the display conversion; it does NOT imply a display
// unit (see PianoAcousticUnit). A hammerVoicing entry is a three-anchor
// structure, so scalar accessors reject it.
enum class PianoAcousticKind : std::uint8_t { float32, float64, boolean, enumeration, hammerVoicing };

// Display unit of a slider. Combo boxes and toggles are always raw and never
// read it, so a float64 parameter stored in hertz keeps its suffix independent
// of its storage width.
enum class PianoAcousticUnit : std::uint8_t { percent, hertz, raw };

struct PianoAcousticDescriptor {
    PianoAcousticId id;
    PianoAcousticKind kind;
    PianoAcousticUnit displayUnit;
    std::string_view settingsKey;
    std::string_view presetKey;
    std::string_view editingProperty;
    std::string_view mainUiControlId;
    std::string_view mainLabelControlId;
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
inline constexpr double kPianoAcousticPercentUiScale = 100.0;
inline constexpr double kPianoAcousticPercentUiStep = 0.01;

inline constexpr std::array<PianoAcousticDescriptor, static_cast<std::size_t>(PianoAcousticId::count)>
    pianoAcousticDescriptors { {
        { PianoAcousticId::brightness, PianoAcousticKind::float32, PianoAcousticUnit::percent, "pianoBrightness",
          "brightness", "pianoBrightness", "brightness-knob", "brightness-label", "", "Brightness", "", 0.5, 0.0, 1.0,
          kPianoAcousticPercentUiScale, kPianoAcousticPercentUiStep, true },
        { PianoAcousticId::hammerHardness, PianoAcousticKind::float32, PianoAcousticUnit::percent,
          "pianoHammerHardness", "hammerHardness", "pianoHammerHardness", "hardness-knob", "hardness-label", "",
          "Hammer", "", 0.5, 0.0, 1.0, kPianoAcousticPercentUiScale, kPianoAcousticPercentUiStep, true },
        { PianoAcousticId::hammerVoicing, PianoAcousticKind::hammerVoicing, PianoAcousticUnit::raw, "hammerVoicing",
          "hammerVoicing", "", "", "", "", "", "", 0.0, 0.0, 0.0, kPianoAcousticNoUiScale, kPianoAcousticNoUiStep,
          true },
        { PianoAcousticId::resonance, PianoAcousticKind::float32, PianoAcousticUnit::percent, "pianoResonance",
          "resonance", "pianoResonance", "resonance-knob", "resonance-label", "", "Resonance", "", 0.5, 0.0, 1.0,
          kPianoAcousticPercentUiScale, kPianoAcousticPercentUiStep, true },
        { PianoAcousticId::lidPosition, PianoAcousticKind::enumeration, PianoAcousticUnit::raw, "pianoLidPosition",
          "lidPosition", "lidPosition", "", "", "lid-position-combo", "", "Lid Position:", 0.0, 0.0, 2.0,
          kPianoAcousticNoUiScale, 1.0, true },
        { PianoAcousticId::touchVelocityCurve, PianoAcousticKind::enumeration, PianoAcousticUnit::raw,
          "touchVelocityCurve", "touchVelocityCurve", "touchVelocityCurve", "", "", "touch-curve-combo", "",
          "Touch Curve:", 0.0, 0.0, 3.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::unaCorda, PianoAcousticKind::boolean, PianoAcousticUnit::raw, "unaCorda", "unaCorda",
          "unaCorda", "", "", "", "", "", 0.0, 0.0, 1.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::temperament, PianoAcousticKind::enumeration, PianoAcousticUnit::raw, "temperament",
          "temperament", "temperament", "", "", "temperament-combo", "", "Temperament:", 0.0, 0.0,
          static_cast<double>(TemperamentEngine::kNumTemperaments) - 1.0, kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::referencePitchA4, PianoAcousticKind::float64, PianoAcousticUnit::hertz, "referencePitchA4",
          "referencePitchA4", "referencePitchA4", "", "", "reference-pitch-slider", "",
          "A4 Reference Pitch:", TemperamentEngine::kDefaultReferencePitch, TemperamentEngine::kMinReferencePitch,
          TemperamentEngine::kMaxReferencePitch, kPianoAcousticNoUiScale, 0.1, false },
        { PianoAcousticId::soundPerspective, PianoAcousticKind::enumeration, PianoAcousticUnit::raw, "soundPerspective",
          "soundPerspective", "soundPerspective", "", "", "perspective-combo", "", "Sound Perspective:", 0.0, 0.0, 1.0,
          kPianoAcousticNoUiScale, 1.0, false },
        { PianoAcousticId::reverbSpace, PianoAcousticKind::enumeration, PianoAcousticUnit::raw, "reverbSpace",
          "reverbSpace", "reverbSpace", "", "", "reverb-space-combo", "", "Reverb Space:", 1.0, 0.0, 2.0,
          kPianoAcousticNoUiScale, 1.0, true },
        { PianoAcousticId::reverbWet, PianoAcousticKind::float32, PianoAcousticUnit::percent, "reverbWet", "reverbWet",
          "reverbWet", "", "", "reverb-wet-slider", "", "Reverb Level:", 0.0, 0.0, 1.0, kPianoAcousticPercentUiScale,
          kPianoAcousticPercentUiStep, true },
        { PianoAcousticId::pedalNoiseLevel, PianoAcousticKind::float32, PianoAcousticUnit::percent, "pedalNoiseLevel",
          "pedalNoiseLevel", "pedalNoiseLevel", "", "", "pedal-noise-slider", "", "Mechanical Noise:", 0.6, 0.0, 1.0,
          kPianoAcousticPercentUiScale, kPianoAcousticPercentUiStep, false },
        { PianoAcousticId::feltAgeingAmount, PianoAcousticKind::float32, PianoAcousticUnit::percent, "feltAgeingAmount",
          "feltAgeingAmount", "feltAgeingAmount", "", "", "felt-ageing-slider", "", "Felt Ageing:", 0.0, 0.0, 1.0,
          kPianoAcousticPercentUiScale, kPianoAcousticPercentUiStep, true },
        { PianoAcousticId::stretchTuningEnabled, PianoAcousticKind::boolean, PianoAcousticUnit::raw,
          "stretchTuningEnabled", "stretchTuningEnabled", "stretchTuningEnabled", "", "", "stretch-tuning-toggle", "",
          "Stretch Tuning:", 1.0, 0.0, 1.0, kPianoAcousticNoUiScale, 1.0, true },
        { PianoAcousticId::duplexResonance, PianoAcousticKind::float32, PianoAcousticUnit::raw, "duplexResonance",
          "duplexResonance", "duplexResonance", "", "", "duplex-resonance-slider", "", "Duplex Resonance:", 0.15, 0.0,
          1.0, kPianoAcousticNoUiScale, 0.01, true },
    } };

static_assert(pianoAcousticDescriptors.size() == static_cast<std::size_t>(PianoAcousticId::count),
              "piano acoustic descriptor table must cover every parameter id");

// Row order is the lookup contract: pianoAcousticDescriptor(id) indexes by id,
// so a reordered row silently reads another parameter's key.
[[nodiscard]] constexpr bool pianoAcousticDescriptorIdsMatchIndices() noexcept {
    for (std::size_t index = 0; index < pianoAcousticDescriptors.size(); ++index) {
        if (pianoAcousticDescriptors[index].id != static_cast<PianoAcousticId>(index)) {
            return false;
        }
    }
    return true;
}
static_assert(pianoAcousticDescriptorIdsMatchIndices(), "descriptor row order must match its PianoAcousticId index");

// Every acoustic parameter is persisted in settings and presets, so those two
// keys are mandatory. Empty UI keys stay legal for parameters without a surface.
[[nodiscard]] constexpr bool pianoAcousticRequiredKeysArePresent() noexcept {
    return std::all_of(pianoAcousticDescriptors.begin(), pianoAcousticDescriptors.end(),
                       [](const PianoAcousticDescriptor& descriptor) noexcept {
                           return !descriptor.settingsKey.empty() && !descriptor.presetKey.empty();
                       });
}
static_assert(pianoAcousticRequiredKeysArePresent(),
              "settingsKey and presetKey are mandatory for every acoustic parameter");

// A percent slider must actually scale the model domain, a hertz slider needs
// the wider storage, and non-scalar parameters never have a display unit.
[[nodiscard]] constexpr bool pianoAcousticDisplayUnitsAreConsistent() noexcept {
    for (const auto& descriptor : pianoAcousticDescriptors) {
        switch (descriptor.displayUnit) {
        case PianoAcousticUnit::percent:
            // percent 必须真正放大到显示域，所以用严格大于表达"已缩放"。
            // 这样也避开浮点相等比较：Clang 的 -Wfloat-equal 会把任何 == / !=
            // 当成潜在精度缺陷，而这里比较的是表内编译期常量。
            if (!(descriptor.uiScale > kPianoAcousticNoUiScale)) {
                return false;
            }
            break;
        case PianoAcousticUnit::hertz:
            if (descriptor.kind != PianoAcousticKind::float64) {
                return false;
            }
            break;
        case PianoAcousticUnit::raw:
            break;
        }
        if (descriptor.kind != PianoAcousticKind::float32 && descriptor.kind != PianoAcousticKind::float64
            && descriptor.displayUnit != PianoAcousticUnit::raw) {
            return false;
        }
    }
    return true;
}
static_assert(pianoAcousticDisplayUnitsAreConsistent(),
              "displayUnit must match uiScale/kind: percent scales the domain, hertz is float64, others are raw");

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
    return descriptor.settingsKey;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.presetKey;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.editingProperty;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.mainUiControlId;
}));
static_assert(pianoAcousticNonEmptyValuesAreUnique([](const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.mainLabelControlId;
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

[[nodiscard]] constexpr bool isPianoAcousticParameterId(PianoAcousticId id) noexcept {
    return static_cast<std::size_t>(id) < pianoAcousticDescriptors.size();
}

/// Scalar accessors (Model view, editing state, storage) address a parameter by
/// numeric value. hammerVoicing is a three-anchor structure, so it is excluded
/// here; use the dedicated HammerVoicing helpers instead.
[[nodiscard]] constexpr bool isScalarPianoAcousticParameterId(PianoAcousticId id) noexcept {
    return isPianoAcousticParameterId(id)
        && pianoAcousticDescriptors[static_cast<std::size_t>(id)].kind != PianoAcousticKind::hammerVoicing;
}

/// Total function: out-of-range ids (including PianoAcousticId::count) collapse
/// onto the first row instead of indexing past the table. Callers that must
/// reject an id use isPianoAcousticParameterId first.
[[nodiscard]] constexpr const PianoAcousticDescriptor& pianoAcousticDescriptor(PianoAcousticId id) noexcept {
    const auto index = static_cast<std::size_t>(id);
    return pianoAcousticDescriptors[index < pianoAcousticDescriptors.size() ? index : 0];
}

// NaN compares false against every bound, so an unguarded pass-through would
// reach the enum static_cast<int> downstream (UB). Collapse it to the default.
[[nodiscard]] constexpr bool isNanValue(double value) noexcept {
    return value != value;
}

/// NaN collapses to defaultValue; infinities clamp to the bounds like any
/// other out-of-range value.
[[nodiscard]] constexpr double clampPianoAcousticValue(const PianoAcousticDescriptor& descriptor,
                                                       double value) noexcept {
    if (isNanValue(value)) {
        return descriptor.defaultValue;
    }
    if (value < descriptor.minValue) {
        return descriptor.minValue;
    }
    if (value > descriptor.maxValue) {
        return descriptor.maxValue;
    }
    return value;
}

/// Display domain of a descriptor: uiScale converts the model value to the
/// number the widget shows, and back. Step is the model quantum, so the
/// displayed quantum is uiStep * uiScale.
///
/// The forward conversion is evaluated in float precision for float32
/// parameters, exactly like the historic percent readback. That matters at
/// half steps: 0.005f * 100.0f is exactly 0.5f and snaps up to 1%, while
/// double arithmetic yields 0.49999998882 and snaps down to 0%, showing an
/// empty slider for a non-zero reverb level.
[[nodiscard]] constexpr double pianoAcousticDisplayValue(const PianoAcousticDescriptor& descriptor,
                                                         double modelValue) noexcept {
    if (descriptor.kind == PianoAcousticKind::float64) {
        return modelValue * descriptor.uiScale;
    }
    return static_cast<double>(static_cast<float>(modelValue) * static_cast<float>(descriptor.uiScale));
}

[[nodiscard]] constexpr double pianoAcousticModelValue(const PianoAcousticDescriptor& descriptor,
                                                       double displayValue) noexcept {
    return displayValue / descriptor.uiScale;
}

[[nodiscard]] constexpr double pianoAcousticDisplayStep(const PianoAcousticDescriptor& descriptor) noexcept {
    return descriptor.uiStep * descriptor.uiScale;
}

/// Decimals derived from the displayed step, so the text box never claims more
/// precision than the slider can produce: 1% -> 0, 0.1 Hz -> 1, 0.01 -> 2.
/// Text-box suffix for a sliders display unit. Kept here so the UI never
/// re-derives a unit from storage width.
[[nodiscard]] constexpr std::string_view
pianoAcousticDisplaySuffix(const PianoAcousticDescriptor& descriptor) noexcept {
    switch (descriptor.displayUnit) {
    case PianoAcousticUnit::percent:
        return "%";
    case PianoAcousticUnit::hertz:
        return " Hz";
    case PianoAcousticUnit::raw:
        return {};
    }
    return {};
}

[[nodiscard]] constexpr int pianoAcousticDisplayDecimals(const PianoAcousticDescriptor& descriptor) noexcept {
    const auto step = pianoAcousticDisplayStep(descriptor);
    if (!(step > 0.0)) {
        return 0;
    }
    if (step >= 1.0 - 1e-9) {
        return 0;
    }
    if (step >= 0.1 - 1e-9) {
        return 1;
    }
    return 2;
}

} // namespace devpiano::audio
