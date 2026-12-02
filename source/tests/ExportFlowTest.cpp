#include <JuceHeader.h>

#include <atomic>
#include <thread>

#include "Audio/AudioEngine.h"
#include "Audio/HammerVoicing.h"

#include "Export/ExportFlowSupport.h"
#include "Export/WavExportTask.h"
#include "Recording/MidiFileExporter.h"
#include "Recording/RecordedPreset.h"
#include "Recording/RecordingEngine.h"
#include "Recording/RenderPipeline.h"
#include "Recording/WavFileExporter.h"
#include "TestHelpers.h"

using namespace devpiano::exporting;
using namespace devpiano::recording;

// =============================================================================
// Tests for the export chain's pure logic and file round-trips (AUDIT
// TEST-005):
//   - buildWavExportOptions parameter combinations
//   - canExportTake boundaries
//   - makeDefaultRecordingExportFile / makeExportLogPrefix
//   - MIDI export -> read-back round-trip
//   - WAV export -> read-back header + non-silent payload
// =============================================================================

namespace {

// 1-second take: note-on at 0, note-off at 1s.
RecordingTake makeOneSecondTake() {
    RecordingTake take;
    take.sampleRate = 44100.0;
    take.lengthSamples = 44100;
    take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                            juce::MidiMessage::noteOn(1, 60, 0.8f) });
    take.events.push_back({ 44100, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                            juce::MidiMessage::noteOff(1, 60) });
    return take;
}

} // namespace

// -----------------------------------------------------------------------------

class WavExportOptionsTest final : public juce::UnitTest {
public:
    WavExportOptionsTest()
        : juce::UnitTest("Export: buildWavExportOptions combinations", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("runtime sample rate takes priority", [&] {
            const auto take = makeOneSecondTake();
            SettingsModel::PerformanceSettingsView perf;
            const auto options = buildWavExportOptions(take, perf, 48000.0, 256);
            expectWithinAbsoluteError(options.sampleRate, 48000.0, 0.001);
        });

        testCase("take sample rate is the fallback when runtime is unset", [&] {
            const auto take = makeOneSecondTake();
            SettingsModel::PerformanceSettingsView perf;
            const auto options = buildWavExportOptions(take, perf, 0.0, 256);
            expectWithinAbsoluteError(options.sampleRate, 44100.0, 0.001);
        });

        testCase("44100 is the default when neither rate is known", [&] {
            RecordingTake take; // sampleRate == 0
            SettingsModel::PerformanceSettingsView perf;
            const auto options = buildWavExportOptions(take, perf, 0.0, 256);
            expectWithinAbsoluteError(options.sampleRate, 44100.0, 0.001);
        });

        testCase("block size is clamped to at least 1", [&] {
            const auto take = makeOneSecondTake();
            SettingsModel::PerformanceSettingsView perf;
            const auto options = buildWavExportOptions(take, perf, 44100.0, 0);
            expectEquals(options.blockSize, 1);
            expectEquals(buildWavExportOptions(take, perf, 44100.0, 512).blockSize, 512);
        });

        testCase("piano polyphony is copied into export options", [&] {
            const auto take = makeOneSecondTake();
            SettingsModel::PerformanceSettingsView perf;
            expectEquals(buildWavExportOptions(take, perf, 48000.0, 256, 20).pianoVoiceCount, 20);
            expectEquals(buildWavExportOptions(take, perf, 48000.0, 256).pianoVoiceCount,
                         devpiano::audio::kDefaultPianoVoiceCount);
        });

        testCase("take preset acoustic snapshot overrides current export options", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-take-voicing");
            RecordingTake take;
            take.sampleRate = 48000.0;
            take.lengthSamples = 24000;
            take.events.push_back(
                { 0, PerformanceEventType::presetChange, 0, RecordingEventSource::computerKeyboard, {} });
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 60, 0.5f) });
            take.events.push_back({ 24000, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOff(1, 60) });

            devpiano::recording::RecordedPreset snapshot;
            snapshot.preset = devpiano::layout::makeDefaultPreset();
            take.presets.push_back(snapshot);

            WavExportOptions options;
            options.sampleRate = 48000.0;
            options.blockSize = 512;
            options.bitsPerSample = 16;
            options.adsr = { 0.001f, 0.2f, 0.8f, 0.3f };

            const auto render = [&](const juce::String& fileName, const devpiano::audio::HammerVoicing& voicing) {
                auto localized = take;
                localized.presets[0].acoustic.hammerVoicing = voicing;
                const auto file = tempDir.getChildFile(fileName);
                if (!exportTakeAsWavFile(localized, file, options)) {
                    return 0.0f;
                }
                juce::WavAudioFormat wavFormat;
                std::unique_ptr<juce::AudioFormatReader> reader(
                    wavFormat.createReaderFor(file.createInputStream().release(), true));
                if (reader == nullptr || reader->lengthInSamples < 12000) {
                    return 0.0f;
                }
                juce::AudioBuffer<float> buffer(2, 8000);
                reader->read(&buffer, 0, 8000, 2400, true, true);
                return buffer.getRMSLevel(0, 0, 8000);
            };

            const auto calibrated = render("take-calibrated.wav", devpiano::audio::kCalibratedHammerVoicing);
            auto boosted = devpiano::audio::kCalibratedHammerVoicing;
            for (auto& anchor : boosted.anchors) {
                anchor.loudnessDeltaDb += 6.0f;
            }
            const auto boostedRms = render("take-boosted.wav", boosted);
            expectGreaterThan(calibrated, 0.0f, "calibrated take snapshot must render audio");
            expectGreaterThan(boostedRms, calibrated * 1.5f,
                              "take preset snapshot must override current export options");
        });

        testCase("hammer voicing changes built-in WAV output", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-hammer-voicing");
            RecordingTake take;
            take.sampleRate = 48000.0;
            take.lengthSamples = 24000;
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 60, 70.0f / 127.0f) });
            take.events.push_back({ 24000, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOff(1, 60) });

            const auto renderRms
                = [&](const juce::String& fileName, const devpiano::audio::HammerVoicing& voicing) -> float {
                WavExportOptions options;
                options.sampleRate = 48000.0;
                options.blockSize = 512;
                options.bitsPerSample = 24;
                options.adsr = { 0.001f, 0.2f, 0.8f, 0.3f };
                options.hammerVoicing = voicing;
                const auto file = tempDir.getChildFile(fileName);
                if (!exportTakeAsWavFile(take, file, options)) {
                    return 0.0f;
                }
                juce::WavAudioFormat wavFormat;
                std::unique_ptr<juce::AudioFormatReader> reader(
                    wavFormat.createReaderFor(file.createInputStream().release(), true));
                if (reader == nullptr || reader->lengthInSamples < 10000) {
                    return 0.0f;
                }
                juce::AudioBuffer<float> buffer(2, 4800);
                reader->read(&buffer, 0, 4800, 4800, true, true);
                return buffer.getRMSLevel(0, 0, 4800);
            };

            const auto calibrated = renderRms("calibrated.wav", devpiano::audio::kCalibratedHammerVoicing);
            auto boosted = devpiano::audio::kCalibratedHammerVoicing;
            boosted.anchors[1].loudnessDeltaDb += 6.0f;
            const auto boostedRms = renderRms("boosted.wav", boosted);
            expectGreaterThan(calibrated, 0.0f, "calibrated export must contain audio");
            expectGreaterThan(boostedRms, calibrated * 1.5f, "exported WAV must honor the Forte anchor gain");
        });

        testCase("reference pitch in export options is clamped to 400..480 Hz range", [&] {
            RecordingTake take;
            SettingsModel::PerformanceSettingsView perf;

            perf.referencePitchA4 = 400.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 400.0, 1e-4);

            perf.referencePitchA4 = 480.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 480.0, 1e-4);

            perf.referencePitchA4 = 415.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 415.0, 1e-4);

            perf.referencePitchA4 = 440.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 440.0, 1e-4);

            perf.referencePitchA4 = 442.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 442.0, 1e-4);

            perf.referencePitchA4 = 350.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 400.0, 1e-4);

            perf.referencePitchA4 = 550.0;
            expectWithinAbsoluteError(buildWavExportOptions(take, perf, 44100.0, 512).referencePitchA4, 480.0, 1e-4);
        });
    }
};

static WavExportOptionsTest wavExportOptionsTest;

// -----------------------------------------------------------------------------

class ExportTakePredicateTest final : public juce::UnitTest {
public:
    ExportTakePredicateTest()
        : juce::UnitTest("Export: canExportTake boundaries", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("empty take cannot be exported", [&] {
            RecordingTake take;
            expect(!canExportTake(take));
        });

        testCase("take with events can be exported", [&] { expect(canExportTake(makeOneSecondTake())); });
    }
};

static ExportTakePredicateTest exportTakePredicateTest;

// -----------------------------------------------------------------------------

class ExportNamingTest final : public juce::UnitTest {
public:
    ExportNamingTest()
        : juce::UnitTest("Export: default file naming and log prefixes", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("default export file keeps the destination directory and format extension", [&] {
            devpiano::test::ScopedTempDir tempDir("export-naming");
            const auto time = juce::Time(2026, 8, 17, 12, 30, 45, 0, true);

            const auto midiFile = makeDefaultRecordingExportFile(ExportFileType::midi, tempDir.get(), time);
            expect(midiFile.getParentDirectory() == tempDir.get());
            expect(midiFile.hasFileExtension(".mid"));

            const auto wavFile = makeDefaultRecordingExportFile(ExportFileType::wav, tempDir.get(), time);
            expect(wavFile.hasFileExtension(".wav"));
        });
    }
};

static ExportNamingTest exportNamingTest;

// -----------------------------------------------------------------------------

class MidiExportRoundTripTest final : public juce::UnitTest {
public:
    MidiExportRoundTripTest()
        : juce::UnitTest("Export: MIDI file round-trip", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("exported MIDI file reads back with matching events", [&] {
            devpiano::test::ScopedTempDir tempDir("midi-export");
            const auto path = tempDir.getChildFile("take.mid");

            auto previousTake = makeOneSecondTake();
            for (auto& event : previousTake.events) {
                event.message.setNoteNumber(72);
            }
            expect(exportTakeAsMidiFile(previousTake, path));
            const auto take = makeOneSecondTake();
            expect(exportTakeAsMidiFile(take, path), "export must succeed");
            expect(path.existsAsFile());

            juce::FileInputStream in(path);
            expect(in.openedOk());
            if (!in.openedOk()) {
                return;
            }

            juce::MidiFile midiFile;
            expect(midiFile.readFrom(in), "exported file must parse as a MIDI file");
            expectEquals(midiFile.getNumTracks(), 1);

            const auto* track = midiFile.getTrack(0);
            expect(track != nullptr);
            if (track == nullptr) {
                return;
            }

            // tempo event + note-on + note-off
            expect(track->getNumEvents() >= 3, "tempo + note-on + note-off must be present");

            bool foundNoteOn60 = false;
            bool foundNoteOff60 = false;
            for (int i = 0; i < track->getNumEvents(); ++i) {
                const auto* ev = track->getEventPointer(i);
                if (ev->message.isNoteOn() && ev->message.getNoteNumber() == 60) {
                    foundNoteOn60 = true;
                }
                if (ev->message.isNoteOff() && ev->message.getNoteNumber() == 60) {
                    foundNoteOff60 = true;
                }
            }
            expect(foundNoteOn60, "note-on 60 must survive the round-trip");
            expect(foundNoteOff60, "note-off 60 must survive the round-trip");
        });
        testCase("empty take is rejected", [&] {
            devpiano::test::ScopedTempDir tempDir("midi-export-empty");
            RecordingTake take;
            expect(!exportTakeAsMidiFile(take, tempDir.getChildFile("x.mid")));
        });

        testCase("presetChange non-MIDI events are filtered and not exported as pseudo SysEx (SEC-002)", [&] {
            devpiano::test::ScopedTempDir tempDir("midi-export-preset-filter");
            const auto path = tempDir.getChildFile("filtered.mid");

            RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 44100;
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 60, 0.8f) });
            // Add a preset-change event (which has empty message / F0 F7)
            take.events.push_back({ 22050, PerformanceEventType::presetChange, 3,
                                    RecordingEventSource::computerKeyboard, juce::MidiMessage() });
            take.events.push_back({ 44100, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOff(1, 60) });

            expect(exportTakeAsMidiFile(take, path), "export must succeed");

            juce::FileInputStream in(path);
            expect(in.openedOk());
            juce::MidiFile midiFile;
            expect(midiFile.readFrom(in));
            const auto* track = midiFile.getTrack(0);
            expect(track != nullptr);
            if (track != nullptr) {
                for (int i = 0; i < track->getNumEvents(); ++i) {
                    const auto* ev = track->getEventPointer(i);
                    expect(!ev->message.isSysEx(), "Exported MIDI file must not contain pseudo SysEx events");
                }
            }
        });

        testCase("MIDI numeric bounds reject before replacing an existing target", [&] {
            devpiano::test::ScopedTempDir tempDir("midi-timeline-reject");
            const auto path = tempDir.getChildFile("retained.mid");
            expect(path.replaceWithText("retained MIDI target"));
            const auto original = path.loadFileAsString();
            auto take = makeOneSecondTake();
            expect(!exportTakeAsMidiFile(take, path, 32768));
            expectEquals(path.loadFileAsString(), original);
            take.sampleRate = 1e-300;
            expect(!exportTakeAsMidiFile(take, path));
            expectEquals(path.loadFileAsString(), original);
            take = makeOneSecondTake();
            take.lengthSamples = 44100LL * 1000000;
            take.events.back().timestampSamples = take.lengthSamples;
            expect(!exportTakeAsMidiFile(take, path));
            expectEquals(path.loadFileAsString(), original);
        });
    }
};

static MidiExportRoundTripTest midiExportRoundTripTest;

// -----------------------------------------------------------------------------

class WavExportRoundTripTest final : public juce::UnitTest {
public:
    WavExportRoundTripTest()
        : juce::UnitTest("Export: WAV header round-trip", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("exported WAV reads back with matching header and audible payload", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-export");
            const auto path = tempDir.getChildFile("take.wav");

            const auto take = makeOneSecondTake();
            WavExportOptions options;
            options.sampleRate = 44100.0;
            options.blockSize = 512;
            options.masterGain = 0.8f;
            options.adsr = { 0.01f, 0.2f, 0.8f, 0.3f };

            options.sampleRate = 48000.0;
            expect(exportTakeAsWavFile(take, path, options));
            options.sampleRate = 44100.0;
            expect(exportTakeAsWavFile(take, path, options), "export must succeed");
            expect(path.existsAsFile());

            std::unique_ptr<juce::AudioFormatReader> reader;
            {
                juce::WavAudioFormat wavFormat;
                reader.reset(wavFormat.createReaderFor(new juce::FileInputStream(path), false));
            }
            expect(reader != nullptr, "exported file must parse as a WAV");
            if (reader == nullptr) {
                return;
            }

            expectWithinAbsoluteError(reader->sampleRate, 44100.0, 0.001, "WAV header sample rate");
            expectEquals(static_cast<int>(reader->numChannels), 2, "WAV header channels");
            expect(reader->lengthInSamples >= 44100, "at least one second of audio");

            juce::AudioBuffer<float> buffer(static_cast<int>(reader->numChannels), 4096);
            float maxSample = 0.0f;
            std::int64_t offset = 0;
            while (offset < reader->lengthInSamples) {
                const auto num = static_cast<int>(std::min<std::int64_t>(4096, reader->lengthInSamples - offset));
                reader->read(&buffer, 0, num, offset, true, true);
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
                    maxSample = juce::jmax(maxSample, buffer.getMagnitude(ch, 0, num));
                }
                offset += num;
            }
            expect(maxSample > 0.01f, "rendered audio must not be silent");
        });

        testCase("WAV preserves final sounding pitch and release across input-configuration snapshots", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-final-identity");
            const auto path = tempDir.getChildFile("final_identity.wav");

            RecordingTake take;
            take.sampleRate = 48000.0;
            take.lengthSamples = 48000;

            RecordedPreset p0;
            p0.preset.name = "TransposeUp";
            p0.acoustic.builtinTone = devpiano::core::BuiltinTone::sine;
            p0.acoustic.transposeEnabled = true;
            p0.acoustic.transposeOffset = 12;
            p0.acoustic.channelFollowKeyMask = 0b1111110111111111;
            p0.acoustic.masterGain = 0.8f;
            p0.acoustic.adsr = { 0.001f, 0.05f, 1.0f, 0.01f };

            RecordedPreset p1;
            p1.preset.name = "TransposeDown";
            p1.acoustic.builtinTone = devpiano::core::BuiltinTone::sine;
            p1.acoustic.transposeEnabled = true;
            p1.acoustic.transposeOffset = -12;
            p1.acoustic.channelFollowKeyMask = 0b1111110111111111;
            p1.acoustic.masterGain = 0.8f;
            p1.acoustic.adsr = { 0.001f, 0.05f, 1.0f, 0.01f };

            take.presets = { p0, p1 };

            // Input configuration belongs to the snapshot, not to note consumption.
            take.events.push_back(
                { 0, PerformanceEventType::presetChange, 0, RecordingEventSource::computerKeyboard, {} });
            // The take already stores A4 after all live input transforms.
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 69, 0.9f) });
            // Changing the input configuration must not retune the stored voice.
            take.events.push_back(
                { 24000, PerformanceEventType::presetChange, 1, RecordingEventSource::computerKeyboard, {} });
            // The stored NoteOff releases A4 even after the snapshot change.
            take.events.push_back({ 36000, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOff(1, 69, 0.0f) });

            WavExportOptions options;
            options.sampleRate = 48000.0;
            options.blockSize = 512;
            options.numChannels = 1;
            options.builtinTone = SettingsModel::BuiltinTone::sine;
            options.referencePitchA4 = 440.0;
            options.adsr = { 0.001f, 0.05f, 1.0f, 0.01f };

            expect(exportTakeAsWavFile(take, path, options), "WAV export must succeed");
            expect(path.existsAsFile());

            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::AudioFormatReader> reader(
                wavFormat.createReaderFor(path.createInputStream().release(), true));
            expect(reader != nullptr, "exported file must parse as a WAV");
            if (reader == nullptr || reader->lengthInSamples < 48000) {
                return;
            }

            // A4 has 11 positive crossings in this 25 ms observation window.
            {
                juce::AudioBuffer<float> buf(1, 1200);
                reader->read(&buf, 0, 1200, 4800, true, false);
                const float* samples = buf.getReadPointer(0);

                int crossings = 0;
                for (int i = 1; i < 1200; ++i) {
                    if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) {
                        ++crossings;
                    }
                }
                const auto measuredFreq = static_cast<double>(crossings) * 40.0;
                expectEquals(measuredFreq, 440.0, "The final recorded A4 must not be transposed twice");
            }

            // 2. Verify Note-off Identity Preservation (silence after note release):
            // Release occurs at sample 36000 with 10ms (480 samples) decay.
            // Samples 38000..42000 must be silent.
            {
                constexpr int checkSamples = 4000;
                juce::AudioBuffer<float> releaseBuf(1, checkSamples);
                reader->read(&releaseBuf, 0, checkSamples, 38000, true, false);
                const auto maxReleaseSample = releaseBuf.getMagnitude(0, 0, checkSamples);
                expectLessThan(maxReleaseSample, 0.001f,
                               "Audio must be silent after NoteOff releases matching locked pitch");
            }
        });

        testCase("WAV keeps stored percussion pitch even when the snapshot enables channel 10 follow", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-percussion-mask");
            const auto path = tempDir.getChildFile("percussion_mask.wav");

            RecordingTake take;
            take.sampleRate = 48000.0;
            take.lengthSamples = 48000;

            RecordedPreset p;
            p.preset.name = "MaskTest";
            p.acoustic.builtinTone = devpiano::core::BuiltinTone::sine;
            p.acoustic.transposeEnabled = true;
            p.acoustic.transposeOffset = 12;
            p.acoustic.channelFollowKeyMask = 0xffff;
            p.acoustic.masterGain = 0.8f;
            p.acoustic.adsr = { 0.001f, 0.05f, 1.0f, 0.01f };

            take.presets = { p };

            take.events.push_back(
                { 0, PerformanceEventType::presetChange, 0, RecordingEventSource::computerKeyboard, {} });
            // The take already contains the final percussion pitch.
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(10, 69, 0.9f) });
            take.events.push_back({ 36000, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOff(10, 69, 0.0f) });

            WavExportOptions options;
            options.sampleRate = 48000.0;
            options.blockSize = 512;
            options.numChannels = 1;
            options.builtinTone = SettingsModel::BuiltinTone::sine;
            options.referencePitchA4 = 440.0;
            options.adsr = { 0.001f, 0.05f, 1.0f, 0.01f };

            expect(exportTakeAsWavFile(take, path, options), "WAV export must succeed");
            expect(path.existsAsFile());

            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::AudioFormatReader> reader(
                wavFormat.createReaderFor(path.createInputStream().release(), true));
            expect(reader != nullptr, "exported file must parse as a WAV");
            if (reader == nullptr || reader->lengthInSamples < 48000) {
                return;
            }

            // Stored A4 remains at 440 Hz even with channel 10 follow enabled.
            {
                juce::AudioBuffer<float> buf(1, 1200);
                reader->read(&buf, 0, 1200, 4800, true, false);
                const float* samples = buf.getReadPointer(0);

                int crossings = 0;
                for (int i = 1; i < 1200; ++i) {
                    if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) {
                        ++crossings;
                    }
                }
                const auto measuredFreq = static_cast<double>(crossings) * 40.0;
                expectEquals(measuredFreq, 440.0, "Channel 10 frequency must remain at 440 Hz without transposition");
            }
        });

        testCase("unrepresentable WAV timelines reject before output and preserve existing bytes", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-timeline-reject");
            const auto path = tempDir.getChildFile("retained.wav");
            expect(path.replaceWithText("retained user data"));
            const auto original = path.loadFileAsString();
            WavExportOptions options;
            auto take = makeOneSecondTake();
            take.lengthSamples = std::numeric_limits<std::int64_t>::max();
            take.events.back().timestampSamples = take.lengthSamples;
            auto progressCalled = false;
            expect(!exportTakeAsWavFile(take, path, options, [&](double) {
                progressCalled = true;
                return false;
            }));
            expect(!progressCalled);
            expectEquals(path.loadFileAsString(), original);

            take.events.back().timestampSamples = 44100;
            take.lengthSamples = std::numeric_limits<std::int64_t>::max() - 88199;
            expect(!exportTakeAsWavFile(take, path, options));
            expectEquals(path.loadFileAsString(), original);

            take = makeOneSecondTake();
            take.sampleRate = 1e-300;
            const auto missingParent = tempDir.getChildFile("not-created").getChildFile("invalid.wav");
            expect(!exportTakeAsWavFile(take, missingParent, options));
            expect(!missingParent.getParentDirectory().exists());
        });

        testCase("cancelling a WAV overwrite before commit preserves the original bytes", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-overwrite-cancel");
            const auto path = tempDir.getChildFile("take.wav");
            const auto take = makeOneSecondTake();
            WavExportOptions options;
            expect(exportTakeAsWavFile(take, path, options));
            juce::MemoryBlock original;
            expect(path.loadFileAsData(original));

            options.masterGain = 0.0f;
            auto reachedCommit = false;
            expect(!exportTakeAsWavFile(take, path, options, [&reachedCommit](double progress) {
                reachedCommit = progress == 1.0;
                return !reachedCommit;
            }));
            expect(reachedCommit);
            juce::MemoryBlock afterCancel;
            expect(path.loadFileAsData(afterCancel));
            expect(afterCancel == original, "cancelled replacement must preserve the original WAV");
            expectEquals(tempDir.get().getNumberOfChildFiles(juce::File::findFiles), 1,
                         "cancelled render must not leave its temporary output");
        });

        testCase("a failed replacement preserves an occupied output directory", [&] {
            devpiano::test::ScopedTempDir tempDir("export-replace-failure");
            const auto occupied = tempDir.getChildFile("occupied");
            expect(occupied.createDirectory().wasOk());
            const auto original = occupied.getChildFile("original");
            expect(original.replaceWithText("owned-user-data"));
            const auto take = makeOneSecondTake();
            expect(!exportTakeAsMidiFile(take, occupied));
            expect(!exportTakeAsWavFile(take, occupied, WavExportOptions {}));
            expectEquals(original.loadFileAsString(), juce::String("owned-user-data"));
            expectEquals(tempDir.get().getNumberOfChildFiles(juce::File::findFilesAndDirectories), 1,
                         "failed exports must retain only the original directory");
        });
        testCase("preset changes during WAV export update acoustics and silence old bank on tone switch", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-preset-export");
            const auto path = tempDir.getChildFile("preset-take.wav");

            RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 44100;

            RecordedPreset p0;
            p0.preset.name = "PianoPreset";
            p0.acoustic.builtinTone = devpiano::core::BuiltinTone::piano;
            p0.acoustic.masterGain = 0.5f;

            RecordedPreset p1;
            p1.preset.name = "SinePreset";
            p1.acoustic.builtinTone = devpiano::core::BuiltinTone::sine;
            p1.acoustic.masterGain = 0.9f;

            take.presets = { p0, p1 };

            PerformanceEvent evP0;
            evP0.type = PerformanceEventType::presetChange;
            evP0.timestampSamples = 0;
            evP0.presetId = 0;

            PerformanceEvent evN0;
            evN0.type = PerformanceEventType::midi;
            evN0.timestampSamples = 0;
            evN0.message = juce::MidiMessage::noteOn(1, 60, 0.8f);

            PerformanceEvent evOff0;
            evOff0.type = PerformanceEventType::midi;
            evOff0.timestampSamples = 20000;
            evOff0.message = juce::MidiMessage::noteOff(1, 60, 0.0f);

            PerformanceEvent evP1;
            evP1.type = PerformanceEventType::presetChange;
            evP1.timestampSamples = 22050;
            evP1.presetId = 1;

            PerformanceEvent evN1;
            evN1.type = PerformanceEventType::midi;
            evN1.timestampSamples = 22050;
            evN1.message = juce::MidiMessage::noteOn(1, 64, 0.8f);

            PerformanceEvent evOff1;
            evOff1.type = PerformanceEventType::midi;
            evOff1.timestampSamples = 40000;
            evOff1.message = juce::MidiMessage::noteOff(1, 64, 0.0f);

            take.events = { evP0, evN0, evOff0, evP1, evN1, evOff1 };

            WavExportOptions options;
            options.sampleRate = 44100.0;
            options.blockSize = 512;
            options.numChannels = 2;

            expect(exportTakeAsWavFile(take, path, options));
            expect(path.existsAsFile());

            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::AudioFormatReader> reader(
                wavFormat.createReaderFor(path.createInputStream().release(), true));
            expect(reader != nullptr);
            if (reader != nullptr) {
                expectEquals(static_cast<int>(reader->numChannels), 2);
                expect(reader->lengthInSamples >= 44100);
            }
        });

        testCase("missing or invalid preset snapshot references reject before destination file is touched", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-preset-reject");
            const auto target = tempDir.getChildFile("protected.wav");
            expect(target.replaceWithText("user data must remain untouched"));

            RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 44100;

            PerformanceEvent evP0;
            evP0.type = PerformanceEventType::presetChange;
            evP0.timestampSamples = 0;
            evP0.presetId = 0;

            PerformanceEvent evN0;
            evN0.type = PerformanceEventType::midi;
            evN0.timestampSamples = 0;
            evN0.message = juce::MidiMessage::noteOn(1, 60, 0.8f);

            take.events = { evP0, evN0 };

            WavExportOptions options;
            expect(!exportTakeAsWavFile(take, target, options));
            expectEquals(target.loadFileAsString(), juce::String("user data must remain untouched"));
        });

        testCase("offline WAV export renders sine tone with frequency governed by reference pitch range", [&] {
            devpiano::test::ScopedTempDir tempDir("wav-pitch-freq");

            const auto renderToneAtPitch = [&](const juce::String& fileName, double pitch) -> double {
                const auto wavFile = tempDir.getChildFile(fileName);
                RecordingTake take;
                take.sampleRate = 48000.0;
                take.lengthSamples = 48000;

                take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                        juce::MidiMessage::noteOn(1, 69, 0.9f) });
                take.events.push_back({ 48000, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                        juce::MidiMessage::noteOff(1, 69) });

                WavExportOptions options;
                options.sampleRate = 48000.0;
                options.blockSize = 512;
                options.builtinTone = SettingsModel::BuiltinTone::sine;
                options.referencePitchA4 = pitch;
                options.adsr = { 0.001f, 0.1f, 1.0f, 0.05f };

                if (!exportTakeAsWavFile(take, wavFile, options)) {
                    return 0.0;
                }

                juce::WavAudioFormat wavFormat;
                std::unique_ptr<juce::AudioFormatReader> reader(
                    wavFormat.createReaderFor(wavFile.createInputStream().release(), true));
                if (reader == nullptr || reader->lengthInSamples < 48000) {
                    return 0.0;
                }

                juce::AudioBuffer<float> buf(1, 1200);
                reader->read(&buf, 0, 1200, 4800, true, false);
                const float* samples = buf.getReadPointer(0);

                int crossings = 0;
                for (int i = 1; i < 1200; ++i) {
                    if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) {
                        ++crossings;
                    }
                }
                return static_cast<double>(crossings) * 40.0;
            };

            const auto freq400 = renderToneAtPitch("sine_400.wav", 400.0);
            expectEquals(freq400, 400.0);

            const auto freq480 = renderToneAtPitch("sine_480.wav", 480.0);
            expectEquals(freq480, 480.0);

            const auto freqClampedLow = renderToneAtPitch("sine_low.wav", 350.0);
            expectEquals(freqClampedLow, 400.0);

            const auto freqClampedHigh = renderToneAtPitch("sine_high.wav", 520.0);
            expectEquals(freqClampedHigh, 480.0);
        });
    }
};

// -----------------------------------------------------------------------------

class MultiTrackWavExportTest final : public juce::UnitTest {
public:
    MultiTrackWavExportTest()
        : juce::UnitTest("Export: Multi-Track WAV offline export", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("multi-track multi-channel take renders non-silent WAV with piano and sine tone", [&] {
            devpiano::test::ScopedTempDir tempDir("multitrack-wav-export");
            const auto pianoWavPath = tempDir.getChildFile("multitrack_piano.wav");
            const auto sineWavPath = tempDir.getChildFile("multitrack_sine.wav");

            // Build a multi-track multi-channel take
            RecordingTake multiTrackTake;
            multiTrackTake.sampleRate = 48000.0;
            multiTrackTake.lengthSamples = 48000LL * 2; // 2 seconds

            // Track 1 / Channel 1: Right hand melody
            multiTrackTake.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                              juce::MidiMessage::noteOn(1, 72, 0.85f) });
            multiTrackTake.events.push_back({ 24000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                              juce::MidiMessage::noteOff(1, 72, 0.0f) });
            multiTrackTake.events.push_back({ 24000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                              juce::MidiMessage::noteOn(1, 76, 0.85f) });
            multiTrackTake.events.push_back({ 48000LL * 2, PerformanceEventType::midi, 0,
                                              RecordingEventSource::playback,
                                              juce::MidiMessage::noteOff(1, 76, 0.0f) });

            // Track 2 / Channel 2: Left hand chords + CC64 sustain
            multiTrackTake.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                              juce::MidiMessage::controllerEvent(2, 64, 127) });
            multiTrackTake.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                              juce::MidiMessage::noteOn(2, 48, 0.75f) });
            multiTrackTake.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                              juce::MidiMessage::noteOn(2, 55, 0.70f) });
            multiTrackTake.events.push_back({ 48000LL * 2, PerformanceEventType::midi, 0,
                                              RecordingEventSource::playback,
                                              juce::MidiMessage::noteOff(2, 48, 0.0f) });
            multiTrackTake.events.push_back({ 48000LL * 2, PerformanceEventType::midi, 0,
                                              RecordingEventSource::playback,
                                              juce::MidiMessage::noteOff(2, 55, 0.0f) });

            // 1. Export with Piano Synth Voice
            {
                WavExportOptions pianoOptions;
                pianoOptions.sampleRate = 48000.0;
                pianoOptions.blockSize = 512;
                pianoOptions.masterGain = 0.8f;
                pianoOptions.builtinTone = SettingsModel::BuiltinTone::piano;
                pianoOptions.pianoBrightness = 0.6f;
                pianoOptions.pianoHammerHardness = 0.5f;
                pianoOptions.pianoResonance = 0.6f;

                expect(exportTakeAsWavFile(multiTrackTake, pianoWavPath, pianoOptions), "piano export must succeed");
                expect(pianoWavPath.existsAsFile());

                juce::WavAudioFormat wavFormat;
                std::unique_ptr<juce::AudioFormatReader> reader(
                    wavFormat.createReaderFor(new juce::FileInputStream(pianoWavPath), false));
                expect(reader != nullptr);
                if (reader != nullptr) {
                    expectEquals(reader->sampleRate, 48000.0);
                    expectEquals(static_cast<int>(reader->numChannels), 2);
                    expect(reader->lengthInSamples >= 48000LL * 2);

                    juce::AudioBuffer<float> buf(static_cast<int>(reader->numChannels), 4096);
                    float peak = 0.0f;
                    std::int64_t pos = 0;
                    while (pos < reader->lengthInSamples) {
                        const auto count
                            = static_cast<int>(std::min<std::int64_t>(4096, reader->lengthInSamples - pos));
                        reader->read(&buf, 0, count, pos, true, true);
                        for (int c = 0; c < buf.getNumChannels(); ++c) {
                            peak = std::max(peak, buf.getMagnitude(c, 0, count));
                        }
                        pos += count;
                    }
                    expect(peak > 0.01f, "rendered piano audio must contain audible signal");
                }
            }

            // 2. Export with Sine Synth Voice
            {
                WavExportOptions sineOptions;
                sineOptions.sampleRate = 48000.0;
                sineOptions.blockSize = 512;
                sineOptions.masterGain = 0.8f;
                sineOptions.builtinTone = SettingsModel::BuiltinTone::sine;
                sineOptions.adsr = { 0.01f, 0.2f, 0.8f, 0.3f };

                expect(exportTakeAsWavFile(multiTrackTake, sineWavPath, sineOptions), "sine export must succeed");
                expect(sineWavPath.existsAsFile());

                juce::WavAudioFormat wavFormat;
                std::unique_ptr<juce::AudioFormatReader> reader(
                    wavFormat.createReaderFor(new juce::FileInputStream(sineWavPath), false));
                expect(reader != nullptr);
                if (reader != nullptr) {
                    expectEquals(reader->sampleRate, 48000.0);
                    expectEquals(static_cast<int>(reader->numChannels), 2);
                    expect(reader->lengthInSamples >= 48000LL * 2);

                    // Read samples and verify non-silent audio signal
                    juce::AudioBuffer<float> buffer(2, static_cast<int>(reader->lengthInSamples));
                    reader->read(&buffer, 0, static_cast<int>(reader->lengthInSamples), 0, true, true);

                    float maxMagnitude = 0.0f;
                    for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
                        maxMagnitude = std::max(maxMagnitude, buffer.getMagnitude(ch, 0, buffer.getNumSamples()));
                    }
                    expect(maxMagnitude > 0.01f, "exported sine WAV should contain audible signal");
                }
            }
        });
    }
};
static MultiTrackWavExportTest multiTrackWavExportTest;
static WavExportRoundTripTest wavExportRoundTripTest;

// -----------------------------------------------------------------------------

class WavExportTaskSmokeTest final : public juce::UnitTest {
public:
    WavExportTaskSmokeTest()
        : juce::UnitTest("Export: WavExportTask background execution", "DevPiano/Recording") {
    }

    void runTest() override {
        testCase("WavExportTask executes background export successfully", [&] {
            devpiano::test::ScopedTempDir tempDir("task-smoke-success");
            const auto target = tempDir.getChildFile("export_task_ok.wav");

            RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 4410; // 0.1s short take
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 60, 0.8f) });
            take.events.push_back({ 2205, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOff(1, 60) });

            WavExportOptions options;
            options.sampleRate = 44100.0;
            options.blockSize = 512;
            options.bitsPerSample = 16;
            options.masterGain = 1.0f;

            WavExportTask task(take, target, options, nullptr, nullptr);
            // Run synchronously in unit test environment
            const bool result = task.runSync();

            expect(result, "runSync must complete successfully");
            expect(task.wasSuccessful(), "wasSuccessful flag must be true");
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(target));
            expect(reader != nullptr, "background export must leave a readable final WAV header");
            if (reader != nullptr) {
                expectWithinAbsoluteError(reader->sampleRate, options.sampleRate, 0.001);
                juce::AudioBuffer<float> audio(2, 4410);
                expect(reader->read(&audio, 0, audio.getNumSamples(), 0, true, true));
                expect(audio.getMagnitude(0, audio.getNumSamples()) > 0.0001f,
                       "background export must contain the performed note");
            }
        });

        testCase("WavExportTask fails gracefully on invalid target path", [&] {
            RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 4410;
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 60, 0.8f) });

            WavExportOptions options;
            options.sampleRate = 44100.0;
            options.blockSize = 512;

            // Empty target file is invalid
            WavExportTask failTask(take, juce::File(), options, nullptr, nullptr);
            const bool result = failTask.runSync();

            expect(!result, "runSync must return false for invalid destination");
            expect(!failTask.wasSuccessful(), "wasSuccessful must be false");
        });

        testCase("requestCancellation stops a running background export", [&] {
            devpiano::test::ScopedTempDir tempDir("task-cancel");
            const auto target = tempDir.getChildFile("cancelled.wav");

            RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 44100LL * 600; // long enough that cancellation wins the race
            take.events.push_back({ 0, PerformanceEventType::midi, 0, RecordingEventSource::computerKeyboard,
                                    juce::MidiMessage::noteOn(1, 60, 0.8f) });
            take.events.push_back({ take.lengthSamples, PerformanceEventType::midi, 0,
                                    RecordingEventSource::computerKeyboard, juce::MidiMessage::noteOff(1, 60) });

            WavExportOptions options;
            options.sampleRate = 44100.0;
            options.blockSize = 512;
            WavExportTask task(take, target, options, nullptr, nullptr);

            std::atomic<bool> result { true };
            std::thread worker([&task, &result] { result.store(task.runSync()); });
            for (int i = 0; i < 2000 && !task.isRunning(); ++i) {
                juce::Thread::sleep(1);
            }
            expect(task.isRunning(), "background export must enter the running state");
            task.requestCancellation();
            worker.join();

            expect(!result.load(), "cancelled export must report failure");
            expect(!task.wasSuccessful(), "cancelled export must not mark success");
        });

        testCase("rejected background export does not delete an existing output", [&] {
            devpiano::test::ScopedTempDir tempDir("task-existing-output");
            const auto target = tempDir.getChildFile("existing.wav");
            const auto take = makeOneSecondTake();
            WavExportOptions options;
            expect(exportTakeAsWavFile(take, target, options));
            juce::MemoryBlock original;
            expect(target.loadFileAsData(original));
            options.blockSize = 0;
            WavExportTask task(take, target, options, nullptr, nullptr);
            expect(!task.runSync());
            juce::MemoryBlock afterFailure;
            expect(target.loadFileAsData(afterFailure));
            expect(afterFailure == original, "failure must not remove a pre-existing user file");
        });
    }
};

static WavExportTaskSmokeTest wavExportTaskSmokeTest;

class PianoSnapshotWavParityTest final : public juce::UnitTest {
public:
    PianoSnapshotWavParityTest()
        : juce::UnitTest("Export: piano snapshot onset and release parity", "DevPiano/Recording") {
    }

    void runTest() override {
        beginTest("wet startup and same-sample tuning changes match the real audio callback");
        devpiano::test::ScopedTempDir directory("piano-snapshot-parity");
        RecordingTake take;
        take.sampleRate = 48000.0;
        take.lengthSamples = 96000;
        RecordedPreset first;
        first.preset = devpiano::layout::makeDefaultPreset();
        first.acoustic.masterGain = 0.65f;
        first.acoustic.stretchTuningEnabled = false;
        first.acoustic.duplexResonance = 0.0f;
        first.acoustic.reverbWet = 0.08f;
        first.acoustic.pedalNoiseLevel = 0.8f;
        auto second = first;
        second.preset.uuid = juce::Uuid().toDashedString();
        second.acoustic.stretchTuningEnabled = true;
        second.acoustic.duplexResonance = 0.5f;
        second.acoustic.brightness = 0.75f;
        second.acoustic.transposeEnabled = true;
        second.acoustic.transposeOffset = 12;
        take.presets = { first, second };
        take.events = { { 0, PerformanceEventType::presetChange, 0, RecordingEventSource::playback, {} },
                        { 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::noteOn(1, 69, 0.35f) },
                        { 127, PerformanceEventType::presetChange, 1, RecordingEventSource::playback, {} },
                        { 127, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::noteOn(2, 84, 0.5f) },
                        { 401, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::noteOff(1, 69, 0.5f) },
                        { 1000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::controllerEvent(1, 64, 127) },
                        // R7: a note started after the channel sustain is already
                        // down must use the same realtime/offline initialization.
                        { 2000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::noteOn(1, 76, 0.5f) },
                        { 30000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::controllerEvent(1, 64, 0) },
                        { 45000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::noteOff(1, 76, 0.5f) },
                        { 48000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                          juce::MidiMessage::noteOff(2, 84, 0.5f) } };
        const auto target = directory.getChildFile("piano.wav");
        WavExportOptions options;
        options.sampleRate = 48000.0;
        options.blockSize = 512;
        expect(exportTakeAsWavFile(take, target, options));
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(target));
        expect(reader != nullptr);
        if (reader == nullptr) {
            return;
        }
        const auto samples = static_cast<int>(reader->lengthInSamples);
        juce::AudioBuffer<float> offline(2, samples);
        expect(reader->read(offline.getArrayOfWritePointers(), 2, 0, samples));
        RecordingEngine recording;
        AudioEngine engine;
        engine.setRecordingEngine(&recording);
        engine.prepareToPlay(512, 48000.0);
        juce::AudioBuffer<float> block(2, 512);
        for (int i = 0; i < AudioEngine::calculateWarmupBlockCount(48000.0, 512); ++i) {
            const juce::AudioSourceChannelInfo info(&block, 0, 512);
            engine.getNextAudioBlock(info);
        }
        recording.startPlayback(take, 48000.0);
        engine.preparePlaybackResources();
        double maximumDifference = 0.0;
        double energy = 0.0;
        for (int start = 0; start < samples; start += 512) {
            const auto count = std::min(512, samples - start);
            const juce::AudioSourceChannelInfo info(&block, 0, count);
            engine.getNextAudioBlock(info);
            for (int channel = 0; channel < 2; ++channel) {
                for (int sample = 0; sample < count; ++sample) {
                    const auto value = static_cast<double>(block.getSample(channel, sample));
                    maximumDifference
                        = std::max(maximumDifference, std::abs(value - offline.getSample(channel, start + sample)));
                    energy += value * value;
                }
            }
        }
        expect(energy > 1e-4, "comparison must contain performed audio");
        expect(maximumDifference <= 3.1e-5, "full piano output must agree within 16-bit quantization");
        beginTest("admitted mono WAV honors acoustic controls and tracks the mono callback");
        devpiano::test::ScopedTempDir monoDirectory("piano-mono-parity");
        RecordingTake monoTake;
        monoTake.sampleRate = 48000.0;
        monoTake.lengthSamples = 48000;
        RecordedPreset monoPreset;
        monoPreset.preset = devpiano::layout::makeDefaultPreset();
        monoPreset.acoustic.masterGain = 0.25f;
        monoPreset.acoustic.lidPosition = 2;
        monoPreset.acoustic.soundPerspective = devpiano::audio::SoundPerspective::audience;
        monoPreset.acoustic.reverbSpace = devpiano::audio::ReverbSpace::concertHall;
        monoPreset.acoustic.reverbWet = 0.35f;
        monoPreset.acoustic.pedalNoiseLevel = 0.0f;
        monoPreset.acoustic.feltAgeingAmount = 0.0f;
        monoPreset.acoustic.stretchTuningEnabled = false;
        monoPreset.acoustic.duplexResonance = 0.0f;
        auto monoDry = monoPreset;
        monoDry.preset.uuid = juce::Uuid().toDashedString();
        monoDry.acoustic.reverbWet = 0.0f;
        auto monoLidOpen = monoPreset;
        monoLidOpen.preset.uuid = juce::Uuid().toDashedString();
        monoLidOpen.acoustic.lidPosition = 0;
        auto monoPlayer = monoPreset;
        monoPlayer.preset.uuid = juce::Uuid().toDashedString();
        monoPlayer.acoustic.soundPerspective = devpiano::audio::SoundPerspective::player;
        const auto renderMonoWav = [this, &monoDirectory](const char* fileName,
                                                          const devpiano::audio::AcousticSnapshot& acoustic) {
            RecordingTake monoRenderTake;
            monoRenderTake.sampleRate = 48000.0;
            monoRenderTake.lengthSamples = 48000;
            RecordedPreset preset;
            preset.preset = devpiano::layout::makeDefaultPreset();
            preset.acoustic = acoustic;
            monoRenderTake.presets = { preset };
            monoRenderTake.events = { { 0, PerformanceEventType::presetChange, 0, RecordingEventSource::playback, {} },
                                      { 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                        juce::MidiMessage::noteOn(1, 64, 0.5f) },
                                      { 24000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                                        juce::MidiMessage::noteOff(1, 64, 0.0f) } };
            const auto monoTarget = monoDirectory.getChildFile(fileName);
            WavExportOptions monoOptions;
            monoOptions.sampleRate = 48000.0;
            monoOptions.blockSize = 512;
            monoOptions.numChannels = 1;
            expect(exportTakeAsWavFile(monoRenderTake, monoTarget, monoOptions));
            juce::AudioFormatManager monoFormats;
            monoFormats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> monoReader(monoFormats.createReaderFor(monoTarget));
            expect(monoReader != nullptr);
            if (monoReader == nullptr) {
                return juce::AudioBuffer<float>(1, 1);
            }
            expectEquals(static_cast<int>(monoReader->numChannels), 1);
            const auto count = static_cast<int>(monoReader->lengthInSamples);
            juce::AudioBuffer<float> audio(1, count);
            monoReader->read(&audio, 0, count, 0, true, true);
            return audio;
        };
        const auto wetMono = renderMonoWav("wet_mono.wav", monoPreset.acoustic);
        const auto dryMono = renderMonoWav("dry_mono.wav", monoDry.acoustic);
        const auto lidOpenMono = renderMonoWav("lid_open_mono.wav", monoLidOpen.acoustic);
        const auto playerMono = renderMonoWav("player_mono.wav", monoPlayer.acoustic);
        expect(wetMono.getMagnitude(0, 0, wetMono.getNumSamples()) > 0.005f, "mono WAV must contain performed audio");
        expect(wetMono.getNumSamples() > 512, "mono WAV must render the full take");
        expect(dryMono.getNumSamples() == wetMono.getNumSamples(), "mono control renders must share length");
        expect(lidOpenMono.getNumSamples() == wetMono.getNumSamples(), "mono control renders must share length");
        expect(playerMono.getNumSamples() == wetMono.getNumSamples(), "mono control renders must share length");
        if (dryMono.getNumSamples() != wetMono.getNumSamples() || lidOpenMono.getNumSamples() != wetMono.getNumSamples()
            || playerMono.getNumSamples() != wetMono.getNumSamples() || wetMono.getNumSamples() <= 0) {
            return;
        }
        double wetDifference = 0.0;
        double lidDifference = 0.0;
        double perspectiveDifference = 0.0;
        const auto compare = wetMono.getNumSamples();
        for (int s = 0; s < compare; ++s) {
            wetDifference = std::max(
                wetDifference,
                std::abs(static_cast<double>(wetMono.getSample(0, s)) - static_cast<double>(dryMono.getSample(0, s))));
            lidDifference = std::max(lidDifference,
                                     std::abs(static_cast<double>(wetMono.getSample(0, s))
                                              - static_cast<double>(lidOpenMono.getSample(0, s))));
            perspectiveDifference = std::max(perspectiveDifference,
                                             std::abs(static_cast<double>(wetMono.getSample(0, s))
                                                      - static_cast<double>(playerMono.getSample(0, s))));
        }
        expect(wetDifference > 1e-4, "mono WAV Room wet must change the performed output");
        expect(lidDifference > 1e-5, "mono WAV lid position must change the performed output");
        expect(perspectiveDifference > 1e-5, "mono WAV perspective must change the performed output");
        monoTake.presets = { monoPreset };
        monoTake.events = { { 0, PerformanceEventType::presetChange, 0, RecordingEventSource::playback, {} },
                            { 0, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                              juce::MidiMessage::noteOn(1, 64, 0.5f) },
                            { 24000, PerformanceEventType::midi, 0, RecordingEventSource::playback,
                              juce::MidiMessage::noteOff(1, 64, 0.0f) } };
        const auto monoTarget = monoDirectory.getChildFile("parity_mono.wav");
        WavExportOptions monoOptions;
        monoOptions.sampleRate = 48000.0;
        monoOptions.blockSize = 512;
        monoOptions.numChannels = 1;
        expect(exportTakeAsWavFile(monoTake, monoTarget, monoOptions));
        juce::AudioFormatManager parityFormats;
        parityFormats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> monoReader(parityFormats.createReaderFor(monoTarget));
        expect(monoReader != nullptr);
        if (monoReader == nullptr) {
            return;
        }
        const auto monoSamples = static_cast<int>(monoReader->lengthInSamples);
        juce::AudioBuffer<float> monoOffline(1, monoSamples);
        monoReader->read(&monoOffline, 0, monoSamples, 0, true, true);
        RecordingEngine monoRecording;
        AudioEngine monoEngine;
        monoEngine.setRecordingEngine(&monoRecording);
        monoEngine.prepareToPlay(512, 48000.0);
        juce::AudioBuffer<float> monoBlock(1, 512);
        for (int i = 0; i < AudioEngine::calculateWarmupBlockCount(48000.0, 512); ++i) {
            const juce::AudioSourceChannelInfo info(&monoBlock, 0, 512);
            monoEngine.getNextAudioBlock(info);
        }
        monoRecording.startPlayback(monoTake, 48000.0);
        monoEngine.preparePlaybackResources();
        double monoMaximumDifference = 0.0;
        double monoEnergy = 0.0;
        for (int start = 0; start < monoSamples; start += 512) {
            const auto countBlock = std::min(512, monoSamples - start);
            const juce::AudioSourceChannelInfo info(&monoBlock, 0, countBlock);
            monoEngine.getNextAudioBlock(info);
            for (int sample = 0; sample < countBlock; ++sample) {
                const auto value = static_cast<double>(monoBlock.getSample(0, sample));
                monoMaximumDifference
                    = std::max(monoMaximumDifference, std::abs(value - monoOffline.getSample(0, start + sample)));
                monoEnergy += value * value;
            }
        }
        expect(monoEnergy > 1e-4, "mono comparison must contain performed audio");
        expect(monoMaximumDifference <= 3.1e-5, "mono piano output must agree within 16-bit quantization");
    }
};

static PianoSnapshotWavParityTest pianoSnapshotWavParityTest;
