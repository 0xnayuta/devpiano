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

class AudioEngineLifecycleTest : public juce::UnitTest {
public:
    AudioEngineLifecycleTest()
        : juce::UnitTest("AudioEngine: lifecycle", "DevPiano/Engine") {
    }
    void runTest() override {
        beginTest("physical voice zero preserves channel identity for soft pedal and release");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(48000.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            auto* first = new PianoSynthVoice();
            auto* second = new PianoSynthVoice();
            first->setVoiceIndex(0);
            second->setVoiceIndex(1);
            synth.addVoice(first);
            synth.addVoice(second);
            synth.handleController(1, 67, 80);
            synth.noteOn(1, 60, 0.8f);
            synth.handleController(2, 67, 0);
            synth.noteOn(2, 60, 0.8f);
            expect(first->isSoftPedalDown());
            expectEquals(first->getSoftPedalAmount(), 80.0f / 127.0f);
            expect(!second->isSoftPedalDown());
            synth.noteOff(2, 60, 0.0f, false);
            expect(first->getCurrentlyPlayingNote() == 60 && first->isKeyDown());
            expectEquals(second->getCurrentlyPlayingNote(), -1);
            synth.noteOff(1, 60, 0.0f, false);
            expectEquals(first->getCurrentlyPlayingNote(), -1);
        }
        beginTest("reused callback buffers are overwritten without touching surrounding samples");
        {
            AudioEngine engine;
            engine.setBuiltinSynthTone(AudioEngine::BuiltinSynthTone::sine);
            engine.prepareToPlay(512, 44100.0);
            juce::AudioBuffer<float> buffer(2, 520);
            for (int channel = 0; channel < 2; ++channel) {
                std::fill_n(buffer.getWritePointer(channel), 520, 0.75f);
            }
            const juce::AudioSourceChannelInfo info(&buffer, 4, 512);
            engine.getNextAudioBlock(info);
            expectEquals(buffer.getMagnitude(4, 512), 0.0f);
            for (int channel = 0; channel < 2; ++channel) {
                expectEquals(buffer.getSample(channel, 0), 0.75f);
                expectEquals(buffer.getSample(channel, 519), 0.75f);
            }
            exhaustWarmup(engine, 512);
            engine.getKeyboardState().noteOn(1, 60, 0.8f);
            engine.getNextAudioBlock(info);
            engine.requestAllNotesOff();
            engine.getNextAudioBlock(info);
            expectEquals(buffer.getMagnitude(4, 512), 0.0f);
            expectEquals(buffer.getSample(0, 0), 0.75f);
            expectEquals(buffer.getSample(1, 519), 0.75f);
        }
        beginTest("first two blocks after prepareToPlay are silent");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setMasterGain(1.0f);

            auto buf1 = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info1(&buf1, 0, buf1.getNumSamples());
            engine.getNextAudioBlock(info1);
            expectEquals(countNonZeroSamples(buf1, info1.startSample, info1.numSamples), 0);

            auto buf2 = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info2(&buf2, 0, buf2.getNumSamples());
            engine.getNextAudioBlock(info2);
            expectEquals(countNonZeroSamples(buf2, info2.startSample, info2.numSamples), 0);
        }
        beginTest("re-prepare after release works");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);
            engine.releaseResources();
            engine.prepareToPlay(256, 48000.0);
            exhaustWarmup(engine, 256);
            engine.getKeyboardState().noteOn(1, 60, 0.8f);
            auto buf = makeBlock(2, 256);
            const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
            engine.getNextAudioBlock(info);
            expect(countNonZeroSamples(buf, info.startSample, info.numSamples) > 0,
                   "re-prepared engine must render a held note (synth usable again)");
        }
        beginTest("releaseResources silences running notes (post-release silence)");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);
            engine.releaseResources();
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);
            // No MIDI fed — should be silent.
            auto buf = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
            engine.getNextAudioBlock(info);
            expectEquals(countNonZeroSamples(buf, info.startSample, info.numSamples), 0);
        }
        beginTest("piano polyphony applies on prepare and rejects unsupported values");
        {
            AudioEngine engine;
            expectEquals(engine.getActivePianoVoiceCount(), devpiano::audio::kDefaultPianoVoiceCount);
            engine.setPianoVoiceCount(20);
            expectEquals(engine.getPianoVoiceCount(), 20);
            engine.prepareToPlay(512, 44100.0);
            expectEquals(engine.getActivePianoVoiceCount(), 20);
            engine.setPianoVoiceCount(13);
            expectEquals(engine.getPianoVoiceCount(), 20);
            engine.setPianoVoiceCount(24);
            engine.prepareToPlay(512, 44100.0);
            expectEquals(engine.getActivePianoVoiceCount(), 24);
        }
    }
};
static AudioEngineLifecycleTest audioEngineLifecycleTest;

// =============================================================================
class BuiltinSynthesiserExecutionTest : public juce::UnitTest {
public:
    BuiltinSynthesiserExecutionTest()
        : juce::UnitTest("BuiltinSynthesiser: execution and lock-free SLA", "DevPiano/Engine") {
    }

    void runTest() override {
        beginTest("THR-001/PERF-001: sustain pedal CC64 holds notes past noteOff until pedal release");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(44100.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            auto* v0 = new PianoSynthVoice();
            v0->setVoiceIndex(0);
            synth.addVoice(v0);

            synth.handleController(1, 64, 127);
            expect(synth.isSustainPedalDown(1));

            synth.noteOn(1, 60, 0.8f);
            expect(v0->isVoiceActive());
            expectEquals(v0->getCurrentlyPlayingNote(), 60);
            expect(v0->isKeyDown());
            expect(v0->isSustainPedalDown());

            // Release key while pedal is held
            synth.noteOff(1, 60, 0.0f, false);
            expect(!v0->isKeyDown());
            expect(v0->isSustainPedalDown());
            expect(v0->isVoiceActive());
            expectEquals(v0->getCurrentlyPlayingNote(), 60);

            // Release sustain pedal
            synth.handleController(1, 64, 0);
            expect(!synth.isSustainPedalDown(1));
            expect(!v0->isSustainPedalDown());
        }

        beginTest("sostenuto pedal CC66 latches only keys held down when engaged");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(44100.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            auto* v0 = new PianoSynthVoice();
            auto* v1 = new PianoSynthVoice();
            v0->setVoiceIndex(0);
            v1->setVoiceIndex(1);
            synth.addVoice(v0);
            synth.addVoice(v1);

            // Note 60 held down first
            synth.noteOn(1, 60, 0.8f);
            expect(v0->isKeyDown());

            // Sostenuto pressed while note 60 is held
            synth.handleController(1, 66, 127);
            expect(synth.isSostenutoPedalDown(1));
            expect(v0->isSostenutoPedalDown());

            // Note 64 pressed AFTER sostenuto was engaged
            synth.noteOn(1, 64, 0.8f);
            expect(v1->isKeyDown());
            expect(!v1->isSostenutoPedalDown());

            // Release both keys
            synth.noteOff(1, 60, 0.0f, false);
            synth.noteOff(1, 64, 0.0f, false);

            // v0 was latched by sostenuto, so it stays active
            expect(v0->isVoiceActive());
            expectEquals(v0->getCurrentlyPlayingNote(), 60);

            // v1 was not latched by sostenuto, so it stops immediately
            expect(!v1->isVoiceActive());
            expectEquals(v1->getCurrentlyPlayingNote(), -1);

            // Release sostenuto pedal
            synth.handleController(1, 66, 0);
            expect(!synth.isSostenutoPedalDown(1));
        }

        beginTest("voice stealing prioritizes target pitch, released voices, and unprotected voices");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(44100.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            auto* v0 = new PianoSynthVoice();
            auto* v1 = new PianoSynthVoice();
            v0->setVoiceIndex(0);
            v1->setVoiceIndex(1);
            synth.addVoice(v0);
            synth.addVoice(v1);

            // Start notes 60 and 72
            synth.noteOn(1, 60, 0.8f);
            synth.noteOn(1, 72, 0.8f);
            expect(v0->isVoiceActive() && v1->isVoiceActive());

            // Release key 72 with sustain UP (voice 1 enters released phase)
            synth.noteOff(1, 72, 0.5f, true);
            expect(v1->isPlayingButReleased());
            expect(!v0->isPlayingButReleased());

            // New note 65 should steal released voice (v1) rather than held key (v0)
            synth.noteOn(1, 65, 0.8f);
            expectEquals(v0->getCurrentlyPlayingNote(), 60);
            expectEquals(v1->getCurrentlyPlayingNote(), 65);

            // Re-trigger note 60: should steal voice currently playing note 60 (v0)
            synth.noteOn(1, 60, 0.9f);
            expectEquals(v0->getCurrentlyPlayingNote(), 60);
            expectEquals(v1->getCurrentlyPlayingNote(), 65);
        }

        beginTest("zero-length renderNextBlock consumes explicit zero-offset MIDI without audio advance");
        {
            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(44100.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            auto* v0 = new PianoSynthVoice();
            v0->setVoiceIndex(0);
            synth.addVoice(v0);

            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 67, 0.75f), 0);

            juce::AudioBuffer<float> buf(2, 64);
            buf.clear();
            synth.renderNextBlock(buf, midi, 0, 0);

            expect(v0->isVoiceActive());
            expectEquals(v0->getCurrentlyPlayingNote(), 67);
            expectEquals(buf.getMagnitude(0, 64), 0.0f);
        }

        beginTest("block boundary MIDI event executes exactly once without duplicate dispatch");
        {
            class CountingVoice final : public juce::SynthesiserVoice {
            public:
                bool canPlaySound(juce::SynthesiserSound*) override {
                    return true;
                }
                void startNote(int, float, juce::SynthesiserSound*, int) override {
                    ++noteOnCount;
                }
                void stopNote(float, bool) override {
                    ++noteOffCount;
                    clearCurrentNote();
                }
                void pitchWheelMoved(int) override {
                }
                void controllerMoved(int, int) override {
                    ++controllerCount;
                }
                void renderNextBlock(juce::AudioBuffer<float>&, int, int) override {
                }
                void renderNextBlock(juce::AudioBuffer<double>&, int, int) override {
                }

                int noteOnCount = 0;
                int noteOffCount = 0;
                int controllerCount = 0;
            };

            devpiano::audio::BuiltinSynthesiser synth;
            synth.setCurrentPlaybackSampleRate(44100.0);
            synth.setPedalAcousticsEnabled(true);
            synth.addSound(new PianoSynthSound());
            auto* voice = new CountingVoice();
            synth.addVoice(voice);

            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 128);
            midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 64), 128);

            juce::AudioBuffer<float> buf(2, 128);
            buf.clear();

            // Render block [0, 128). The events at sample 128 sit exactly on the block boundary.
            synth.renderNextBlock(buf, midi, 0, 128);

            expectEquals(voice->noteOnCount, 1, "Boundary NoteOn must be dispatched exactly once");
            expectEquals(voice->noteOffCount, 0, "No duplicate noteOn should force an early voice stop");
            expectEquals(voice->controllerCount, 1, "Boundary CC must be dispatched exactly once");
        }
    }
};
static BuiltinSynthesiserExecutionTest builtinSynthesiserExecutionTest;

// =============================================================================

// 合并自原 MasterGainTest / AllNotesOffTest。
class AudioEngineGainAndNotesOffTest : public juce::UnitTest {
public:
    AudioEngineGainAndNotesOffTest()
        : juce::UnitTest("AudioEngine: gain and all-notes-off", "DevPiano/Engine") {
    }
    void runTest() override {
        // —— 原 MasterGainTest 的用例 ——
        // 原 "gain 0 silences output" 与 "gain clamps negative to 0"
        // 断言相同（输出全零），合并为一条用例，保留两条断言路径。
        beginTest("gain 0 silences output; gain clamps negative to 0");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setMasterGain(0.0f);
            exhaustWarmup(engine, 512);
            auto buf = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
            engine.getNextAudioBlock(info);
            // Even if the synth produced audio, gain=0 zeros it.
            int nz = countNonZeroSamples(buf, info.startSample, info.numSamples);
            expectEquals(nz, 0);
        }
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setMasterGain(-0.5f);
            exhaustWarmup(engine, 512);
            auto buf = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
            engine.getNextAudioBlock(info);
            expectEquals(countNonZeroSamples(buf, info.startSample, info.numSamples), 0);
        }
        beginTest("gain clamps >1.0 to 1.0");
        {
            // 渲染同一个按住音符：gain=2.0 必须钳制到 1.0（setMasterGain 内部
            // jlimit 0..1），输出与 gain=1.0 逐样本一致——可证伪的行为断言。
            AudioEngine engineHigh;
            engineHigh.prepareToPlay(512, 44100.0);
            engineHigh.setMasterGain(2.0f);
            exhaustWarmup(engineHigh, 512);
            engineHigh.getKeyboardState().noteOn(1, 60, 0.8f);

            AudioEngine engineUnit;
            engineUnit.prepareToPlay(512, 44100.0);
            engineUnit.setMasterGain(1.0f);
            exhaustWarmup(engineUnit, 512);
            engineUnit.getKeyboardState().noteOn(1, 60, 0.8f);

            auto bufHigh = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo infoHigh(&bufHigh, 0, bufHigh.getNumSamples());
            engineHigh.getNextAudioBlock(infoHigh);
            auto bufUnit = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo infoUnit(&bufUnit, 0, bufUnit.getNumSamples());
            engineUnit.getNextAudioBlock(infoUnit);

            expect(countNonZeroSamples(bufHigh, infoHigh.startSample, infoHigh.numSamples) > 0,
                   "held note must render after warmup");

            bool identical = true;
            for (int ch = 0; ch < bufHigh.getNumChannels(); ++ch) {
                for (int i = 0; i < infoHigh.numSamples; ++i) {
                    if (!juce::approximatelyEqual(bufHigh.getReadPointer(ch, infoHigh.startSample)[i],
                                                  bufUnit.getReadPointer(ch, infoUnit.startSample)[i])) {
                        identical = false;
                    }
                }
            }
            expect(identical, "gain >1.0 must clamp to 1.0: output identical to gain=1.0");
        }
        // —— 原 AllNotesOffTest 的用例 ——
        beginTest("requestAllNotesOff silences held notes after release");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setMasterGain(1.0f);
            exhaustWarmup(engine, 512);
            engine.getKeyboardState().noteOn(1, 60, 0.8f);
            auto buf0 = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info0(&buf0, 0, buf0.getNumSamples());
            engine.getNextAudioBlock(info0);
            expect(countNonZeroSamples(buf0, info0.startSample, info0.numSamples) > 0,
                   "held note must render before all-notes-off");

            engine.requestAllNotesOff();
            // ADSR release 默认 0.30s → 44.1k/512 ≈ 26 块；渲染 40 块让释放尾音
            // 完全衰减，之后必须静音。
            for (int i = 0; i < 40; ++i) {
                auto buf = makeBlock(2, 512);
                const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
                engine.getNextAudioBlock(info);
            }
            auto bufEnd = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo infoEnd(&bufEnd, 0, bufEnd.getNumSamples());
            engine.getNextAudioBlock(infoEnd);
            expectEquals(countNonZeroSamples(bufEnd, infoEnd.startSample, infoEnd.numSamples), 0,
                         "all-notes-off must silence held notes once the release tail decays");
        }
        beginTest("subsequent blocks after all-notes-off are safe and silent");
        {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            exhaustWarmup(engine, 512);
            engine.requestAllNotesOff();
            int nonZeroTotal = 0;
            for (int i = 0; i < 5; ++i) {
                auto buf = makeBlock(2, 512);
                const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
                engine.getNextAudioBlock(info);
                nonZeroTotal += countNonZeroSamples(buf, info.startSample, info.numSamples);
            }
            expectEquals(nonZeroTotal, 0, "subsequent idle blocks after all-notes-off must remain completely silent");
        }
    }
};
static AudioEngineGainAndNotesOffTest audioEngineGainAndNotesOffTest;

// =============================================================================
// AUDIT TEST-008 / TEST-009：
//   - warmup 块在注入按住音符时仍静音（消除"本来无声"假通过）
//   - warmup 结束后合成器渲染出非零采样
//   - 块计数纯函数（warmup / playback-start pre-roll 时长 → 块数）
// =============================================================================

class AudioEngineWarmupAndCoverageTest final : public juce::UnitTest {
public:
    AudioEngineWarmupAndCoverageTest()
        : juce::UnitTest("AudioEngine: warmup", "DevPiano/Engine") {
    }

    void runTest() override {
        testWarmupSuppressesHeldNote();
        testAudioAfterWarmupWithHeldNote();
        testBlockCountFunctions();
    }

private:
    void testWarmupSuppressesHeldNote() {
        testCase("warmup blocks stay silent even with a pressed note", [&] {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setMasterGain(1.0f);
            engine.getKeyboardState().noteOn(1, 60, 0.8f); // 注入按住音

            const auto warmupBlocks = AudioEngine::calculateWarmupBlockCount(44100.0, 512);
            expect(warmupBlocks > 0, "warmup must span at least one block");
            for (int i = 0; i < warmupBlocks; ++i) {
                auto buf = makeBlock(2, 512);
                const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
                engine.getNextAudioBlock(info);
                expectEquals(countNonZeroSamples(buf, info.startSample, info.numSamples), 0,
                             "warmup blocks must stay silent even with input pending");
            }
        });
    }

    void testAudioAfterWarmupWithHeldNote() {
        testCase("held note renders audio after warmup", [&] {
            AudioEngine engine;
            engine.prepareToPlay(512, 44100.0);
            engine.setMasterGain(1.0f);

            // 精确消费 warmup 块。注：warmup 期间的 discardWarmupInputState()
            // 会 reset keyboardState 丢弃输入（设计行为），因此注入必须发生在
            // warmup 结束之后，否则事件被丢弃、断言块无声。
            const auto warmupBlocks = AudioEngine::calculateWarmupBlockCount(44100.0, 512);
            for (int i = 0; i < warmupBlocks; ++i) {
                auto buf = makeBlock(2, 512);
                const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
                engine.getNextAudioBlock(info);
            }

            engine.getKeyboardState().noteOn(1, 60, 0.8f);

            auto buf = makeBlock(2, 512);
            const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
            engine.getNextAudioBlock(info);
            expect(countNonZeroSamples(buf, info.startSample, info.numSamples) > 0,
                   "the synth must render the held note after warmup");
        });
    }

    void testBlockCountFunctions() {
        testCase("warmup block count maps duration to whole blocks", [&] {
            expectEquals(AudioEngine::calculateWarmupBlockCount(44100.0, 512), 3); // ceil(0.025 * 44100 / 512)
            expectEquals(AudioEngine::calculateWarmupBlockCount(48000.0, 256), 5); // ceil(0.025 * 48000 / 256)
            expectEquals(AudioEngine::calculateWarmupBlockCount(44100.0, 44100), 1);
        });

        testCase("pre-roll block count matches the same duration mapping", [&] {
            expectEquals(AudioEngine::calculatePlaybackStartPreRollBlockCount(44100.0, 512), 3);
            expectEquals(AudioEngine::calculatePlaybackStartPreRollBlockCount(48000.0, 256), 5);
        });

        testCase("invalid rates or block sizes fall back to one block", [&] {
            expectEquals(AudioEngine::calculateWarmupBlockCount(0.0, 512), 1);
            expectEquals(AudioEngine::calculateWarmupBlockCount(44100.0, 0), 1);
            expectEquals(AudioEngine::calculatePlaybackStartPreRollBlockCount(-1.0, -1), 1);
        });
    }
};

static AudioEngineWarmupAndCoverageTest audioEngineWarmupAndCoverageTest;
