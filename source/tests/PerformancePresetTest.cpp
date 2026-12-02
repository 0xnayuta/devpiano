#include <JuceHeader.h>

#include "Audio/HammerVoicing.h"
#include "Core/MusicTheory.h"
#include "Input/KeyboardMidiMapper.h"
#include "Layout/PerformancePreset.h"
#include "TestHelpers.h"

using namespace devpiano::layout;
using namespace devpiano::midi;

// =============================================================================
// Tests for PerformancePreset persistence (AUDIT TEST-003):
//   - save → load round-trip of every field (including all 128 custom key
//     labels and colours)
//   - sanitisePresetFileName special characters / trimming / empty fallback
//   - resolvePresetFile canonical name-to-path derivation
//   - corrupt or invalid files return nullopt
//   - formatVersion mismatch rejection
// =============================================================================

namespace {

// 构造一个全字段填充的预设（round-trip 用）。
PerformancePreset makeFullPreset() {
    PerformancePreset p;
    p.uuid = "12345678-1234-5678-1234-567812345678";
    p.name = "My Preset";
    p.layout.id = "user.test";
    p.layout.name = "Test Layout";
    p.layout.bindings = {
        { 65, "A", { devpiano::core::KeyActionType::note, devpiano::core::KeyTrigger::keyDown, 60, 1, 1.0f } },
        { 83, "S", { devpiano::core::KeyActionType::note, devpiano::core::KeyTrigger::keyDown, 62, 1, 0.9f } },
    };
    p.channelMatrix.active = true;
    p.channelMatrix.channels[0].outputChannel = 5;
    p.channelMatrix.channels[0].transpose = 3;
    p.channelMatrix.channels[0].followKey = true;
    p.channelMatrix.channels[7].velocity = 100;
    p.keySignature = 7;
    p.midiTranspose = true;
    p.colourMode = devpiano::ui::KeyColourMode::velocity;
    p.noteDisplay = devpiano::ui::NoteDisplayMode::noteName;
    p.fadeSpeed = 0.85f;
    p.previewAlpha = 0.0f;

    p.customKeyLabels[60] = "Middle C";
    p.customKeyLabels[72] = "High C";
    p.customKeyColours[60] = juce::Colour(0xff112233);
    p.customKeyColours[72] = juce::Colour(0xff445566);
    p.layout.regionA.channel = 2;
    p.layout.regionA.transposeOffset = -5;
    p.layout.regionA.octaveShift = -1;
    p.layout.regionB.channel = 4;
    p.layout.regionB.transposeOffset = 7;
    p.layout.regionB.octaveShift = 1;
    p.layers.enabled = true;
    p.layers.pianoEnabled = true;
    p.layers.pluginEnabled = false;
    p.layers.pianoGain = 0.8f;
    p.layers.pluginGain = 0.4f;
    p.hammerVoicing.anchors[0].loudnessDeltaDb = -6.0f;
    p.hammerVoicing.anchors[1].rolloffDelta = 0.75f;
    return p;
}

void expectPresetsEqual(juce::UnitTest& ut, const PerformancePreset& a, const PerformancePreset& b) {
    ut.expectEquals(a.uuid, b.uuid);
    ut.expectEquals(a.name, b.name);
    ut.expectEquals(a.layout.id, b.layout.id);
    ut.expectEquals(a.layout.name, b.layout.name);
    ut.expectEquals(a.layout.bindings.size(), b.layout.bindings.size());
    if (a.layout.bindings.size() == b.layout.bindings.size()) {
        for (std::size_t i = 0; i < a.layout.bindings.size(); ++i) {
            ut.expectEquals(a.layout.bindings[i].keyCode, b.layout.bindings[i].keyCode);
            ut.expectEquals(a.layout.bindings[i].displayText, b.layout.bindings[i].displayText);
            ut.expect(a.layout.bindings[i].action.type == b.layout.bindings[i].action.type);
            ut.expect(a.layout.bindings[i].action.trigger == b.layout.bindings[i].action.trigger);
            ut.expectEquals(a.layout.bindings[i].action.midiNote, b.layout.bindings[i].action.midiNote);
            ut.expectEquals(a.layout.bindings[i].action.midiChannel, b.layout.bindings[i].action.midiChannel);
            ut.expectWithinAbsoluteError(a.layout.bindings[i].action.velocity, b.layout.bindings[i].action.velocity,
                                         0.0001f);
        }
    }

    ut.expect(a.channelMatrix.active == b.channelMatrix.active);
    for (std::size_t i = 0; i < 16; ++i) {
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].outputChannel),
                        static_cast<int>(b.channelMatrix.channels[i].outputChannel));
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].transpose),
                        static_cast<int>(b.channelMatrix.channels[i].transpose));
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].octaveShift),
                        static_cast<int>(b.channelMatrix.channels[i].octaveShift));
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].velocity),
                        static_cast<int>(b.channelMatrix.channels[i].velocity));
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].program),
                        static_cast<int>(b.channelMatrix.channels[i].program));
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].bankMSB),
                        static_cast<int>(b.channelMatrix.channels[i].bankMSB));
        ut.expectEquals(static_cast<int>(a.channelMatrix.channels[i].sustainCC),
                        static_cast<int>(b.channelMatrix.channels[i].sustainCC));
        ut.expect(a.channelMatrix.channels[i].followKey == b.channelMatrix.channels[i].followKey);
    }

    ut.expectEquals(a.keySignature, b.keySignature);
    ut.expect(a.midiTranspose == b.midiTranspose);
    ut.expectEquals(static_cast<int>(a.colourMode), static_cast<int>(b.colourMode));
    ut.expectEquals(static_cast<int>(a.noteDisplay), static_cast<int>(b.noteDisplay));
    ut.expectWithinAbsoluteError(a.fadeSpeed, b.fadeSpeed, 0.0001f);
    ut.expectWithinAbsoluteError(a.previewAlpha, b.previewAlpha, 0.0001f);
    ut.expect(devpiano::audio::isSameHammerVoicing(a.hammerVoicing, b.hammerVoicing), "hammer voicing must round-trip");

    for (int i = 0; i < 128; ++i) {
        ut.expectEquals(a.customKeyLabels[static_cast<std::size_t>(i)], b.customKeyLabels[static_cast<std::size_t>(i)]);
        ut.expect(a.customKeyColours[static_cast<std::size_t>(i)] == b.customKeyColours[static_cast<std::size_t>(i)]);
    }
}

} // namespace

class PerformancePresetRoundTripTest final : public juce::UnitTest {
public:
    PerformancePresetRoundTripTest()
        : juce::UnitTest("PerformancePreset: save/load round-trip", "DevPiano/Core") {
    }

    void runTest() override {
        testCase("full field round-trip survives save/load", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-roundtrip");
            auto path = tempDir.getChildFile("test.devpiano.preset");

            const auto original = makeFullPreset();
            expect(savePreset(original, path), "save must succeed");

            auto loaded = loadPreset(path);
            expect(loaded.has_value(), "load must succeed");
            if (loaded.has_value()) {
                expectPresetsEqual(*this, original, *loaded);

                // Consumer verification: loaded preset drives KeyboardMidiMapper note output
                KeyboardMidiMapper mapper;
                mapper.setKeyStatePredicate([](int) { return false; });
                juce::MidiKeyboardState state;
                mapper.setLayout(loaded->layout);
                mapper.setPartitionMode(devpiano::core::KeyboardPartitionMode::mainOnly);
                // Key 'A' is bound to 60, regionA has transposeOffset -5, octaveShift -1 -> 60 - 5 - 12 = 43, channel 2
                expect(mapper.handleKeyPressed(juce::KeyPress('A'), state));
                expect(state.isNoteOn(2, 43), "loaded regionA must transpose and route note to channel 2");
                mapper.releaseAllHeldKeys(state);
            }
        });

        testCase("savePreset appends the missing extension", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-ext");
            auto path = tempDir.getChildFile("bare-name"); // 无扩展名

            const auto original = makeFullPreset();
            expect(savePreset(original, path), "save must succeed");
            expect(path.withFileExtension("devpiano.preset").existsAsFile(), "file must get the preset extension");
        });

        testCase("loadPreset rejects a missing file", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-missing");
            expect(!loadPreset(tempDir.getChildFile("nope.devpiano.preset")).has_value());
        });

        testCase("loadPreset rejects an empty file", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-empty");
            auto path = tempDir.getChildFile("empty.devpiano.preset");
            path.replaceWithText("");
            expect(!loadPreset(path).has_value());
        });

        testCase("loadPreset rejects invalid JSON", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-badjson");
            auto path = tempDir.getChildFile("bad.devpiano.preset");
            path.replaceWithText("{ this is not json !!");
            expect(!loadPreset(path).has_value());
        });

        testCase("loadPreset rejects a non-object root", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-array");
            auto path = tempDir.getChildFile("arr.devpiano.preset");
            path.replaceWithText("[1, 2, 3]");
            expect(!loadPreset(path).has_value());
        });

        testCase("loadPreset rejects an oversized file (SEC-003)", [&] {
            devpiano::test::ScopedTempDir tempDir("oversized-preset");
            auto path = tempDir.getChildFile("huge.devpiano.preset");
            // Write > 1 MB payload
            juce::FileOutputStream out(path);
            expect(out.openedOk());
            juce::MemoryBlock block(1024 * 1024 + 128, true);
            out.write(block.getData(), block.getSize());
            out.flush();

            expect(!loadPreset(path).has_value(), "Oversized preset file (>1MB) must be rejected");
        });

        testCase("loadPreset rejects invalid version and clamps out-of-range fields (SEC-004, SEC-005)", [&] {
            devpiano::test::ScopedTempDir tempDir("compat-preset");
            auto pathInvalidVer = tempDir.getChildFile("future.devpiano.preset");
            pathInvalidVer.replaceWithText(R"({ "version": 999, "name": "Future" })");
            expect(!loadPreset(pathInvalidVer).has_value(), "Version > current must be rejected");

            auto pathLegacyVer1 = tempDir.getChildFile("v1.devpiano.preset");
            pathLegacyVer1.replaceWithText(
                R"({ "version": 1, "uuid": "11111111-2222-3333-4444-555555555555", "name": "LegacyV1" })");
            expect(!loadPreset(pathLegacyVer1).has_value(), "Version 1 preset must be rejected");

            auto pathStringVer = tempDir.getChildFile("string_ver.devpiano.preset");
            pathStringVer.replaceWithText(
                R"({ "version": "2", "uuid": "11111111-2222-3333-4444-555555555555", "name": "StringVer" })");
            expect(!loadPreset(pathStringVer).has_value(), "Non-integer version string must be rejected");

            auto pathFloatVer = tempDir.getChildFile("float_ver.devpiano.preset");
            pathFloatVer.replaceWithText(
                R"({ "version": 2.0, "uuid": "11111111-2222-3333-4444-555555555555", "name": "FloatVer" })");
            expect(!loadPreset(pathFloatVer).has_value(), "Floating point version must be rejected");

            auto pathMissingUuid = tempDir.getChildFile("missing_uuid.devpiano.preset");
            pathMissingUuid.replaceWithText(R"({ "version": 2, "name": "NoUuid" })");
            expect(!loadPreset(pathMissingUuid).has_value(), "Missing uuid must be rejected");

            auto pathClamped = tempDir.getChildFile("clamped.devpiano.preset");
            pathClamped.replaceWithText(
                R"({ "version": 2, "uuid": "22222222-3333-4444-5555-666666666666", "name": "Clamped", "keyboard": { "keySignature": 100, "fadeSpeed": 99.0, "previewAlpha": -5.0 } })");
            auto loaded = loadPreset(pathClamped);
            expect(loaded.has_value(), "Valid canonical version 2 preset must be loaded");
            if (loaded.has_value()) {
                expectEquals(loaded->uuid, juce::String("22222222-3333-4444-5555-666666666666"));
                expectEquals(loaded->keySignature, 7, "keySignature must be clamped to 7");
                expect(loaded->fadeSpeed >= 0.5f && loaded->fadeSpeed < 1.0f,
                       "imported fade must use a bounded contraction");
                expectEquals(loaded->previewAlpha, 0.0f, "previewAlpha must be clamped to 0.0");
            }
        });

        testCase("SEC-001 non-finite numeric fields fall back without narrowing UB", [&] {
            juce::DynamicObject::Ptr root = new juce::DynamicObject();
            root->setProperty("version", 2);
            root->setProperty("uuid", "44444444-5555-6666-7777-888888888888");
            root->setProperty("name", "NonFinite");

            juce::DynamicObject::Ptr keyboard = new juce::DynamicObject();
            keyboard->setProperty("keySignature", std::numeric_limits<double>::infinity());
            keyboard->setProperty("colourMode", std::numeric_limits<double>::infinity());
            keyboard->setProperty("noteDisplay", std::numeric_limits<double>::infinity());
            keyboard->setProperty("fadeSpeed", std::numeric_limits<double>::infinity());
            keyboard->setProperty("previewAlpha", std::numeric_limits<double>::infinity());
            root->setProperty("keyboard", juce::var(keyboard.get()));

            juce::DynamicObject::Ptr acoustics = new juce::DynamicObject();
            acoustics->setProperty("lidPosition", std::numeric_limits<double>::infinity());
            acoustics->setProperty("touchVelocityCurve", std::numeric_limits<double>::infinity());
            root->setProperty("acoustics", juce::var(acoustics.get()));

            juce::DynamicObject::Ptr action = new juce::DynamicObject();
            action->setProperty("type", "note");
            action->setProperty("midiNote", std::numeric_limits<double>::infinity());
            action->setProperty("midiChannel", std::numeric_limits<double>::infinity());
            action->setProperty("velocity", std::numeric_limits<double>::infinity());
            juce::DynamicObject::Ptr binding = new juce::DynamicObject();
            binding->setProperty("keyCode", 65);
            binding->setProperty("action", juce::var(action.get()));
            juce::Array<juce::var> bindings;
            bindings.add(juce::var(binding.get()));
            juce::DynamicObject::Ptr layout = new juce::DynamicObject();
            layout->setProperty("bindings", juce::var(bindings));
            root->setProperty("layout", juce::var(layout.get()));

            auto loaded = performancePresetFromVar(juce::var(root.get()));
            expect(loaded.has_value(), "non-finite numeric fields must fall back, not crash");
            if (loaded.has_value()) {
                expectEquals(loaded->keySignature, 0);
                expect(loaded->colourMode == devpiano::ui::KeyColourMode::classic);
                expect(loaded->noteDisplay == devpiano::ui::NoteDisplayMode::doReMi);
                expectWithinAbsoluteError(loaded->fadeSpeed, 0.92f, 0.0001f);
                expectWithinAbsoluteError(loaded->previewAlpha, 0.0f, 0.0001f);
                expectEquals(loaded->layout.bindings.size(), static_cast<std::size_t>(1));
                if (!loaded->layout.bindings.empty()) {
                    expectEquals(loaded->layout.bindings[0].action.midiNote, 60);
                    expectEquals(loaded->layout.bindings[0].action.midiChannel, 1);
                    expectWithinAbsoluteError(loaded->layout.bindings[0].action.velocity, 1.0f, 0.0001f);
                }
            }
        });

        testCase("ERR-008 missing ChannelMatrix fields keep identity and follow-key defaults", [&] {
            juce::DynamicObject::Ptr root = new juce::DynamicObject();
            root->setProperty("version", 2);
            root->setProperty("uuid", "55555555-6666-7777-8888-999999999999");
            root->setProperty("name", "SparseMatrix");
            juce::DynamicObject::Ptr matrix = new juce::DynamicObject();
            juce::Array<juce::var> channels;
            for (int i = 0; i < 16; ++i) {
                juce::DynamicObject::Ptr channel = new juce::DynamicObject();
                if (i == 0) {
                    channel->setProperty("transpose", 3);
                }
                channels.add(juce::var(channel.get()));
            }
            matrix->setProperty("channels", juce::var(channels));
            root->setProperty("channelMatrix", juce::var(matrix.get()));

            auto loaded = performancePresetFromVar(juce::var(root.get()));
            expect(loaded.has_value());
            if (loaded.has_value()) {
                expect(loaded->channelMatrix.active, "missing active must default to true");
                expectEquals(static_cast<int>(loaded->channelMatrix.channels[0].outputChannel), 0);
                expectEquals(static_cast<int>(loaded->channelMatrix.channels[0].transpose), 3);
                expect(loaded->channelMatrix.channels[0].followKey, "melodic channel keeps follow-key");
                expectEquals(static_cast<int>(loaded->channelMatrix.channels[9].outputChannel), 9);
                expect(!loaded->channelMatrix.channels[9].followKey, "channel 10 stays GM percussion bypass");
            }
        });

        testCase("QUAL-006 keyCode normalisation rejects invalid and duplicate keys", [&] {
            auto makeBinding = [](int keyCode) {
                juce::DynamicObject::Ptr action = new juce::DynamicObject();
                action->setProperty("type", "note");
                action->setProperty("midiNote", 60);
                action->setProperty("midiChannel", 1);
                action->setProperty("velocity", 1.0);
                juce::DynamicObject::Ptr binding = new juce::DynamicObject();
                binding->setProperty("keyCode", keyCode);
                binding->setProperty("action", juce::var(action.get()));
                return juce::var(binding.get());
            };
            auto makeRoot = [](const juce::Array<juce::var>& bindings) {
                juce::DynamicObject::Ptr root = new juce::DynamicObject();
                root->setProperty("version", 2);
                root->setProperty("uuid", "66666666-7777-8888-9999-aaaaaaaaaaaa");
                root->setProperty("name", "KeyAdmission");
                juce::DynamicObject::Ptr layout = new juce::DynamicObject();
                layout->setProperty("bindings", juce::var(bindings));
                root->setProperty("layout", juce::var(layout.get()));
                return juce::var(root.get());
            };

            juce::Array<juce::var> lowercase;
            lowercase.add(makeBinding(97)); // 'a' normalises to 'A' (65)
            auto loaded = performancePresetFromVar(makeRoot(lowercase));
            expect(loaded.has_value());
            if (loaded.has_value()) {
                expectEquals(loaded->layout.bindings[0].keyCode, 65);
            }

            juce::Array<juce::var> duplicate;
            duplicate.add(makeBinding(65));
            duplicate.add(makeBinding(97));
            expect(!performancePresetFromVar(makeRoot(duplicate)).has_value(),
                   "normalised duplicate key codes must reject the preset");

            juce::Array<juce::var> invalid;
            invalid.add(makeBinding(0));
            expect(!performancePresetFromVar(makeRoot(invalid)).has_value(), "keyCode 0 must be rejected");
        });

        testCase("ERR-013 key signature pitch classes cover -7..+7", [&] {
            expectEquals(devpiano::core::keySignaturePitchClass(-7), 5);
            expectEquals(devpiano::core::keySignaturePitchClass(-6), 6);
            expectEquals(devpiano::core::keySignaturePitchClass(0), 0);
            expectEquals(devpiano::core::keySignaturePitchClass(7), 7);
            for (int ks = -7; ks <= 7; ++ks) {
                const auto pitchClass = devpiano::core::keySignaturePitchClass(ks);
                expect(pitchClass >= 0 && pitchClass < 12);
            }
        });

        testCase("loadPreset rejects keyUp trigger and unknown trigger values (ERR-003)", [&] {
            devpiano::test::ScopedTempDir tempDir("trigger-preset");

            // 1. Preset with keyUp trigger must be rejected, preserving file intact
            auto pathKeyUp = tempDir.getChildFile("keyup.devpiano.preset");
            pathKeyUp.replaceWithText(
                R"({ "version": 2, "uuid": "11111111-2222-3333-4444-555555555555", "name": "KeyUpTest", "layout": { "bindings": [ { "keyCode": 65, "displayText": "A", "action": { "type": "note", "trigger": "keyUp", "midiNote": 60, "midiChannel": 1, "velocity": 1.0 } } ] } })");
            expect(!loadPreset(pathKeyUp).has_value(), "Preset with keyUp trigger must be rejected");
            expect(pathKeyUp.existsAsFile(), "Rejected file must be preserved intact on disk");
            expect(pathKeyUp.loadFileAsString().contains("keyUp"), "File content must not be rewritten");

            // 2. Preset with unknown trigger value must be rejected
            auto pathUnknown = tempDir.getChildFile("unknown.devpiano.preset");
            pathUnknown.replaceWithText(
                R"({ "version": 2, "uuid": "11111111-2222-3333-4444-555555555555", "name": "UnknownTest", "layout": { "bindings": [ { "keyCode": 65, "displayText": "A", "action": { "type": "note", "trigger": "onPress", "midiNote": 60, "midiChannel": 1, "velocity": 1.0 } } ] } })");
            expect(!loadPreset(pathUnknown).has_value(), "Preset with unknown trigger must be rejected");
            expect(pathUnknown.existsAsFile(), "Rejected file must be preserved intact on disk");

            // 3. Preset omitting optional trigger field must default to supported keyDown
            auto pathMissing = tempDir.getChildFile("missing.devpiano.preset");
            pathMissing.replaceWithText(
                R"({ "version": 2, "uuid": "11111111-2222-3333-4444-555555555555", "name": "MissingTest", "layout": { "bindings": [ { "keyCode": 65, "displayText": "A", "action": { "type": "note", "midiNote": 60, "midiChannel": 1, "velocity": 1.0 } } ] } })");
            auto loadedMissing = loadPreset(pathMissing);
            expect(loadedMissing.has_value(),
                   "Preset omitting optional trigger field must be admitted with default keyDown");
            if (loadedMissing.has_value()) {
                expect(loadedMissing->layout.bindings[0].action.trigger == devpiano::core::KeyTrigger::keyDown);
            }
            // 4. Valid preset with keyDown trigger must load and execute successfully
            auto pathValid = tempDir.getChildFile("valid.devpiano.preset");
            pathValid.replaceWithText(
                R"({ "version": 2, "uuid": "11111111-2222-3333-4444-555555555555", "name": "ValidTest", "layout": { "bindings": [ { "keyCode": 65, "displayText": "A", "action": { "type": "note", "trigger": "keyDown", "midiNote": 60, "midiChannel": 1, "velocity": 1.0 } } ] } })");
            auto loaded = loadPreset(pathValid);
            expect(loaded.has_value(), "Valid preset with keyDown trigger must be loaded");
            if (loaded.has_value()) {
                expectEquals(loaded->layout.bindings.size(), static_cast<std::size_t>(1));
                expect(loaded->layout.bindings[0].action.trigger == devpiano::core::KeyTrigger::keyDown);

                // 5. Roundtrip saving preserves supported preset format
                auto pathSaved = tempDir.getChildFile("saved.devpiano.preset");
                expect(savePreset(*loaded, pathSaved), "Saving valid preset must succeed");
                auto reloaded = loadPreset(pathSaved);
                expect(reloaded.has_value(), "Reloading saved preset must succeed");
                if (reloaded.has_value()) {
                    expect(reloaded->layout.bindings[0].action.trigger == devpiano::core::KeyTrigger::keyDown);
                }
                const auto rawSaved = pathSaved.loadFileAsString();
                expect(rawSaved.contains(R"("trigger": "keyDown")"), "Saved JSON must serialize keyDown trigger");
            }
        });
        testCase("loadPreset rejects malformed hammer voicing without rewriting the file", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-bad-voicing");
            auto path = tempDir.getChildFile("bad-voicing.devpiano.preset");
            path.replaceWithText(
                R"({ "version": 2, "uuid": "33333333-4444-5555-6666-777777777777", "name": "BadVoicing", "acoustics": { "hammerVoicing": { "anchors": [ { "velocity": 41.0, "hardnessDelta": 0.0, "loudnessDeltaDb": 0.0, "rolloffDelta": 0.0 } ] } } })");
            const auto before = path.loadFileAsString();
            expect(!loadPreset(path).has_value(), "malformed hammer voicing must be rejected");
            expectEquals(path.loadFileAsString(), before, "rejected preset file must remain intact");
        });

        testCase("display name strips the preset extension", [&] {
            expectEquals(getPresetDisplayNameForFile(juce::File("/tmp/My Song.devpiano.preset")),
                         juce::String("My Song"));
        });

        testCase("ARCH-003: in-memory preset round-trip preserves fields and identity", [&] {
            // 1. In-memory round-trip via performancePresetToVar / performancePresetFromVar
            const auto original = makeFullPreset();
            const auto varObj = performancePresetToVar(original);
            const auto fromVar = performancePresetFromVar(varObj);
            expect(fromVar.has_value(), "performancePresetFromVar must succeed");
            if (fromVar.has_value()) {
                expectPresetsEqual(*this, original, *fromVar);
            }
        });

        testCase("startup composition keeps preset mapping and restores acoustic work state", [&] {
            auto preset = makeFullPreset();
            preset.brightness = 0.11f;
            preset.hammerHardness = 0.12f;
            preset.resonance = 0.13f;
            preset.lidPosition = SettingsModel::LidPosition::fullOpen;
            preset.touchVelocityCurve = devpiano::input::TouchVelocityCurve::standard;
            preset.unaCorda = false;
            preset.temperament = devpiano::audio::Temperament::equal;
            preset.referencePitchA4 = 440.0;
            preset.soundPerspective = devpiano::audio::SoundPerspective::player;
            preset.reverbSpace = devpiano::audio::ReverbSpace::chamber;
            preset.reverbWet = 0.1f;
            preset.pedalNoiseLevel = 0.2f;
            preset.feltAgeingAmount = 0.3f;
            preset.stretchTuningEnabled = true;
            preset.duplexResonance = 0.15f;

            SettingsModel::PerformanceSettingsView workState;
            workState.pianoBrightness = 0.23f;
            workState.pianoHammerHardness = 0.74f;
            workState.pianoResonance = 0.91f;
            workState.hammerVoicing.anchors[0].hardnessDelta = 0.18f;
            workState.hammerVoicing.anchors[2].loudnessDeltaDb = 5.5f;
            workState.lidPosition = SettingsModel::LidPosition::closed;
            workState.touchVelocityCurve = devpiano::input::TouchVelocityCurve::wideDynamic;
            workState.unaCorda = true;
            workState.temperament = devpiano::audio::Temperament::just;
            workState.referencePitchA4 = 442.0;
            workState.soundPerspective = devpiano::audio::SoundPerspective::audience;
            workState.reverbSpace = devpiano::audio::ReverbSpace::concertHall;
            workState.reverbWet = 0.62f;
            workState.pedalNoiseLevel = 0.81f;
            workState.feltAgeingAmount = 0.44f;
            workState.stretchTuningEnabled = false;
            workState.duplexResonance = 0.37f;
            workState.layers.enabled = true;
            workState.layers.pianoEnabled = false;
            workState.layers.pluginEnabled = true;
            workState.layers.pianoGain = 0.22f;
            workState.layers.pluginGain = 0.77f;

            const auto startup = presetWithAcousticWorkState(preset, workState);
            expectEquals(startup.uuid, preset.uuid);
            expectEquals(startup.name, preset.name);
            expectEquals(startup.layout.id, preset.layout.id);
            expectEquals(startup.layout.bindings.size(), preset.layout.bindings.size());
            expectEquals(startup.layout.regionA.transposeOffset, preset.layout.regionA.transposeOffset);
            expect(startup.channelMatrix.active == preset.channelMatrix.active);
            expectEquals(static_cast<int>(startup.colourMode), static_cast<int>(preset.colourMode));
            expectWithinAbsoluteError(startup.brightness, workState.pianoBrightness, 1e-6f);
            expectWithinAbsoluteError(startup.hammerHardness, workState.pianoHammerHardness, 1e-6f);
            expectWithinAbsoluteError(startup.resonance, workState.pianoResonance, 1e-6f);
            expect(devpiano::audio::isSameHammerVoicing(startup.hammerVoicing, workState.hammerVoicing));
            expect(startup.lidPosition == workState.lidPosition);
            expect(startup.touchVelocityCurve == workState.touchVelocityCurve);
            expect(startup.unaCorda == workState.unaCorda);
            expect(startup.temperament == workState.temperament);
            expectWithinAbsoluteError(startup.referencePitchA4, workState.referencePitchA4, 1e-9);
            expect(startup.soundPerspective == workState.soundPerspective);
            expect(startup.reverbSpace == workState.reverbSpace);
            expectWithinAbsoluteError(startup.reverbWet, workState.reverbWet, 1e-6f);
            expectWithinAbsoluteError(startup.pedalNoiseLevel, workState.pedalNoiseLevel, 1e-6f);
            expectWithinAbsoluteError(startup.feltAgeingAmount, workState.feltAgeingAmount, 1e-6f);
            expect(startup.stretchTuningEnabled == workState.stretchTuningEnabled);
            expectWithinAbsoluteError(startup.duplexResonance, workState.duplexResonance, 1e-6f);
            expect(startup.layers.enabled == workState.layers.enabled);
            expect(startup.layers.pianoEnabled == workState.layers.pianoEnabled);
            expect(startup.layers.pluginEnabled == workState.layers.pluginEnabled);
            expectWithinAbsoluteError(startup.layers.pianoGain, workState.layers.pianoGain, 1e-6f);
            expectWithinAbsoluteError(startup.layers.pluginGain, workState.layers.pluginGain, 1e-6f);
        });
    }
};

static PerformancePresetRoundTripTest performancePresetRoundTripTest;

// -----------------------------------------------------------------------------

class PresetFileNameSanitiseTest final : public juce::UnitTest {
public:
    PresetFileNameSanitiseTest()
        : juce::UnitTest("PerformancePreset: file-name sanitising", "DevPiano/Core") {
    }

    void runTest() override {
        testCase("reserved path characters are stripped",
                 [&] { expectEquals(sanitisePresetFileName(R"(a/b\c:d*e?f"g<h>i|j)"), juce::String("abcdefghij")); });

        testCase("alphanumerics, spaces, hyphens and underscores survive",
                 [&] { expectEquals(sanitisePresetFileName("My Song - 01_2"), juce::String("My Song - 01_2")); });

        testCase("whitespace-only name is trimmed to the fallback",
                 [&] { expectEquals(sanitisePresetFileName("   "), juce::String("untitled")); });

        testCase("empty name falls back to untitled",
                 [&] { expectEquals(sanitisePresetFileName(""), juce::String("untitled")); });

        testCase("trailing spaces are trimmed",
                 [&] { expectEquals(sanitisePresetFileName("Name  "), juce::String("Name")); });

        testCase("non-ASCII letters and Unicode survive", [&] {
            // juce::File::createLegalFileName preserves Unicode characters
            const auto unicodeName = juce::String::fromUTF8("\xe6\xbc\x94\xe5\xa5\x8f 01");
            expectEquals(sanitisePresetFileName(unicodeName), unicodeName);
        });
    }
};
static PresetFileNameSanitiseTest presetFileNameSanitiseTest;

// -----------------------------------------------------------------------------

class PresetDirectoryScanTest final : public juce::UnitTest {
public:
    PresetDirectoryScanTest()
        : juce::UnitTest("PerformancePreset: directory scan and cache consistency", "DevPiano/Core") {
    }

    void runTest() override {
        testCase("duplicate preset UUIDs are rejected from the scanned cache", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-dir-duplicate-uuid");

            auto first = makeFullPreset();
            first.name = "First Duplicate";
            first.uuid = "77777777-8888-9999-aaaa-bbbbbbbbbbbb";
            expect(savePreset(first, tempDir.getChildFile("first.devpiano.preset")));

            auto second = makeFullPreset();
            second.name = "Second Duplicate";
            second.uuid = first.uuid;
            expect(savePreset(second, tempDir.getChildFile("second.devpiano.preset")));

            const auto scanned = scanPresetDirectory(tempDir.get());
            expectEquals(static_cast<int>(scanned.size()), 1,
                         "A duplicate permanent identity must not enter the active cache twice");
            if (!scanned.empty()) {
                expectEquals(scanned[0].uuid, first.uuid);
            }
        });

        testCase("scan directory ignores non-preset files and loads valid presets", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-dir-scan");

            // 1. Create a non-preset file
            tempDir.getChildFile("notes.txt").replaceWithText("some text");

            // 2. Create two valid preset files
            auto p1 = makeFullPreset();
            p1.name = "Preset Alpha";
            p1.uuid = "88888888-9999-aaaa-bbbb-cccccccccccc";
            expect(savePreset(p1, tempDir.getChildFile("alpha.devpiano.preset")));

            auto p2 = makeFullPreset();
            p2.name = "Preset Beta";
            p2.uuid = "99999999-aaaa-bbbb-cccc-dddddddddddd";
            expect(savePreset(p2, tempDir.getChildFile("beta.devpiano.preset")));

            // 3. Scan directory
            const auto scanned = scanPresetDirectory(tempDir.get());
            expectEquals(static_cast<int>(scanned.size()), 2, "Must find exactly 2 valid preset files");

            juce::StringArray names;
            for (const auto& p : scanned) {
                names.add(p.name);
            }
            expect(names.contains("Preset Alpha"));
            expect(names.contains("Preset Beta"));
        });
    }
};

static PresetDirectoryScanTest presetDirectoryScanTest;

// -----------------------------------------------------------------------------

class PresetFileResolveTest final : public juce::UnitTest {
public:
    PresetFileResolveTest()
        : juce::UnitTest("PerformancePreset: preset file path resolution", "DevPiano/Core") {
    }

    void runTest() override {
        testCase("name maps to the canonical path without creating anything", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-resolve");

            const auto resolved = resolvePresetFile("v2.1 Take", tempDir.get());
            expectEquals(resolved.getFileName(), juce::String("v2.1 Take.devpiano.preset"));
            expect(!resolved.existsAsFile(), "resolve must not create the file");
        });
    }
};

static PresetFileResolveTest presetFileResolveTest;

// -----------------------------------------------------------------------------

class PresetRenameTest final : public juce::UnitTest {
public:
    PresetRenameTest()
        : juce::UnitTest("PerformancePreset: rename persistence and collision protection (SEC-001)", "DevPiano/Core") {
    }

    void runTest() override {
        testCase("rename A -> new B succeeds, preserves data/new metadata, cleans up old file", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-new");
            auto pA = makeFullPreset();
            pA.name = "PresetA";
            pA.lidPosition = SettingsModel::LidPosition::halfStick;
            const auto fileA = tempDir.getChildFile("PresetA.devpiano.preset");
            expect(savePreset(pA, fileA));

            const auto res = renamePreset("PresetA", "PresetB", false, tempDir.get());
            expect(res == PresetRenameResult::success, "Rename to new file must succeed");

            const auto fileB = tempDir.getChildFile("PresetB.devpiano.preset");
            expect(fileB.existsAsFile(), "New preset file must exist");
            expect(!fileA.existsAsFile(), "Old preset file must be deleted");

            auto loadedB = loadPreset(fileB);
            expect(loadedB.has_value());
            if (loadedB.has_value()) {
                expectEquals(loadedB->uuid, pA.uuid, "UUID must be preserved across rename");
                expectEquals(loadedB->name, juce::String("PresetB"));
                expectEquals(loadedB->layout.name, juce::String("PresetB"));
                expectEquals(static_cast<int>(loadedB->lidPosition),
                             static_cast<int>(SettingsModel::LidPosition::halfStick));
            }
        });

        testCase("rename A -> existing independent B without permission is rejected and retains bytes (SEC-001)", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-collision");
            auto pA = makeFullPreset();
            pA.name = "PresetA";
            pA.pedalNoiseLevel = 0.12f;
            const auto fileA = tempDir.getChildFile("PresetA.devpiano.preset");
            expect(savePreset(pA, fileA));
            const auto bytesA = fileA.loadFileAsString();

            auto pB = makeFullPreset();
            pB.name = "PresetB";
            pB.pedalNoiseLevel = 0.88f;
            const auto fileB = tempDir.getChildFile("PresetB.devpiano.preset");
            expect(savePreset(pB, fileB));
            const auto bytesB = fileB.loadFileAsString();

            const auto res = renamePreset("PresetA", "PresetB", false, tempDir.get());
            expect(res == PresetRenameResult::targetAlreadyExists,
                   "Declined/unpermitted collision must return targetAlreadyExists");

            expect(fileA.existsAsFile(), "Source file must remain");
            expect(fileB.existsAsFile(), "Target file must remain");
            expectEquals(fileA.loadFileAsString(), bytesA, "Source file bytes must be unchanged");
            expectEquals(fileB.loadFileAsString(), bytesB, "Target file bytes must be unchanged");

            const auto allFiles = tempDir.get().findChildFiles(juce::File::findFiles, false);
            expectEquals(allFiles.size(), 2, "Only PresetA and PresetB files should exist, no temp residue");
        });

        testCase("rename A -> existing independent B with permission overwrites target and cleans up source", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-overwrite");
            auto pA = makeFullPreset();
            pA.name = "PresetA";
            pA.feltAgeingAmount = 0.95f;
            const auto fileA = tempDir.getChildFile("PresetA.devpiano.preset");
            expect(savePreset(pA, fileA));

            auto pB = makeFullPreset();
            pB.name = "PresetB";
            pB.feltAgeingAmount = 0.10f;
            const auto fileB = tempDir.getChildFile("PresetB.devpiano.preset");
            expect(savePreset(pB, fileB));

            const auto res = renamePreset("PresetA", "PresetB", true, tempDir.get());
            expect(res == PresetRenameResult::success, "Permitted collision must succeed");

            expect(!fileA.existsAsFile(), "Source file must be deleted");
            expect(fileB.existsAsFile(), "Target file must exist");
            auto loadedB = loadPreset(fileB);
            expect(loadedB.has_value());
            if (loadedB.has_value()) {
                expectEquals(loadedB->name, juce::String("PresetB"));
                expectEquals(loadedB->feltAgeingAmount, 0.95f, "Target must have new preset data from A");
            }
        });

        testCase(
            "rename to same normalized path via sanitization collision preserves target and updates metadata (SEC-001)",
            [&] {
                devpiano::test::ScopedTempDir tempDir("preset-rename-sanitise-collision");
                auto p = makeFullPreset();
                p.name = "PresetAlpha";
                p.pedalNoiseLevel = 0.44f;
                const auto file = tempDir.getChildFile("PresetAlpha.devpiano.preset");
                expect(savePreset(p, file));

                const auto res = renamePreset("PresetAlpha", "PresetAlpha?", false, tempDir.get());
                expect(res == PresetRenameResult::success, "Same normalized path rename must succeed");

                expect(file.existsAsFile(), "Same-path target file must NOT be deleted");
                auto loaded = loadPreset(file);
                expect(loaded.has_value());
                if (loaded.has_value()) {
                    expectEquals(loaded->name, juce::String("PresetAlpha?"), "Metadata name must reflect new name");
                    expectEquals(loaded->layout.name, juce::String("PresetAlpha?"));
                    expectEquals(loaded->pedalNoiseLevel, 0.44f, "Data must be preserved");
                }
            });

        testCase("case-only rename preserves target and updates metadata (SEC-001)", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-case");
            auto p = makeFullPreset();
            p.name = "CaseTest";
            p.reverbWet = 0.73f;
            const auto fileOld = tempDir.getChildFile("CaseTest.devpiano.preset");
            expect(savePreset(p, fileOld));

            const auto res = renamePreset("CaseTest", "casetest", false, tempDir.get());
            expect(res == PresetRenameResult::success, "Case-only rename must succeed");

            const auto fileNew = resolvePresetFile("casetest", tempDir.get());
            expect(fileNew.existsAsFile(), "Target file must exist and not be deleted");

            auto loaded = loadPreset(fileNew);
            expect(loaded.has_value());
            if (loaded.has_value()) {
                expectEquals(loaded->name, juce::String("casetest"), "Metadata name must reflect new case");
                expectEquals(loaded->reverbWet, 0.73f, "Preset data must be preserved");
            }
        });
        testCase("renaming to a target with intermediate suffix does not collide with staging file", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-staging-collision");
            auto p = makeFullPreset();
            p.name = "MyPreset";
            p.reverbWet = 0.55f;
            const auto fileOld = resolvePresetFile("MyPreset", tempDir.get());
            expect(savePreset(p, fileOld));
            expect(fileOld.existsAsFile());

            // Target name "MyPreset.devpiano_rename" would previously collide with
            // oldFile.getFileNameWithoutExtension() + "_rename" + kPresetFileExtension.
            const auto res = renamePreset("MyPreset", "MyPreset.devpiano_rename", false, tempDir.get());
            expect(res == PresetRenameResult::success, "Rename to dotted/intermediate name must succeed");

            const auto fileNew = resolvePresetFile("MyPreset.devpiano_rename", tempDir.get());
            expect(!fileOld.existsAsFile(), "Old source file must be moved/removed");
            expect(fileNew.existsAsFile(), "New target file must exist and NOT be deleted");

            auto loaded = loadPreset(fileNew);
            expect(loaded.has_value());
            if (loaded.has_value()) {
                expectEquals(loaded->name, juce::String("MyPreset.devpiano_rename"));
                expectEquals(loaded->reverbWet, 0.55f);
            }
        });

        testCase("validation and failure handling preserve original files and clean up temp files", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-fail");
            auto p = makeFullPreset();
            p.name = "FailSource";
            const auto fileSource = tempDir.getChildFile("FailSource.devpiano.preset");
            expect(savePreset(p, fileSource));
            const auto sourceBytes = fileSource.loadFileAsString();

            expect(renamePreset("NonExistent", "Target", false, tempDir.get()) == PresetRenameResult::sourceNotFound);
            expect(renamePreset("", "Target", false, tempDir.get()) == PresetRenameResult::invalidName);
            expect(renamePreset("FailSource", "", false, tempDir.get()) == PresetRenameResult::invalidName);
            const auto blockedTarget = resolvePresetFile("Blocked", tempDir.get());
            expect(blockedTarget.createDirectory().wasOk());
            const auto targetData = blockedTarget.getChildFile("original");
            expect(targetData.replaceWithText("owned-target-data"));
            expect(renamePreset("FailSource", "Blocked", false, tempDir.get()) == PresetRenameResult::saveFailed);
            expectEquals(targetData.loadFileAsString(), juce::String("owned-target-data"));

            expect(fileSource.existsAsFile());
            expectEquals(fileSource.loadFileAsString(), sourceBytes);

            expectEquals(tempDir.get().getNumberOfChildFiles(juce::File::findFilesAndDirectories), 2,
                         "failed commit must restore the source without leaving staged files");
        });
#if JUCE_WINDOWS
        testCase("locked source prevents a rename without modifying either original preset", [&] {
            devpiano::test::ScopedTempDir tempDir("preset-rename-locked-source");
            auto preset = makeFullPreset();
            preset.name = "Source";
            const auto source = resolvePresetFile(preset.name, tempDir.get());
            expect(savePreset(preset, source));
            preset.name = "Target";
            const auto target = resolvePresetFile(preset.name, tempDir.get());
            expect(savePreset(preset, target));
            const auto sourceBytes = source.loadFileAsString();
            const auto targetBytes = target.loadFileAsString();
            {
                juce::FileOutputStream lockSource(source);
                expect(lockSource.openedOk());
                expect(renamePreset("Source", "Target", true, tempDir.get()) == PresetRenameResult::sourceMoveFailed);
            }
            expectEquals(source.loadFileAsString(), sourceBytes);
            expectEquals(target.loadFileAsString(), targetBytes);
            expectEquals(tempDir.get().getNumberOfChildFiles(juce::File::findFiles), 2);
        });
#endif
    }
};

static PresetRenameTest presetRenameTest;
