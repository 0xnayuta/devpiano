#pragma once

#include "../Audio/PianoAcousticParameterDescriptors.h"
#include "../Audio/PianoStyle.h"
#include "SettingsModel.h"

#include <cstdint>

namespace devpiano::settings {

// Typed accessors for the piano acoustic descriptor table. Enum parameters
// intentionally return their stable numeric value; UI and persistence layers
// keep their own enum-type conversions.
//
// The scalar accessors address exactly the parameters accepted by
// isScalarPianoAcousticParameterId. hammerVoicing is a three-anchor structure
// and uses the dedicated HammerVoicing helpers; read returns 0 and write
// returns false for it, so a table-wide sweep cannot silently drop voicing.
[[nodiscard]] inline double readPianoAcousticValue(const SettingsModel::PerformanceSettingsView& view,
                                                   devpiano::audio::PianoAcousticId id) {
    switch (id) {
    case devpiano::audio::PianoAcousticId::brightness:
        return static_cast<double>(view.pianoBrightness);
    case devpiano::audio::PianoAcousticId::hammerHardness:
        return static_cast<double>(view.pianoHammerHardness);
    case devpiano::audio::PianoAcousticId::resonance:
        return static_cast<double>(view.pianoResonance);
    case devpiano::audio::PianoAcousticId::lidPosition:
        return static_cast<double>(static_cast<std::uint8_t>(view.lidPosition));
    case devpiano::audio::PianoAcousticId::touchVelocityCurve:
        return static_cast<double>(static_cast<std::uint8_t>(view.touchVelocityCurve));
    case devpiano::audio::PianoAcousticId::unaCorda:
        return view.unaCorda ? 1.0 : 0.0;
    case devpiano::audio::PianoAcousticId::temperament:
        return static_cast<double>(static_cast<std::uint8_t>(view.temperament));
    case devpiano::audio::PianoAcousticId::referencePitchA4:
        return view.referencePitchA4;
    case devpiano::audio::PianoAcousticId::soundPerspective:
        return static_cast<double>(static_cast<std::uint8_t>(view.soundPerspective));
    case devpiano::audio::PianoAcousticId::reverbSpace:
        return static_cast<double>(static_cast<std::uint8_t>(view.reverbSpace));
    case devpiano::audio::PianoAcousticId::reverbWet:
        return static_cast<double>(view.reverbWet);
    case devpiano::audio::PianoAcousticId::pedalNoiseLevel:
        return static_cast<double>(view.pedalNoiseLevel);
    case devpiano::audio::PianoAcousticId::feltAgeingAmount:
        return static_cast<double>(view.feltAgeingAmount);
    case devpiano::audio::PianoAcousticId::stretchTuningEnabled:
        return view.stretchTuningEnabled ? 1.0 : 0.0;
    case devpiano::audio::PianoAcousticId::duplexResonance:
        return static_cast<double>(view.duplexResonance);
    case devpiano::audio::PianoAcousticId::hammerVoicing:
    case devpiano::audio::PianoAcousticId::count:
        break;
    }
    return 0.0;
}

/// Returns false without touching `view` when `id` is not a scalar parameter,
/// so callers can tell "not addressable" apart from "written".
[[nodiscard]] inline bool writePianoAcousticValue(SettingsModel::PerformanceSettingsView& view,
                                                  devpiano::audio::PianoAcousticId id, double value) {
    if (!devpiano::audio::isScalarPianoAcousticParameterId(id)) {
        return false;
    }
    // clampPianoAcousticValue maps NaN to defaultValue, so the enum casts below
    // can never receive a non-finite value.
    const auto clamped = devpiano::audio::clampPianoAcousticValue(devpiano::audio::pianoAcousticDescriptor(id), value);
    switch (id) {
    case devpiano::audio::PianoAcousticId::brightness:
        view.pianoBrightness = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::hammerHardness:
        view.pianoHammerHardness = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::resonance:
        view.pianoResonance = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::lidPosition:
        view.lidPosition = static_cast<SettingsModel::LidPosition>(static_cast<int>(clamped));
        return true;
    case devpiano::audio::PianoAcousticId::touchVelocityCurve:
        view.touchVelocityCurve = static_cast<devpiano::input::TouchVelocityCurve>(static_cast<int>(clamped));
        return true;
    case devpiano::audio::PianoAcousticId::unaCorda:
        view.unaCorda = clamped != 0.0;
        return true;
    case devpiano::audio::PianoAcousticId::temperament:
        view.temperament = static_cast<devpiano::audio::Temperament>(static_cast<int>(clamped));
        return true;
    case devpiano::audio::PianoAcousticId::referencePitchA4:
        // The descriptor range already equals TemperamentEngine's reference pitch
        // range, so no second clamp is needed here.
        view.referencePitchA4 = clamped;
        return true;
    case devpiano::audio::PianoAcousticId::soundPerspective:
        view.soundPerspective = static_cast<devpiano::audio::SoundPerspective>(static_cast<int>(clamped));
        return true;
    case devpiano::audio::PianoAcousticId::reverbSpace:
        view.reverbSpace = static_cast<devpiano::audio::ReverbSpace>(static_cast<int>(clamped));
        return true;
    case devpiano::audio::PianoAcousticId::reverbWet:
        view.reverbWet = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::pedalNoiseLevel:
        view.pedalNoiseLevel = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::feltAgeingAmount:
        view.feltAgeingAmount = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::stretchTuningEnabled:
        view.stretchTuningEnabled = clamped != 0.0;
        return true;
    case devpiano::audio::PianoAcousticId::duplexResonance:
        view.duplexResonance = static_cast<float>(clamped);
        return true;
    case devpiano::audio::PianoAcousticId::hammerVoicing:
    case devpiano::audio::PianoAcousticId::count:
        return false;
    }
    return false;
}

[[nodiscard]] inline bool writePianoAcousticValue(SettingsModel& model, devpiano::audio::PianoAcousticId id,
                                                  double value) {
    auto view = model.getPerformanceSettingsView();
    if (!writePianoAcousticValue(view, id, value)) {
        return false;
    }
    model.applyPerformanceSettingsView(view);
    return true;
}

[[nodiscard]] inline devpiano::audio::PianoStyleParameters
pianoStyleParametersFromView(const SettingsModel::PerformanceSettingsView& view) {
    return { .brightness = view.pianoBrightness,
             .hammerHardness = view.pianoHammerHardness,
             .hammerVoicing = view.hammerVoicing,
             .resonance = view.pianoResonance,
             .stretchTuningEnabled = view.stretchTuningEnabled,
             .duplexResonance = view.duplexResonance,
             .lidPosition = static_cast<std::uint8_t>(view.lidPosition),
             .feltAgeingAmount = view.feltAgeingAmount,
             .reverbSpace = static_cast<std::uint8_t>(view.reverbSpace),
             .reverbWet = view.reverbWet };
}

[[nodiscard]] inline devpiano::audio::PianoStyleParameters pianoStyleParametersFromView(const SettingsModel& model) {
    return pianoStyleParametersFromView(model.getPerformanceSettingsView());
}

inline void applyPianoStyleParametersToView(SettingsModel::PerformanceSettingsView& view,
                                            const devpiano::audio::PianoStyleParameters& parameters) {
    // Style tables are trusted constants, but routing through the scalar writer
    // keeps one clamp/cast path for every acoustic value. Every id here is
    // scalar by construction, so the status is intentionally discarded.
    const auto write = [&view](devpiano::audio::PianoAcousticId id, double value) {
        (void)writePianoAcousticValue(view, id, value);
    };
    write(devpiano::audio::PianoAcousticId::brightness, parameters.brightness);
    write(devpiano::audio::PianoAcousticId::hammerHardness, parameters.hammerHardness);
    view.hammerVoicing = parameters.hammerVoicing;
    write(devpiano::audio::PianoAcousticId::resonance, parameters.resonance);
    write(devpiano::audio::PianoAcousticId::stretchTuningEnabled, parameters.stretchTuningEnabled ? 1.0 : 0.0);
    write(devpiano::audio::PianoAcousticId::duplexResonance, parameters.duplexResonance);
    write(devpiano::audio::PianoAcousticId::lidPosition, parameters.lidPosition);
    write(devpiano::audio::PianoAcousticId::feltAgeingAmount, parameters.feltAgeingAmount);
    write(devpiano::audio::PianoAcousticId::reverbSpace, parameters.reverbSpace);
    write(devpiano::audio::PianoAcousticId::reverbWet, parameters.reverbWet);
}

inline void applyPianoStyleParametersToView(SettingsModel& model,
                                            const devpiano::audio::PianoStyleParameters& parameters) {
    auto view = model.getPerformanceSettingsView();
    applyPianoStyleParametersToView(view, parameters);
    model.applyPerformanceSettingsView(view);
}

} // namespace devpiano::settings
