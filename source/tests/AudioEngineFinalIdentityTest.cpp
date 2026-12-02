#include <JuceHeader.h>

#include <thread>

#include "Audio/AudioDeviceDiagnostics.h"
#include "Audio/AudioEngine.h"
#include "Audio/BuiltinSynthesiser.h"
#include "Audio/HammerVoicing.h"
#include "Audio/PedalMerge.h"
#include "Audio/PianoSynthVoice.h"
#include "Export/WavExportOptions.h"
#include "Recording/RecordingEngine.h"
#include "Recording/RenderPipeline.h"

#include "AudioEngineTestSupport.h"

class AudioEngineFinalIdentityTest final : public juce::UnitTest {
public:
    AudioEngineFinalIdentityTest()
        : juce::UnitTest("AudioEngine: final playback identity", "DevPiano/Engine") {
    }

    void runTest() override {

        beginTest("live and playback holders release independently without cutting the remaining shared pitch");
        for (const auto releaseLiveFirst : { false, true }) {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.setBuiltinSynthTone(AudioEngine::BuiltinSynthTone::sine);
            engine.setAdsr(0.001f, 0.01f, 1.0f, 0.003f);
            engine.prepareToPlay(512, 48000.0);
            exhaustWarmup(engine, 512);
            devpiano::recording::RecordingTake take;
            take.sampleRate = 48000.0;
            take.lengthSamples = 4096;
            take.events
                = { { 10, devpiano::recording::PerformanceEventType::midi, 0,
                      devpiano::recording::RecordingEventSource::playback, juce::MidiMessage::noteOn(1, 69, 0.8f) },
                    { releaseLiveFirst ? 1600 : 600, devpiano::recording::PerformanceEventType::midi, 0,
                      devpiano::recording::RecordingEventSource::playback, juce::MidiMessage::noteOff(1, 69) } };
            rec.startPlayback(take, 48000.0);
            engine.getKeyboardState().noteOn(1, 69, 0.8f);
            auto buffer = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buffer, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            if (releaseLiveFirst) {
                engine.getKeyboardState().noteOff(1, 69, 0.0f);
            }
            engine.getNextAudioBlock({ &buffer, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(buffer.getRMSLevel(0, 384, 128) > 0.01f);
            expect(engine.getKeyboardState().isNoteOn(1, 69));
            if (!releaseLiveFirst) {
                engine.getKeyboardState().noteOff(1, 69, 0.0f);
            }
            for (int i = 0; i < 3; ++i) {
                engine.getNextAudioBlock({ &buffer, 0, 512 });
                engine.dispatchPendingDisplayEvents();
            }
            expectEquals(buffer.getMagnitude(0, 384, 128), 0.0f);
            expect(!engine.getKeyboardState().isNoteOn(1, 69));
            rec.stopPlaybackQuiescent();
        }

        beginTest("stored final notes ignore current input transpose, follow masks, and recorded input configuration");
        for (const auto mask : { std::uint16_t { 0 }, std::uint16_t { 1U << 9 }, std::uint16_t { 0xffff } }) {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);
            engine.setInputTranspose(true, 12, mask);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 2048;
            devpiano::recording::RecordedPreset snapshot;
            snapshot.acoustic.transposeEnabled = true;
            snapshot.acoustic.transposeOffset = -12;
            snapshot.acoustic.channelFollowKeyMask = mask;
            take.presets.push_back(snapshot);
            take.events = {
                { 0,
                  devpiano::recording::PerformanceEventType::presetChange,
                  0,
                  devpiano::recording::RecordingEventSource::computerKeyboard,
                  {} },
                { 10, devpiano::recording::PerformanceEventType::midi, 0,
                  devpiano::recording::RecordingEventSource::realtimeMidiBuffer,
                  juce::MidiMessage::noteOn(5, 76, 0.8f) },
                { 10, devpiano::recording::PerformanceEventType::midi, 0,
                  devpiano::recording::RecordingEventSource::realtimeMidiBuffer,
                  juce::MidiMessage::noteOn(10, 38, 0.8f) },
                { 600, devpiano::recording::PerformanceEventType::midi, 0,
                  devpiano::recording::RecordingEventSource::realtimeMidiBuffer, juce::MidiMessage::noteOff(5, 76) },
                { 600, devpiano::recording::PerformanceEventType::midi, 0,
                  devpiano::recording::RecordingEventSource::realtimeMidiBuffer, juce::MidiMessage::noteOff(10, 38) }
            };
            rec.startPlayback(take, 44100.0);
            auto buffer = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buffer, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(5, 76));
            expect(engine.getKeyboardState().isNoteOn(10, 38));
            expect(!engine.getKeyboardState().isNoteOn(5, 64));
            expect(!engine.getKeyboardState().isNoteOn(10, 26));
            expect(buffer.getMagnitude(0, 512) > 1.0e-5f);
            engine.setInputTranspose(true, 7, 0xffff);
            engine.getNextAudioBlock({ &buffer, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(!engine.getKeyboardState().isNoteOn(5, 76));
            expect(!engine.getKeyboardState().isNoteOn(10, 38));
            rec.stopPlaybackQuiescent();
        }
        beginTest("playback seek releases held notes and applies the requested take sample");
        {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 4096;
            take.events.push_back({
                .timestampSamples = 10,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOn(1, 60, 0.8f),
            });
            rec.startPlayback(take, 44100.0);

            auto playBuffer = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo playInfo(&playBuffer, 0, playBuffer.getNumSamples());
            engine.getNextAudioBlock(playInfo);
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(1, 60), "the playback note should be sounding before seek");

            rec.pausePlayback();
            rec.requestPlaybackSeek(1234);
            auto seekBuffer = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo seekInfo(&seekBuffer, 0, seekBuffer.getNumSamples());
            engine.getNextAudioBlock(seekInfo);
            engine.dispatchPendingDisplayEvents();

            expectEquals(static_cast<std::int64_t>(1234), rec.getPlaybackPositionInTakeSamples());
            expect(!engine.getKeyboardState().isNoteOn(1, 60), "seek must clear the currently sounding note");
            rec.stopPlaybackQuiescent();
        }
        beginTest("input configuration changes cannot redirect a stored note release");
        {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 2048;
            take.events.push_back({
                .timestampSamples = 10,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOn(1, 60, 0.8f),
            });
            take.events.push_back({
                .timestampSamples = 600,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOff(1, 60, 0.0f),
            });

            engine.setInputTranspose(true, 0);
            rec.startPlayback(take, 44100.0);
            engine.prepareToPlay(512, 44100.0);
            auto buf1 = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info1(&buf1, 0, buf1.getNumSamples());
            engine.getNextAudioBlock(info1);
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(1, 60), "Note 60 should be active in keyboard state");

            engine.setInputTranspose(true, 1);

            auto buf2 = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info2(&buf2, 0, buf2.getNumSamples());
            engine.getNextAudioBlock(info2);
            engine.dispatchPendingDisplayEvents();

            expect(!engine.getKeyboardState().isNoteOn(1, 60),
                   "Note 60 must be released using original snapshot identity");
            expect(!engine.getKeyboardState().isNoteOn(1, 61), "Note 61 must never be active");

            rec.stopPlaybackQuiescent();
        }
        beginTest("repeated stored attacks stay held until their last FIFO release");
        {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 3000;
            take.events.push_back({
                .timestampSamples = 10,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOn(1, 60, 0.8f),
            });
            take.events.push_back({
                .timestampSamples = 600,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOn(1, 60, 0.8f),
            });
            take.events.push_back({
                .timestampSamples = 1100,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOff(1, 60, 0.0f),
            });
            take.events.push_back({
                .timestampSamples = 1600,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOff(1, 60, 0.0f),
            });

            engine.setInputTranspose(true, 0);
            rec.startPlayback(take, 44100.0);
            engine.prepareToPlay(512, 44100.0);
            auto buf1 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf1, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(1, 60));

            engine.setInputTranspose(true, 2);

            auto buf2 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf2, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(1, 60), "Both stored attacks keep the same final pitch");
            expect(!engine.getKeyboardState().isNoteOn(1, 62));

            auto buf3 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf3, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(1, 60), "The remaining FIFO holder must stay sounding");

            auto buf4 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf4, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(!engine.getKeyboardState().isNoteOn(1, 60), "The final FIFO release stops the stored pitch");

            rec.stopPlaybackQuiescent();
        }
        beginTest("QUAL-018: Device rate switching retains identity releases without UI panic");
        {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 3000;
            take.events.push_back({
                .timestampSamples = 10,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOn(1, 60, 0.8f),
            });
            take.events.push_back({
                .timestampSamples = 800,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOff(1, 60, 0.0f),
            });

            engine.setInputTranspose(true, 3);
            rec.startPlayback(take, 44100.0);
            engine.prepareToPlay(512, 44100.0);
            auto buf1 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf1, 0, 512 });
            engine.dispatchPendingDisplayEvents();
            expect(engine.getKeyboardState().isNoteOn(1, 60));

            engine.prepareToPlay(512, 48000.0);
            exhaustWarmup(engine, 512);

            auto buf2 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf2, 0, 512 });
            engine.dispatchPendingDisplayEvents();

            expect(!engine.getKeyboardState().isNoteOn(1, 60), "Device rate switch must retain identity release");

            rec.stopPlaybackQuiescent();
        }
        beginTest("display event dispatch does not fire spurious noteOn during noteOff or all-notes-off");
        {
            class SequenceListener final : public juce::MidiKeyboardState::Listener {
            public:
                void handleNoteOn(juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber,
                                  float velocity) override {
                    noteOnEvents.push_back({ midiChannel, midiNoteNumber, velocity });
                }
                void handleNoteOff(juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber,
                                   float velocity) override {
                    noteOffEvents.push_back({ midiChannel, midiNoteNumber, velocity });
                }

                struct Event {
                    int channel;
                    int note;
                    float velocity;
                };
                std::vector<Event> noteOnEvents;
                std::vector<Event> noteOffEvents;
            };

            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);

            SequenceListener listener;
            engine.getKeyboardState().addListener(&listener);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 44100.0;
            take.lengthSamples = 3000;
            // Block 1 (samples 0..511): NoteOn at 100
            take.events.push_back({
                .timestampSamples = 100,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOn(1, 60, 0.8f),
            });
            // Block 2 (samples 512..1023): NoteOff at 600
            take.events.push_back({
                .timestampSamples = 600,
                .type = devpiano::recording::PerformanceEventType::midi,
                .source = devpiano::recording::RecordingEventSource::playback,
                .message = juce::MidiMessage::noteOff(1, 60, 0.0f),
            });

            rec.startPlayback(take, 44100.0);

            // Process Block 1 (NoteOn)
            auto buf1 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf1, 0, 512 });
            engine.dispatchPendingDisplayEvents();

            expectEquals(static_cast<int>(listener.noteOnEvents.size()), 1,
                         "Must receive exactly 1 noteOn during attack");
            expectEquals(static_cast<int>(listener.noteOffEvents.size()), 0, "Must receive 0 noteOff during attack");
            if (!listener.noteOnEvents.empty()) {
                expectEquals(listener.noteOnEvents[0].channel, 1);
                expectEquals(listener.noteOnEvents[0].note, 60);
            }

            listener.noteOnEvents.clear();
            listener.noteOffEvents.clear();

            // Process Block 2 (NoteOff)
            auto buf2 = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buf2, 0, 512 });
            engine.dispatchPendingDisplayEvents();

            expectEquals(static_cast<int>(listener.noteOnEvents.size()), 0,
                         "Must NOT fire spurious noteOn when note is released");
            expectEquals(static_cast<int>(listener.noteOffEvents.size()), 1,
                         "Must fire exactly 1 noteOff when note is released");
            if (!listener.noteOffEvents.empty()) {
                expectEquals(listener.noteOffEvents[0].channel, 1);
                expectEquals(listener.noteOffEvents[0].note, 60);
            }

            rec.stopPlaybackQuiescent();
            engine.getKeyboardState().removeListener(&listener);
        }
    }
};

static AudioEngineFinalIdentityTest audioEngineFinalIdentityTest;

// =============================================================================
// Phase 25-A: AudioDeviceDiagnostics & Linux ALSA/JACK Driver State Robustness
// =============================================================================
