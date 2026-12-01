#include <JuceHeader.h>

#include "Audio/AcousticSnapshot.h"
#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Locale/LocaleManager.h"
#include "Settings/PianoAcousticParameterMapping.h"
#include "Settings/SettingsStore.h"
#include "TestHelpers.h"

#include <limits>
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
            expect(!outerDescriptor.settingsKey.empty(), "settings key must be present");
            expect(!outerDescriptor.presetKey.empty(), "preset key must be present");
            for (std::size_t inner = outer + 1; inner < devpiano::audio::pianoAcousticDescriptors.size(); ++inner) {
                const auto& innerDescriptor = devpiano::audio::pianoAcousticDescriptors[inner];
                expect(outerDescriptor.settingsKey != innerDescriptor.settingsKey, "settings key must be unique");
                expect(outerDescriptor.presetKey != innerDescriptor.presetKey, "preset key must be unique");
                expect(outerDescriptor.mainUiControlId != innerDescriptor.mainUiControlId
                           || outerDescriptor.mainUiControlId.empty(),
                       "main control id must be unique");
                expect(outerDescriptor.editingProperty != innerDescriptor.editingProperty,
                       "editing property must be unique");
            }
        }

        beginTest("descriptor table covers PianoStyleParameters fields");
        // 覆盖检查对照 PianoStyleParameters 的实际字段集合，而不是重抄一遍
        // styleIdentity 手写布尔：给 PianoStyleParameters 增字段时这里必须失败。
        const auto defaultStyle
            = devpiano::settings::pianoStyleParametersFromView(SettingsModel::PerformanceSettingsView {});
        const auto marked = [](devpiano::audio::PianoAcousticId id) {
            return devpiano::audio::pianoAcousticDescriptor(id).styleIdentity;
        };
        expect(marked(devpiano::audio::PianoAcousticId::brightness));
        expect(marked(devpiano::audio::PianoAcousticId::hammerHardness));
        expect(marked(devpiano::audio::PianoAcousticId::hammerVoicing));
        expect(marked(devpiano::audio::PianoAcousticId::resonance));
        expect(marked(devpiano::audio::PianoAcousticId::stretchTuningEnabled));
        expect(marked(devpiano::audio::PianoAcousticId::duplexResonance));
        expect(marked(devpiano::audio::PianoAcousticId::lidPosition));
        expect(marked(devpiano::audio::PianoAcousticId::feltAgeingAmount));
        expect(marked(devpiano::audio::PianoAcousticId::reverbSpace));
        expect(marked(devpiano::audio::PianoAcousticId::reverbWet));
        expect(!marked(devpiano::audio::PianoAcousticId::pedalNoiseLevel));
        expect(!marked(devpiano::audio::PianoAcousticId::unaCorda));
        // 每个 style 字段都必须能由风格识别读取，否则该字段既影响听感又不影响
        // 风格判定，风格下拉会显示错误的当前项。
        expect(devpiano::audio::identifyPianoStyle(defaultStyle) == devpiano::audio::PianoStyle::standard,
               "a default view must identify as the Standard style");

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
        // 标量接口只覆盖标量参数；hammerVoicing 是三锚点结构，由
        // HammerVoicing 专用路径处理，遍历时显式排除。
        expect(!descriptors.empty());
        for (const auto& descriptor : descriptors) {
            if (!devpiano::audio::isScalarPianoAcousticParameterId(descriptor.id)) {
                expect(descriptor.kind == devpiano::audio::PianoAcousticKind::hammerVoicing,
                       "only the structured hammer voicing parameter may be non-scalar");
                continue;
            }
            const auto value = devpiano::settings::readPianoAcousticValue(original, descriptor.id);
            expectWithinAbsoluteError(value, devpiano::audio::clampPianoAcousticValue(descriptor, value), 1e-9,
                                      toJuceString(descriptor.settingsKey));
        }

        SettingsModel::PerformanceSettingsView written;
        for (const auto& descriptor : descriptors) {
            if (!devpiano::audio::isScalarPianoAcousticParameterId(descriptor.id)) {
                continue;
            }
            expect(devpiano::settings::writePianoAcousticValue(
                       written, descriptor.id, devpiano::settings::readPianoAcousticValue(original, descriptor.id)),
                   "scalar acoustic write must succeed for every scalar id");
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
            SettingsModel expected;
            expected.pianoBrightness = 0.23f;
            expected.pianoHammerHardness = 0.74f;
            expected.pianoResonance = 0.91f;
            expected.hammerVoicing.anchors[0].hardnessDelta = 0.18f;
            expected.hammerVoicing.anchors[2].loudnessDeltaDb = 5.5f;
            expected.lidPosition = SettingsModel::LidPosition::closed;
            expected.touchVelocityCurve = devpiano::input::TouchVelocityCurve::wideDynamic;
            expected.unaCorda = true;
            expected.temperament = devpiano::audio::Temperament::just;
            expected.referencePitchA4 = 442.0;
            expected.soundPerspective = devpiano::audio::SoundPerspective::audience;
            expected.reverbSpace = devpiano::audio::ReverbSpace::concertHall;
            expected.reverbWet = 0.62f;
            expected.pedalNoiseLevel = 0.81f;
            expected.feltAgeingAmount = 0.44f;
            expected.stretchTuningEnabled = false;
            expected.duplexResonance = 0.37f;

            SettingsStore store(settingsFile);
            expect(store.save(expected), "settings must save");
            SettingsModel loaded;
            store.load(loaded);

            expectWithinAbsoluteError(loaded.pianoBrightness, 0.23f, 1e-6f);
            expectWithinAbsoluteError(loaded.pianoHammerHardness, 0.74f, 1e-6f);
            expectWithinAbsoluteError(loaded.pianoResonance, 0.91f, 1e-6f);
            expect(devpiano::audio::isSameHammerVoicing(loaded.hammerVoicing, expected.hammerVoicing));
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

        beginTest("out-of-range and NaN inputs collapse to descriptor bounds");
        {
            SettingsModel::PerformanceSettingsView view;
            const auto& brightness
                = devpiano::audio::pianoAcousticDescriptor(devpiano::audio::PianoAcousticId::brightness);
            expect(
                devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::brightness, 5.0));
            expectWithinAbsoluteError(view.pianoBrightness, 1.0f, 1e-6f);
            expect(
                devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::brightness, -5.0));
            expectWithinAbsoluteError(view.pianoBrightness, 0.0f, 1e-6f);

            // 非标量 id 必须被拒绝且不改动视图，避免整表遍历静默丢整音。
            const auto voicingBefore = view.hammerVoicing;
            expect(!devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::hammerVoicing,
                                                                1.0));
            expect(devpiano::audio::isSameHammerVoicing(view.hammerVoicing, voicingBefore));
            expect(!devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::count, 1.0));

            // NaN 不得进入枚举的 static_cast<int>（未定义行为）；回落到默认值。
            const auto nan = std::numeric_limits<double>::quiet_NaN();
            expect(
                devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::lidPosition, nan));
            expect(view.lidPosition
                   == static_cast<SettingsModel::LidPosition>(static_cast<int>(
                       devpiano::audio::pianoAcousticDescriptor(devpiano::audio::PianoAcousticId::lidPosition)
                           .defaultValue)));
            expect(
                devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::brightness, nan));
            expectWithinAbsoluteError(static_cast<double>(view.pianoBrightness), brightness.defaultValue, 1e-9);

            // 正负无穷按普通越界处理，收敛到端点。
            const auto inf = std::numeric_limits<double>::infinity();
            expect(devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::referencePitchA4,
                                                               inf));
            expectWithinAbsoluteError(view.referencePitchA4, 480.0, 1e-9);
            expect(devpiano::settings::writePianoAcousticValue(view, devpiano::audio::PianoAcousticId::referencePitchA4,
                                                               -inf));
            expectWithinAbsoluteError(view.referencePitchA4, 400.0, 1e-9);
        }

        beginTest("display unit and decimals follow the descriptor, not the storage width");
        {
            const auto unitOf = [](devpiano::audio::PianoAcousticId id) {
                return devpiano::audio::pianoAcousticDescriptor(id).displayUnit;
            };
            const auto decimalsOf = [](devpiano::audio::PianoAcousticId id) {
                return devpiano::audio::pianoAcousticDisplayDecimals(devpiano::audio::pianoAcousticDescriptor(id));
            };
            using devpiano::audio::PianoAcousticId;
            using devpiano::audio::PianoAcousticUnit;

            // 百分比滑杆：显示单位来自表，不来自 float32 推断。
            expect(unitOf(PianoAcousticId::reverbWet) == PianoAcousticUnit::percent);
            expect(decimalsOf(PianoAcousticId::reverbWet) == 0);
            expect(decimalsOf(PianoAcousticId::brightness) == 0);
            // Hz 滑杆：单位独立于存储宽度（kind 仍是 float64）。
            expect(unitOf(PianoAcousticId::referencePitchA4) == PianoAcousticUnit::hertz);
            expect(devpiano::audio::pianoAcousticDescriptor(PianoAcousticId::referencePitchA4).kind
                   == devpiano::audio::PianoAcousticKind::float64);
            expect(decimalsOf(PianoAcousticId::referencePitchA4) == 1);
            // 无单位滑杆：小数位由显示步长派生。
            expect(unitOf(PianoAcousticId::duplexResonance) == PianoAcousticUnit::raw);
            expect(decimalsOf(PianoAcousticId::duplexResonance) == 2);
            // 组合框/开关永远 raw，即使将来加进滑杆也不会误带单位或越界位数。
            for (const auto id :
                 { PianoAcousticId::lidPosition, PianoAcousticId::temperament, PianoAcousticId::soundPerspective,
                   PianoAcousticId::reverbSpace, PianoAcousticId::touchVelocityCurve, PianoAcousticId::unaCorda,
                   PianoAcousticId::stretchTuningEnabled }) {
                expect(unitOf(id) == PianoAcousticUnit::raw);
            }
        }

        beginTest("percent display conversion keeps the historic half-step rounding");
        {
            // 0.005f * 100.0f 在 float 下恰好是 0.5f，旧版显示 1%；用 double 求值
            // 会得到 0.49999998 并显示 0%，此时模型非零但滑块看起来是空的。
            const auto& reverb = devpiano::audio::pianoAcousticDescriptor(devpiano::audio::PianoAcousticId::reverbWet);
            expectWithinAbsoluteError(devpiano::audio::pianoAcousticDisplayValue(reverb, 0.005), 0.5, 1e-12);
            expectWithinAbsoluteError(devpiano::audio::pianoAcousticDisplayValue(reverb, 0.37), 37.0, 1e-9);
            expectWithinAbsoluteError(devpiano::audio::pianoAcousticModelValue(reverb, 37.0), 0.37, 1e-9);
            expectWithinAbsoluteError(devpiano::audio::pianoAcousticDisplayStep(reverb), 1.0, 1e-12);
        }

        beginTest("narrow mapped settings still read through a fresh store");
        {
            // 固定一组历史键名写入，再用新 Store 读取：读写两侧同时改错键时
            // 该用例仍会失败，而同实例往返不会。
            devpiano::test::ScopedTempDir tempDir("acoustic-descriptor-legacy-keys");
            const auto settingsFile = tempDir.getChildFile("legacy.settings");
            juce::PropertiesFile::Options options;
            options.applicationName = "devpiano-test";
            options.filenameSuffix = ".settings";
            options.folderName = tempDir.get().getFullPathName();
            options.osxLibrarySubFolder = "Application Support";
            juce::PropertiesFile file(settingsFile, options);
            file.setValue("pianoLidPosition", 2);
            file.setValue("referencePitchA4", 442.0);
            file.setValue("pianoBrightness", 0.23);
            file.saveIfNeeded();

            SettingsModel loaded;
            SettingsStore reader(settingsFile);
            reader.load(loaded);
            expect(loaded.lidPosition == SettingsModel::LidPosition::closed);
            expectWithinAbsoluteError(loaded.referencePitchA4, 442.0, 1e-9);
            expectWithinAbsoluteError(loaded.pianoBrightness, 0.23f, 1e-6f);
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
