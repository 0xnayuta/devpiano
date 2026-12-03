#include <JuceHeader.h>

#include <array>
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

class AudioDeviceDiagnosticsLinuxTest final : public juce::UnitTest {
public:
    AudioDeviceDiagnosticsLinuxTest()
        : juce::UnitTest("AudioEngine: Linux ALSA/JACK Diagnostics & Negotiation", "DevPiano/Engine") {
    }

    void runTest() override {
        beginTest("Linux native ALSA device state exact match diagnosis");
        {
            devpiano::audio::SavedAudioDeviceState saved {
                .hasSavedDeviceStateXml = true,
                .deviceType = "ALSA",
                .inputDeviceName = "",
                .outputDeviceName = "default",
                .sampleRate = 48000.0,
                .bufferSize = 256,
            };
            devpiano::audio::LiveAudioDeviceState live {
                .hasLiveDevice = true,
                .backendName = "ALSA",
                .deviceName = "default",
                .inputDeviceName = "",
                .outputDeviceName = "default",
                .sampleRate = 48000.0,
                .bufferSize = 256,
                .defaultBufferSize = 256,
                .availableBufferSizes = { 64, 128, 256, 512, 1024 },
            };

            const auto diag = devpiano::audio::buildAudioDeviceDiagnostics(saved, live);
            expectEquals(diag.restoreOutcome, juce::String("exact"), "Native ALSA match should be exact");
            expect(diag.mismatchReasons.isEmpty(), "No mismatch reasons on exact ALSA match");
            expect(diag.compactSummary.contains("ALSA"), "Compact summary should mention ALSA");
            expect(diag.compactSummary.contains("48000 Hz"), "Compact summary should mention 48000 Hz");
            expect(diag.compactSummary.contains("256 smp"), "Compact summary should mention 256 smp");
        }

        beginTest("Cross-platform migration from Windows to Linux ALSA detects backend mismatch");
        {
            devpiano::audio::SavedAudioDeviceState savedFromWindows {
                .hasSavedDeviceStateXml = true,
                .deviceType = "Windows Audio",
                .inputDeviceName = "",
                .outputDeviceName = "Speakers (Realtek Audio)",
                .sampleRate = 44100.0,
                .bufferSize = 512,
            };
            devpiano::audio::LiveAudioDeviceState liveOnLinuxAlsa {
                .hasLiveDevice = true,
                .backendName = "ALSA",
                .deviceName = "PulseAudio Sound Server",
                .inputDeviceName = "",
                .outputDeviceName = "default",
                .sampleRate = 48000.0,
                .bufferSize = 256,
                .defaultBufferSize = 256,
                .availableBufferSizes = { 128, 256, 512 },
            };

            const auto diag = devpiano::audio::buildAudioDeviceDiagnostics(savedFromWindows, liveOnLinuxAlsa);
            expectEquals(diag.restoreOutcome, juce::String("fallback suspected"),
                         "Cross-platform migration to ALSA should identify fallback");
            expect(diag.mismatchReasons.contains("backend"), "Should identify backend mismatch");
            expect(diag.mismatchReasons.contains("output device"), "Should identify output device mismatch");
        }

        beginTest("Linux buffer size and sample rate negotiation calculations");
        {
            // Low latency Linux buffer (e.g. 64 or 128 samples under JACK / ALSA)
            const auto warmup64 = AudioEngine::calculateWarmupBlockCount(48000.0, 64);
            expectGreaterThan(warmup64, 0, "Warmup block count must be positive for 64-sample buffer");

            const auto preroll64 = AudioEngine::calculatePlaybackStartPreRollBlockCount(48000.0, 64);
            expectGreaterThan(preroll64, 0, "Preroll block count must be positive for 64-sample buffer");

            // High sample rate (96kHz / 192kHz) under Linux pro-audio
            const auto warmup96k = AudioEngine::calculateWarmupBlockCount(96000.0, 256);
            expectGreaterThan(warmup96k, 0, "Warmup block count must be positive for 96kHz");

            // Exercise AudioEngine lifecycle with Linux typical 48kHz / 128 samples
            AudioEngine engine;
            engine.prepareToPlay(128, 48000.0);
            auto buf = makeBlock(2, 128);
            const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
            engine.getNextAudioBlock(info);
            expectEquals(buf.getNumSamples(), 128);
            engine.releaseResources();
        }
    }
};

static AudioDeviceDiagnosticsLinuxTest audioDeviceDiagnosticsLinuxTest;

// =============================================================================

class AudioEngineHammerVoicingTest final : public juce::UnitTest {
public:
    AudioEngineHammerVoicingTest()
        : juce::UnitTest("AudioEngine: hammer voicing publication", "DevPiano/Engine") {
    }

    void runTest() override {
        beginTest("callback retains complete voicing without waiting for an unfinished publication");
        AudioEngine engine;
        auto previous = devpiano::audio::kCalibratedHammerVoicing;
        previous.anchors[0].loudnessDeltaDb = -7.5f;
        expect(engine.setHammerVoicing(previous));
        engine.prepareToPlay(512, 44100.0);
        exhaustWarmup(engine, 512);

        auto next = previous;
        next.anchors[2].rolloffDelta = 0.5f;
        expect(engine.setHammerVoicing(next));
        engine.setPianoParameters(0.75f, 0.55f, 0.4f);
        engine.getKeyboardState().noteOn(1, 60, 0.8f);

        auto buffer = makeBlock(2, 512);
        const juce::AudioSourceChannelInfo info(&buffer, 0, buffer.getNumSamples());
        juce::WaitableEvent callbackFinished;
        const auto sequence = engine.pendingHammerVoicingSequence.fetch_add(1, std::memory_order_acq_rel);
        std::thread audioThread([&] {
            engine.getNextAudioBlock(info);
            callbackFinished.signal();
        });
        const auto completedBeforePublication = callbackFinished.wait(2000.0);
        engine.pendingHammerVoicingSequence.store(sequence + 2, std::memory_order_release);
        audioThread.join();

        expect(completedBeforePublication, "the callback must finish while the publisher remains paused");
        if (!completedBeforePublication) {
            return;
        }
        expect(devpiano::audio::isSameHammerVoicing(engine.activeAcoustic.hammerVoicing, previous),
               "an unfinished publication must preserve the last complete audio snapshot");
        expectWithinAbsoluteError(engine.activeAcoustic.brightness, 0.75f, 0.0001f,
                                  "unrelated parameter updates must not wait for voicing");
        expectGreaterThan(buffer.getMagnitude(0, buffer.getNumSamples()), 0.0f,
                          "the callback must continue rendering the held note");
        expect(devpiano::audio::isSameHammerVoicing(engine.captureAcousticSnapshot().hammerVoicing, next),
               "recording capture must retain the message-thread voicing rather than the deferred audio value");

        engine.getNextAudioBlock(info);
        expect(devpiano::audio::isSameHammerVoicing(engine.activeAcoustic.hammerVoicing, next),
               "the deferred publication must be applied by the next block without another setter call");
    }
};

static AudioEngineHammerVoicingTest audioEngineHammerVoicingTest;

// =============================================================================
class AudioEnginePolyphonyTest final : public juce::UnitTest {
public:
    AudioEnginePolyphonyTest()
        : juce::UnitTest("AudioEngine: hot-switchable piano polyphony", "DevPiano/Engine") {
    }

    void runTest() override {
        beginTest("fixed 24-slot pool hot-switches at block boundaries");
        {
            AudioEngine engine;
            expectEquals(engine.getPianoVoicePoolSize(), 24);
            engine.prepareToPlay(512, 44100.0);
            engine.setPianoVoiceCount(12);
            expectEquals(engine.getPianoVoiceCount(), 12);
            auto block = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info(&block, 0, block.getNumSamples());
            engine.getNextAudioBlock(info);
            expectEquals(engine.getActivePianoVoiceCount(), 12);

            engine.setPianoVoiceCount(24);
            engine.getNextAudioBlock(info);
            expectEquals(engine.getActivePianoVoiceCount(), 24);

            engine.prepareToPlay(512, 96000.0);
            expectEquals(engine.getPianoVoicePoolSize(), 24);
            expectEquals(engine.getActivePianoVoiceCount(), 24);
        }

        beginTest("new slots receive the latest ADSR after hot expansion");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);
            engine.setAdsr(0.02f, 0.3f, 0.7f, 0.45f);
            engine.setPianoVoiceCount(12);
            auto block = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info(&block, 0, block.getNumSamples());
            engine.getNextAudioBlock(info);

            engine.setPianoVoiceCount(24);
            engine.getNextAudioBlock(info);
            auto* voice = dynamic_cast<PianoSynthVoice*>(engine.synth.getVoice(20));
            expect(voice != nullptr);
            if (voice != nullptr) {
                // PianoSynthVoice intentionally clamps attack/decay/sustain;
                // release is the parameter that proves the latest snapshot reached slot 20.
                const auto adsr = voice->getAdsrParameters();
                expectWithinAbsoluteError(adsr.attack, 0.0002f, 1e-5f);
                expectWithinAbsoluteError(adsr.decay, 0.001f, 1e-5f);
                expectWithinAbsoluteError(adsr.sustain, 1.0f, 1e-5f);
                expectWithinAbsoluteError(adsr.release, 0.45f, 1e-5f);
            }
        }

        beginTest("24 to 12 natural drain keeps NoteOff identity and releases high slots");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(48000.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            for (auto index = 0; index < 24; ++index) {
                auto* voice = new PianoSynthVoice();
                voice->setVoiceIndex(index);
                synth.addVoice(voice);
            }

            synth.setActiveVoiceLimit(24);
            for (auto note = 48; note <= 71; ++note) {
                synth.noteOn(1, note, 0.8f);
            }
            auto* highVoice = dynamic_cast<PianoSynthVoice*>(synth.getVoice(20));
            expect(highVoice != nullptr);
            if (highVoice == nullptr) {
                return;
            }
            const auto highNote = highVoice->getCurrentlyPlayingNote();
            expect(highVoice->isVoiceActive());
            expect(highVoice->isKeyDown());

            synth.setActiveVoiceLimit(12);
            expect(highVoice->isVoiceActive());
            for (auto note = 60; note <= 71; ++note) {
                synth.noteOff(1, note, 0.5f, true);
            }
            expect(!highVoice->isKeyDown());
            expectEquals(highVoice->getCurrentlyPlayingNote(), highNote);

            juce::AudioBuffer<float> block(2, 512);
            for (auto i = 0; i < 400; ++i) {
                block.clear();
                synth.renderNextBlock(block, juce::MidiBuffer(), 0, block.getNumSamples());
            }
            expect(!highVoice->isVoiceActive(), "high slots must drain naturally after the limit drops");

            synth.noteOn(1, 72, 0.8f);
            auto activeVoices = 0;
            for (auto index = 0; index < synth.getNumVoices(); ++index) {
                if (auto* voice = dynamic_cast<PianoSynthVoice*>(synth.getVoice(index));
                    voice != nullptr && voice->isVoiceActive()) {
                    ++activeVoices;
                }
            }
            expect(activeVoices <= 12, "new allocations must stay inside the active limit");
        }

        beginTest("repeated NoteOff does not restart a released high-slot tail");
        {
            class TailStopVoice final : public juce::SynthesiserVoice {
            public:
                bool canPlaySound(juce::SynthesiserSound*) override {
                    return true;
                }
                void startNote(int, float, juce::SynthesiserSound*, int) override {
                }
                void stopNote(float, bool allowTailOff) override {
                    ++stopCount;
                    if (!allowTailOff) {
                        clearCurrentNote();
                    }
                }
                void pitchWheelMoved(int) override {
                }
                void controllerMoved(int, int) override {
                }
                void renderNextBlock(juce::AudioBuffer<float>&, int, int) override {
                }
                void renderNextBlock(juce::AudioBuffer<double>&, int, int) override {
                }
                int stopCount = 0;
            };

            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(48000.0);
            synth.addSound(new PianoSynthSound());
            for (auto index = 0; index < 21; ++index) {
                synth.addVoice(new TailStopVoice());
            }
            synth.setActiveVoiceLimit(24);
            for (auto note = 48; note <= 68; ++note) {
                synth.noteOn(1, note, 0.8f);
            }
            auto* highVoice = dynamic_cast<TailStopVoice*>(synth.getVoice(20));
            expect(highVoice != nullptr);
            if (highVoice == nullptr) {
                return;
            }
            expect(highVoice->isVoiceActive());
            synth.setActiveVoiceLimit(12);
            synth.noteOff(1, 68, 0.5f, true);
            expect(highVoice->isVoiceActive());
            expectEquals(highVoice->stopCount, 1);
            synth.noteOff(1, 68, 0.5f, true);
            expectEquals(highVoice->stopCount, 1, "repeated NoteOff must not restart a released high-slot tail");
        }

        beginTest("each active limit caps the number of sounding piano voices");
        for (const auto limit : { 12, 16, 20, 24 }) {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(48000.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            for (auto index = 0; index < 24; ++index) {
                auto* voice = new PianoSynthVoice();
                voice->setVoiceIndex(index);
                synth.addVoice(voice);
            }
            synth.setActiveVoiceLimit(limit);
            for (auto note = 36; note < 60; ++note) {
                synth.noteOn(1, note, 0.8f);
            }
            auto activeVoices = 0;
            for (auto index = 0; index < synth.getNumVoices(); ++index) {
                if (auto* voice = dynamic_cast<PianoSynthVoice*>(synth.getVoice(index));
                    voice != nullptr && voice->isVoiceActive()) {
                    ++activeVoices;
                }
            }
            expect(activeVoices <= limit, "active voices must stay inside the configured limit");
            expect(activeVoices == limit, "a dense chord must fill exactly the configured limit");
        }

        beginTest("offline renderer uses the fixed 24-slot pool and active limit");
        {
            devpiano::exporting::WavExportOptions options;
            options.sampleRate = 48000.0;
            options.blockSize = 512;
            options.bitsPerSample = 24;
            options.adsr = { 0.02f, 0.3f, 0.7f, 0.45f };
            options.pianoVoiceCount = 16;

            devpiano::audio::BuiltinSynthesiser synth;
            devpiano::recording::initialiseOfflinePianoSynth(synth, options, options.pianoVoiceCount);
            expectEquals(synth.getNumVoices(), 24);
            expectEquals(synth.getActiveVoiceLimit(), 16);
            auto* voice = dynamic_cast<PianoSynthVoice*>(synth.getVoice(23));
            expect(voice != nullptr);
            if (voice != nullptr) {
                const auto adsr = voice->getAdsrParameters();
                expectWithinAbsoluteError(adsr.attack, 0.0002f, 1e-5f);
                expectWithinAbsoluteError(adsr.decay, 0.001f, 1e-5f);
                expectWithinAbsoluteError(adsr.release, 0.45f, 1e-5f);
            }

            options.pianoVoiceCount = 13;
            devpiano::recording::initialiseOfflinePianoSynth(synth, options, options.pianoVoiceCount);
            expectEquals(synth.getNumVoices(), 24);
            expectEquals(synth.getActiveVoiceLimit(), devpiano::audio::kDefaultPianoVoiceCount,
                         "offline renderer must reject unsupported voice counts");
        }
    }
};

static AudioEnginePolyphonyTest audioEnginePolyphonyTest;

class AudioEngineAuditPhaseATest final : public juce::UnitTest {
public:
    AudioEngineAuditPhaseATest()
        : juce::UnitTest("AudioEngine: AUDIT-005 phase A boundaries", "DevPiano/Engine") {
    }

    void runTest() override {
        beginTest("captureAcousticSnapshot reads the live una corda state");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setSoftPedalDown(true);
            expect(engine.isSoftPedalDown());
            expect(engine.captureAcousticSnapshot().unaCorda, "AUDIT-005:QUAL-008 snapshot must own unaCorda");
            engine.setSoftPedalDown(false);
            expect(!engine.captureAcousticSnapshot().unaCorda);
            engine.releaseResources();
        }

        beginTest("live soft pedal release overrides a recorded preset baseline");
        {
            using devpiano::audio::mergeSoftPedalValue;
            expectEquals(mergeSoftPedalValue(0, 127, false), std::uint8_t { 127 });
            expectEquals(mergeSoftPedalValue(0, 127, true), std::uint8_t { 0 },
                         "AUDIT-005:ERR-016 live release must lift the recorded baseline");
            expectEquals(mergeSoftPedalValue(127, 0, false), std::uint8_t { 127 });
            expectEquals(mergeSoftPedalValue(127, 0, true), std::uint8_t { 127 });
        }

        beginTest("same-sample preset snapshot applies before the boundary note-on");
        {
            devpiano::recording::RecordingEngine rec;
            AudioEngine engine;
            engine.setRecordingEngine(&rec);
            engine.prepareToPlay(512, 48000.0);
            exhaustWarmup(engine, 512);

            devpiano::recording::RecordingTake take;
            take.sampleRate = 48000.0;
            take.lengthSamples = 4096;
            devpiano::recording::RecordedPreset preset;
            preset.acoustic.builtinTone = devpiano::core::BuiltinTone::sine;
            preset.acoustic.layers.enabled = false;
            take.presets.push_back(preset);
            take.events.push_back({ 0,
                                    devpiano::recording::PerformanceEventType::presetChange,
                                    0,
                                    devpiano::recording::RecordingEventSource::playback,
                                    {} });
            rec.startPlayback(take, 48000.0);
            engine.getKeyboardState().noteOn(1, 60, 0.8f);

            auto buffer = makeBlock(2, 512);
            engine.getNextAudioBlock({ &buffer, 0, 512 });
            expect(buffer.getMagnitude(0, 512) > 1.0e-5f,
                   "AUDIT-005:ERR-015 boundary note-on must sound on the post-snapshot instrument");
            rec.stopPlaybackQuiescent();
            engine.releaseResources();
        }

        beginTest("same-pitch retrigger refreshes the voice stealing recency");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(44100.0);
            synth.addSound(new PianoSynthSound());
            std::array<PianoSynthVoice*, 4> voices {};
            for (std::size_t index = 0; index < voices.size(); ++index) {
                auto* voice = new PianoSynthVoice();
                voice->setVoiceIndex(static_cast<int>(index));
                voices[index] = voice;
                synth.addVoice(voice);
            }
            synth.setActiveVoiceLimit(static_cast<int>(voices.size()));

            synth.noteOn(1, 60, 0.8f);
            synth.noteOn(1, 64, 0.8f);
            synth.noteOn(1, 67, 0.8f);
            synth.noteOn(1, 72, 0.8f);
            synth.noteOn(1, 64, 0.9f);
            expectEquals(voices[1]->getCurrentlyPlayingNote(), 64);

            synth.noteOn(1, 76, 0.9f);
            expectEquals(voices[1]->getCurrentlyPlayingNote(), 64,
                         "AUDIT-005:QUAL-009 the just-retriggered voice must not be stolen first");
            expectEquals(voices[2]->getCurrentlyPlayingNote(), 76);
        }
    }
};

static AudioEngineAuditPhaseATest audioEngineAuditPhaseATest;
