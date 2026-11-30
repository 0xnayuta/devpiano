#include <JuceHeader.h>

#include "Audio/AcousticSnapshot.h"
#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Locale/LocaleManager.h"
#include "Settings/PianoAcousticParameterMapping.h"
#include "Settings/SettingsStore.h"
#include "TestHelpers.h"

#include <string_view>

namespace {

[[nodiscard]] juce::String toJuceString(std::string_view value) {
    return { value.data(), value.size() };
}

class PianoAcousticParameterDescriptorTest final : public juce::UnitTest {
public:
    PianoAcousticParameterDescriptorTest()
        : juce::UnitTest("PianoAcousticParameterDescriptor", "DevPiano/Settings") {
    }

    void runTest() override {
        beginTest("descriptor table is complete and identifiers are unique");
        expectEquals(devpiano::audio::pianoAcousticDescriptors.size(), static_cast<std::size_t>(16));
        for (std::size_t outer = 0; outer < devpiano::audio::pianoAcousticDescriptors.size(); ++outer) {
            const auto& outerDescriptor = devpiano::audio::pianoAcousticDescriptors[outer];
            expect(outerDescriptor.canonicalId.data() != nullptr);
            for (std::size_t inner = outer + 1; inner < devpiano::audio::pianoAcousticDescriptors.size(); ++inner) {
                const auto& innerDescriptor = devpiano::audio::pianoAcousticDescriptors[inner];
                expect(outerDescriptor.canonicalId != innerDescriptor.canonicalId, "canonical id must be unique");
                expect(outerDescriptor.settingsKey != innerDescriptor.settingsKey, "settings key must be unique");
                expect(outerDescriptor.presetKey != innerDescriptor.presetKey, "preset key must be unique");
                expect(outerDescriptor.snapshotKey != innerDescriptor.snapshotKey, "snapshot key must be unique");
                expect(outerDescriptor.editingProperty != innerDescriptor.editingProperty,
                       "editing property must be unique");
            }
        }

        beginTest("descriptor table covers PianoStyleParameters fields");
        const auto hasDescriptor = [&](devpiano::audio::PianoAcousticId id) {
            const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
            return descriptor.styleIdentity;
        };
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::brightness));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::hammerHardness));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::hammerVoicing));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::resonance));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::stretchTuningEnabled));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::duplexResonance));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::lidPosition));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::feltAgeingAmount));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::reverbSpace));
        expect(hasDescriptor(devpiano::audio::PianoAcousticId::reverbWet));
        expect(!hasDescriptor(devpiano::audio::PianoAcousticId::pedalNoiseLevel));
        expect(!hasDescriptor(devpiano::audio::PianoAcousticId::unaCorda));

        beginTest("view mapping round-trips scalar acoustic values");
        SettingsModel::PerformanceSettingsView original;
        original.pianoBrightness = 0.25f;
        original.pianoHammerHardness = 0.75f;
        original.pianoResonance = 0.35f;
        original.lidPosition = SettingsModel::LidPosition::halfStick;
        original.touchVelocityCurve = devpiano::input::TouchVelocityCurve::wideDynamic;
        original.unaCorda = true;
        original.temperament = devpiano::audio::Temperament::just;
        original.referencePitchA4 = 432.0;
        original.soundPerspective = devpiano::audio::SoundPerspective::audience;
        original.reverbSpace = devpiano::audio::ReverbSpace::concertHall;
        original.reverbWet = 0.4f;
        original.pedalNoiseLevel = 0.8f;
        original.feltAgeingAmount = 0.2f;
        original.stretchTuningEnabled = false;
        original.duplexResonance = 0.3f;

        const auto& descriptors = devpiano::audio::pianoAcousticDescriptors;
        for (const auto& descriptor : descriptors) {
            const auto value = devpiano::settings::readPianoAcousticValue(original, descriptor.id);
            expectWithinAbsoluteError(value, devpiano::audio::clampPianoAcousticValue(descriptor, value), 1e-9,
                                      toJuceString(descriptor.canonicalId));
        }

        SettingsModel::PerformanceSettingsView written;
        for (const auto& descriptor : descriptors) {
            devpiano::settings::writePianoAcousticValue(
                written, descriptor.id, devpiano::settings::readPianoAcousticValue(original, descriptor.id));
        }
        expectWithinAbsoluteError(written.pianoBrightness, 0.25f, 1e-6f);
        expectWithinAbsoluteError(written.pianoHammerHardness, 0.75f, 1e-6f);
        expectWithinAbsoluteError(written.pianoResonance, 0.35f, 1e-6f);
        expect(written.lidPosition == SettingsModel::LidPosition::halfStick);
        expect(written.touchVelocityCurve == devpiano::input::TouchVelocityCurve::wideDynamic);
        expect(written.unaCorda);
        expect(written.temperament == devpiano::audio::Temperament::just);
        expectWithinAbsoluteError(written.referencePitchA4, 432.0, 1e-9);
        expect(written.soundPerspective == devpiano::audio::SoundPerspective::audience);
        expect(written.reverbSpace == devpiano::audio::ReverbSpace::concertHall);
        expectWithinAbsoluteError(written.reverbWet, 0.4f, 1e-6f);
        expectWithinAbsoluteError(written.pedalNoiseLevel, 0.8f, 1e-6f);
        expectWithinAbsoluteError(written.feltAgeingAmount, 0.2f, 1e-6f);
        expect(!written.stretchTuningEnabled);
        expectWithinAbsoluteError(written.duplexResonance, 0.3f, 1e-6f);

        beginTest("style identity mapping round-trips");
        const auto style = devpiano::settings::pianoStyleParametersFromView(original);
        expectWithinAbsoluteError(style.brightness, 0.25f, 1e-6f);
        expectWithinAbsoluteError(style.hammerHardness, 0.75f, 1e-6f);
        expect(devpiano::audio::isSameHammerVoicing(style.hammerVoicing, original.hammerVoicing));
        expectWithinAbsoluteError(style.resonance, 0.35f, 1e-6f);
        expect(style.stretchTuningEnabled == original.stretchTuningEnabled);
        expectWithinAbsoluteError(style.duplexResonance, 0.3f, 1e-6f);
        expect(style.lidPosition == static_cast<std::uint8_t>(original.lidPosition));
        expectWithinAbsoluteError(style.feltAgeingAmount, 0.2f, 1e-6f);
        expect(style.reverbSpace == static_cast<std::uint8_t>(original.reverbSpace));
        expectWithinAbsoluteError(style.reverbWet, 0.4f, 1e-6f);

        SettingsModel::PerformanceSettingsView restored;
        devpiano::settings::applyPianoStyleParametersToView(restored, style);
        expectWithinAbsoluteError(restored.pianoBrightness, original.pianoBrightness, 1e-6f);
        expectWithinAbsoluteError(restored.pianoHammerHardness, original.pianoHammerHardness, 1e-6f);
        expect(devpiano::audio::isSameHammerVoicing(restored.hammerVoicing, original.hammerVoicing));
        expectWithinAbsoluteError(restored.pianoResonance, original.pianoResonance, 1e-6f);
        expect(restored.stretchTuningEnabled == original.stretchTuningEnabled);
        expectWithinAbsoluteError(restored.duplexResonance, original.duplexResonance, 1e-6f);
        expect(restored.lidPosition == original.lidPosition);
        expectWithinAbsoluteError(restored.feltAgeingAmount, original.feltAgeingAmount, 1e-6f);
        expect(restored.reverbSpace == original.reverbSpace);
        expectWithinAbsoluteError(restored.reverbWet, original.reverbWet, 1e-6f);

        beginTest("AcousticSnapshot defaults follow descriptor defaults");
        {
            const devpiano::audio::AcousticSnapshot snapshot;
            const auto defaultOf = [](devpiano::audio::PianoAcousticId id) {
                return devpiano::audio::pianoAcousticDescriptor(id).defaultValue;
            };
            expectWithinAbsoluteError(static_cast<double>(snapshot.brightness),
                                      defaultOf(devpiano::audio::PianoAcousticId::brightness), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.hammerHardness),
                                      defaultOf(devpiano::audio::PianoAcousticId::hammerHardness), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.resonance),
                                      defaultOf(devpiano::audio::PianoAcousticId::resonance), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.lidPosition),
                                      defaultOf(devpiano::audio::PianoAcousticId::lidPosition), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.temperament),
                                      defaultOf(devpiano::audio::PianoAcousticId::temperament), 1e-6);
            expectWithinAbsoluteError(snapshot.referencePitchA4,
                                      defaultOf(devpiano::audio::PianoAcousticId::referencePitchA4), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.soundPerspective),
                                      defaultOf(devpiano::audio::PianoAcousticId::soundPerspective), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.reverbSpace),
                                      defaultOf(devpiano::audio::PianoAcousticId::reverbSpace), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.reverbWet),
                                      defaultOf(devpiano::audio::PianoAcousticId::reverbWet), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.pedalNoiseLevel),
                                      defaultOf(devpiano::audio::PianoAcousticId::pedalNoiseLevel), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.feltAgeingAmount),
                                      defaultOf(devpiano::audio::PianoAcousticId::feltAgeingAmount), 1e-6);
            expectWithinAbsoluteError(snapshot.stretchTuningEnabled ? 1.0 : 0.0,
                                      defaultOf(devpiano::audio::PianoAcousticId::stretchTuningEnabled), 1e-6);
            expectWithinAbsoluteError(static_cast<double>(snapshot.duplexResonance),
                                      defaultOf(devpiano::audio::PianoAcousticId::duplexResonance), 1e-6);
            expectWithinAbsoluteError(snapshot.unaCorda ? 1.0 : 0.0,
                                      defaultOf(devpiano::audio::PianoAcousticId::unaCorda), 1e-6);
        }

        beginTest("SettingsStore round-trips every descriptor settings key");
        {
            devpiano::test::ScopedTempDir tempDir("acoustic-descriptor-store");
            const auto settingsFile = tempDir.getChildFile("descriptor.settings");
            SettingsModel original;
            original.pianoBrightness = 0.23f;
            original.pianoHammerHardness = 0.74f;
            original.pianoResonance = 0.91f;
            original.hammerVoicing.anchors[0].hardnessDelta = 0.18f;
            original.hammerVoicing.anchors[2].loudnessDeltaDb = 5.5f;
            original.lidPosition = SettingsModel::LidPosition::closed;
            original.touchVelocityCurve = devpiano::input::TouchVelocityCurve::wideDynamic;
            original.unaCorda = true;
            original.temperament = devpiano::audio::Temperament::just;
            original.referencePitchA4 = 442.0;
            original.soundPerspective = devpiano::audio::SoundPerspective::audience;
            original.reverbSpace = devpiano::audio::ReverbSpace::concertHall;
            original.reverbWet = 0.62f;
            original.pedalNoiseLevel = 0.81f;
            original.feltAgeingAmount = 0.44f;
            original.stretchTuningEnabled = false;
            original.duplexResonance = 0.37f;

            SettingsStore store(settingsFile);
            expect(store.save(original), "settings must save");
            SettingsModel loaded;
            store.load(loaded);

            expectWithinAbsoluteError(loaded.pianoBrightness, 0.23f, 1e-6f);
            expectWithinAbsoluteError(loaded.pianoHammerHardness, 0.74f, 1e-6f);
            expectWithinAbsoluteError(loaded.pianoResonance, 0.91f, 1e-6f);
            expect(devpiano::audio::isSameHammerVoicing(loaded.hammerVoicing, original.hammerVoicing));
            expect(loaded.lidPosition == SettingsModel::LidPosition::closed);
            expect(loaded.touchVelocityCurve == devpiano::input::TouchVelocityCurve::wideDynamic);
            expect(loaded.unaCorda);
            expect(loaded.temperament == devpiano::audio::Temperament::just);
            expectWithinAbsoluteError(loaded.referencePitchA4, 442.0, 1e-9);
            expect(loaded.soundPerspective == devpiano::audio::SoundPerspective::audience);
            expect(loaded.reverbSpace == devpiano::audio::ReverbSpace::concertHall);
            expectWithinAbsoluteError(loaded.reverbWet, 0.62f, 1e-6f);
            expectWithinAbsoluteError(loaded.pedalNoiseLevel, 0.81f, 1e-6f);
            expectWithinAbsoluteError(loaded.feltAgeingAmount, 0.44f, 1e-6f);
            expect(!loaded.stretchTuningEnabled);
            expectWithinAbsoluteError(loaded.duplexResonance, 0.37f, 1e-6f);
        }

        beginTest("descriptor locale keys resolve in zh-CN");
        {
            devpiano::test::ScopedLocaleReset localeGuard;
            devpiano::locale::activate(devpiano::locale::Language::zhCN);
            for (const auto& descriptor : devpiano::audio::pianoAcousticDescriptors) {
                if (!descriptor.mainLocaleKey.empty()) {
                    const auto source = toJuceString(descriptor.mainLocaleKey);
                    expectNotEquals(juce::translate(source), source, "main locale key must have a zh-CN translation");
                }
                if (!descriptor.settingsLocaleKey.empty()) {
                    const auto source = toJuceString(descriptor.settingsLocaleKey);
                    expectNotEquals(juce::translate(source), source,
                                    "settings locale key must have a zh-CN translation");
                }
            }
        }
    }
};

} // namespace

static PianoAcousticParameterDescriptorTest pianoAcousticParameterDescriptorTest;
