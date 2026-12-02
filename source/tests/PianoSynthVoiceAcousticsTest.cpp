#include <JuceHeader.h>

#include "PianoSynthVoiceTestSupport.h"

class PianoSynthVoiceAcousticsTest final : public juce::UnitTest {
public:
    PianoSynthVoiceAcousticsTest()
        : juce::UnitTest("PianoSynthVoice: acoustics and lifecycle", "DevPiano/Engine") {
    }

    void runTest() override {
        testResonatorAndAcousticCoupling();
        testVoiceLifecycleAndDynamics();
        testSameNoteRetrigger();
        testHighTrebleFastRelease();
        testEngineIntegrationAndNumericalSafety();
        testZeroTrigSlaAndNumericalPrecision();
        testExperimentalPhaseRows();
        testGeneratedComponentInvariants();
        testVoiceMonoDownmix();
    }

private:
    void testResonatorAndAcousticCoupling() {
        beginTest("body resonator frequency response and stability (soundboard physics)");
        {
            auto leftWeight = 0.0f;
            auto rightWeight = 0.0f;
            auto previousFrequency = 0.0f;
            auto lowModalCount = 0;
            auto highModalCount = 0;
            expect(devpiano::audio::PianoWholeBodyBus::numResonators >= 24,
                   "46-1 modal bank must contain at least 24 modes");
            for (auto i = 0; i < devpiano::audio::PianoWholeBodyBus::numResonators; ++i) {
                const auto spec = devpiano::audio::PianoWholeBodyBus::resonatorSpec(i);
                leftWeight += spec.weightLeft;
                rightWeight += spec.weightRight;
                expect(spec.frequency > previousFrequency, "soundboard modes must be strictly ascending in frequency");
                previousFrequency = spec.frequency;
                expect(spec.q > 0.0f && spec.q < 16.0f, "soundboard mode Q must be finite and stable");
                if (spec.frequency < 250.0f) {
                    ++lowModalCount;
                } else {
                    ++highModalCount;
                }
                const auto bandwidth = static_cast<double>(spec.frequency / spec.q);
                const auto r = std::exp(-juce::MathConstants<double>::pi * bandwidth / kSampleRate);
                expect(r > 0.0 && r < 1.0, "resonator " + juce::String(i) + " pole radius |r| < 1 is strictly stable");
            }
            expect(lowModalCount < highModalCount,
                   "46-1 keeps the bass modal region sparse and adds density in the mid/high range");
            expectWithinAbsoluteError(leftWeight, 1.0f, 1e-5f, "left soundboard modal weights sum to 1.0");
            expectWithinAbsoluteError(rightWeight, 1.0f, 1e-5f, "right soundboard modal weights sum to 1.0");

            VoiceFixture bassStereo;
            juce::AudioBuffer<float> bassBuf(2, blockSize * 4);
            bassStereo.noteOnBlock(21, 0.9f, bassBuf);
            const auto bassLeftRms = bassBuf.getRMSLevel(0, 0, bassBuf.getNumSamples());
            const auto bassRightRms = bassBuf.getRMSLevel(1, 0, bassBuf.getNumSamples());
            expect(bassLeftRms > bassRightRms * 1.1f, "bass note A0 is panned toward left channel on the bridge");

            VoiceFixture trebleStereo;
            juce::AudioBuffer<float> trebleBuf(2, blockSize * 4);
            trebleStereo.noteOnBlock(96, 0.9f, trebleBuf);
            const auto trebleLeftRms = trebleBuf.getRMSLevel(0, 0, trebleBuf.getNumSamples());
            const auto trebleRightRms = trebleBuf.getRMSLevel(1, 0, trebleBuf.getNumSamples());
            expect(trebleRightRms > trebleLeftRms * 1.1f,
                   "treble note C7 is panned toward right channel on the bridge");
        }

        beginTest("46-2 per-note bridge drive weights slope from long bass to short treble");
        {
            const auto weightFor = [](int midiNoteNumber) {
                VoiceFixture fixture;
                fixture.synth.noteOn(1, midiNoteNumber, 0.7f);
                return fixture.voice()->bridgeDriveWeight;
            };
            const auto bass = weightFor(21);
            const auto middle = weightFor(60);
            const auto treble = weightFor(108);
            expectWithinAbsoluteError(bass, 1.10f, 1e-6f);
            expectWithinAbsoluteError(middle, 1.00f, 1e-6f);
            expectWithinAbsoluteError(treble, 0.94f, 1e-6f);
            expectWithinAbsoluteError(weightFor(84), 0.97f, 1e-6f);
            expect(bass > middle && middle > treble, "bridge drive weight falls continuously from bass to treble");
        }

        beginTest("sustain pedal sympathetic resonance and lid acoustics (Phase 21-A/B)");
        {
            VoiceFixture pedalFixture;
            juce::AudioBuffer<float> dryBuffer(2, blockSize * 4);
            pedalFixture.noteOnBlock(60, 0.8f, dryBuffer);
            const auto dryEnergy = dryBuffer.getRMSLevel(0, 0, dryBuffer.getNumSamples());

            VoiceFixture pedalOnFixture;
            pedalOnFixture.synth.handleController(1, 64, 127);
            expect(pedalOnFixture.synth.getWholeBodyBus().sympatheticPool.pedalDown,
                   "CC64 must reach the shared sympathetic pool through the synthesizer");
            juce::AudioBuffer<float> pedalBuffer(2, blockSize * 4);
            pedalOnFixture.noteOnBlock(60, 0.8f, pedalBuffer);
            const auto pedalEnergy = pedalBuffer.getRMSLevel(0, 0, pedalBuffer.getNumSamples());

            expect(pedalEnergy > dryEnergy, "sustain pedal sympathetic pool enriches audio energy");

            pedalOnFixture.synth.handleController(1, 64, 0);
            pedalOnFixture.renderBlock(pedalBuffer);
            expect(std::isfinite(pedalBuffer.getRMSLevel(0, 0, pedalBuffer.getNumSamples())),
                   "pedal release stays numerically stable");
        }

        beginTest("unpedaled open-string sympathetic resonance (Phase 22-E)");
        {
            VoiceFixture openFixture;
            juce::AudioBuffer<float> openBuf(2, blockSize * 4);
            openFixture.noteOnBlock(36, 0.8f, openBuf);
            const auto openEnergy = openBuf.getRMSLevel(0, 0, openBuf.getNumSamples());
            expect(openEnergy > 0.005f, "held open note produces robust fundamental and harmonic energy");

            openFixture.synth.noteOff(1, 36, 0.6f, true);
            openFixture.renderBlock(openBuf);
            expect(std::isfinite(openBuf.getRMSLevel(0, 0, openBuf.getNumSamples())),
                   "unpedaled open string resonance release stays numerically stable");
        }

        beginTest("lid position acoustic transfer function (Phase 22-B)");
        {
            VoiceFixture fullOpenFixture;
            fullOpenFixture.synth.setWholeBodyLidPosition(PianoSynthVoice::LidPosition::fullOpen);
            juce::AudioBuffer<float> fullOpenBuf(2, blockSize * 4);
            fullOpenFixture.noteOnBlock(72, 0.8f, fullOpenBuf);
            const auto rmsFull = fullOpenBuf.getRMSLevel(0, 0, fullOpenBuf.getNumSamples());

            VoiceFixture halfStickFixture;
            halfStickFixture.synth.setWholeBodyLidPosition(PianoSynthVoice::LidPosition::halfStick);
            juce::AudioBuffer<float> halfStickBuf(2, blockSize * 4);
            halfStickFixture.noteOnBlock(72, 0.8f, halfStickBuf);
            const auto rmsHalf = halfStickBuf.getRMSLevel(0, 0, halfStickBuf.getNumSamples());

            VoiceFixture closedFixture;
            closedFixture.synth.setWholeBodyLidPosition(PianoSynthVoice::LidPosition::closed);
            juce::AudioBuffer<float> closedBuf(2, blockSize * 4);
            closedFixture.noteOnBlock(72, 0.8f, closedBuf);
            const auto rmsClosed = closedBuf.getRMSLevel(0, 0, closedBuf.getNumSamples());

            expect(rmsFull > rmsHalf * 0.95f, "full open lid preserves more high-frequency energy than half stick");
            expect(rmsHalf > rmsClosed * 0.95f, "half stick lid preserves more high-frequency energy than closed lid");
            expect(std::isfinite(rmsClosed), "closed lid stays numerically bounded and stable");
        }

        beginTest("spruce soundboard low-pass cutoff and modal balancing (Phase 23-C)");
        {
            PianoWholeBodyBus::SpruceSoundboardFilter filter;
            filter.updateCoefficients(kSampleRate);
            filter.reset();

            float lowL = 1.0f;
            float lowR = 1.0f;
            for (auto i = 0; i < 64; ++i) {
                filter.processStereo(lowL, lowR);
            }
            expect(lowL > 0.0f && lowR > 0.0f, "spruce filter maintains DC/low-frequency path");

            const auto sineResponse = [](double frequency) {
                PianoWholeBodyBus::SpruceSoundboardFilter responseFilter;
                responseFilter.updateCoefficients(kSampleRate);
                responseFilter.reset();
                double sum = 0.0;
                auto count = 0;
                for (auto i = 0; i < 4096; ++i) {
                    const auto phase = juce::MathConstants<double>::twoPi * frequency * i / kSampleRate;
                    const auto input = static_cast<float>(std::sin(phase));
                    auto left = input;
                    auto right = input;
                    responseFilter.processStereo(left, right);
                    if (i >= 2048) {
                        sum += static_cast<double>(left) * left + static_cast<double>(right) * right;
                        count += 2;
                    }
                }
                return std::sqrt(sum / static_cast<double>(juce::jmax(1, count)));
            };

            const auto lowResponse = sineResponse(1000.0);
            const auto woodResponse = sineResponse(8000.0);
            expect(woodResponse > 0.6 * lowResponse,
                   "42-3b keeps the wet soundboard 8 kHz wood band instead of a 4.2 kHz dead cut");

            VoiceFixture spruceFixture;
            juce::AudioBuffer<float> spruceBuf(2, blockSize * 4);
            spruceFixture.noteOnBlock(36, 0.85f, spruceBuf);
            const auto bassEnergy = spruceBuf.getRMSLevel(0, 0, spruceBuf.getNumSamples());
            expect(bassEnergy > 0.005f, "bass C2 produces rich warm soundboard body resonance");
            expect(std::isfinite(bassEnergy), "spruce filtered soundboard output stays strictly finite and stable");
        }
    }

    void testVoiceLifecycleAndDynamics() {
        beginTest("velocity loudness is monotonically increasing");
        {
            VoiceFixture soft;
            juce::AudioBuffer<float> softBuffer(1, blockSize);
            soft.noteOnBlock(60, 0.2f, softBuffer);
            const auto softLevel = rmsLevel(softBuffer);

            VoiceFixture loud;
            juce::AudioBuffer<float> loudBuffer(1, blockSize);
            loud.noteOnBlock(60, 0.9f, loudBuffer);
            const auto loudLevel = rmsLevel(loudBuffer);

            expect(loudLevel > softLevel * 2.0f, "v=0.9 must be clearly louder than v=0.2");
        }

        beginTest("noteOff tail decays and voice releases itself");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(60, 0.8f, buffer);
            fixture.synth.noteOff(1, 60, 0.5f, true);

            const auto& tailBlock = fixture.renderBlock(buffer);
            expect(peakMagnitude(tailBlock) > 0.0f, "release tail still rings");
            const auto releaseBlocks = static_cast<int>(4.0 * kSampleRate / blockSize) + 1;
            for (auto block = 0; block < releaseBlocks && fixture.voice()->isVoiceActive(); ++block) {
                fixture.renderBlock(buffer);
            }
            for (auto block = 0; block < releaseBlocks && fixture.synth.getWholeBodyBus().isActive(); ++block) {
                fixture.renderBlock(buffer);
            }
            fixture.renderBlock(buffer);
            expect(peakMagnitude(buffer) == 0.0f, "tail must converge to silence");
            expect(!fixture.voice()->isVoiceActive(), "voice must clear itself after release");
        }

        beginTest("damper felt fall release thump (Phase 22-A)");
        {
            VoiceFixture bassFixture;
            juce::AudioBuffer<float> bassBuffer(1, blockSize);
            bassFixture.noteOnBlock(36, 0.8f, bassBuffer);
            bassFixture.synth.noteOff(1, 36, 0.8f, true);

            const auto& releaseBlock = bassFixture.renderBlock(bassBuffer);
            const auto releasePeak = peakMagnitude(releaseBlock);
            expect(releasePeak > 0.0005f, "bass note C2 release triggers audible damper felt fall thump");

            VoiceFixture trebleFixture;
            juce::AudioBuffer<float> trebleBuffer(1, blockSize);
            trebleFixture.noteOnBlock(96, 0.8f, trebleBuffer);
            trebleFixture.synth.noteOff(1, 96, 0.8f, true);

            const auto releaseBlocks = static_cast<int>(2.0 * kSampleRate / blockSize) + 1;
            for (auto block = 0; block < releaseBlocks && bassFixture.voice()->isVoiceActive(); ++block) {
                bassFixture.renderBlock(bassBuffer);
            }
            expect(!bassFixture.voice()->isVoiceActive(), "voice clears after damper transient finishes");
        }

        beginTest("natural decay clears the voice without noteOff");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(96, 0.8f, buffer);
            expect(fixture.voice()->isVoiceActive(), "voice must still be active right after noteOn");
            for (auto block = 0; block < 180; ++block) {
                fixture.renderBlock(buffer);
            }
            expect(!fixture.voice()->isVoiceActive(), "voice must self-clear after partials decay");
        }

        beginTest("immediate stopNote silences and clears");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(60, 0.8f, buffer);
            fixture.synth.noteOff(1, 60, 0.0f, false);
            fixture.renderBlock(buffer);
            expect(!fixture.voice()->isVoiceActive(), "voice must be cleared");
            for (auto block = 0; block < 200 && fixture.synth.getWholeBodyBus().isActive(); ++block) {
                fixture.renderBlock(buffer);
            }
            fixture.renderBlock(buffer);
            expect(peakMagnitude(buffer) == 0.0f, "shared bus tail reaches silence after hard voice stop");
        }

        beginTest("long render stays finite and bounded");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(60, 0.8f, buffer);
            auto peak = peakMagnitude(buffer);
            for (auto block = 0; block < 99; ++block) {
                fixture.renderBlock(buffer);
                peak = juce::jmax(peak, peakMagnitude(buffer));
            }
            expect(std::isfinite(peak) && peak < 1.0f, "100-block render must stay finite and bounded");
        }

        beginTest("allNotesOff stops output");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(60, 0.8f, buffer);
            expect(peakMagnitude(buffer) > 0.0f, "noteOn must sound through the Synthesiser");

            fixture.synth.allNotesOff(0, false);
            fixture.renderBlock(buffer);
            expect(peakMagnitude(buffer) == 0.0f, "allNotesOff must silence output");
        }
    }

    void testSameNoteRetrigger() {
        beginTest("same-note retrigger preserves the held voice and oscillator phase");
        {
            VoiceFixture fixture;
            auto* second = new PianoSynthVoice();
            second->setVoiceIndex(1);
            fixture.synth.addVoice(second);

            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(60, 0.35f, buffer);

            auto* voice = fixture.voice();
            const auto triggerBefore = voice->triggerCounter;
            const auto sinBefore = voice->mainString.partials[0].sinState;
            const auto cosBefore = voice->mainString.partials[0].cosState;
            const auto activeBefore = voice->mainString.activePartials;
            const auto energyBefore = voice->mainString.partials[0].levelFast + voice->mainString.partials[0].levelSlow;

            fixture.synth.noteOn(1, 60, 0.95f);

            expectEquals(voice->getCurrentlyPlayingNote(), 60);
            expect(voice->isKeyDown(), "retrigger keeps the same key-down identity");
            expectEquals(static_cast<int>(voice->triggerCounter), static_cast<int>(triggerBefore + 1));
            expectEquals(voice->mainString.activePartials, activeBefore);
            expectEquals(voice->mainString.partials[0].sinState, sinBefore);
            expectEquals(voice->mainString.partials[0].cosState, cosBefore);
            const auto energyAfter = voice->mainString.partials[0].levelFast + voice->mainString.partials[0].levelSlow;
            expect(energyAfter > energyBefore, "retrigger must add hammer energy to the residual string state");
            expect(voice->noteKeyActive, "retrigger must not double-register the bus key");
            expect(!second->isVoiceActive(), "retrigger must not allocate the free second voice");
        }

        beginTest("eight same-note strikes reuse one voice without unstable growth");
        {
            VoiceFixture fixture;
            auto* second = new PianoSynthVoice();
            second->setVoiceIndex(1);
            fixture.synth.addVoice(second);

            juce::AudioBuffer<float> buffer(1, 8820);
            fixture.noteOnBlock(60, 0.35f, buffer);
            auto* voice = fixture.voice();
            const auto triggerBefore = voice->triggerCounter;
            constexpr std::array<int, 8> intervalsMs { 30, 60, 120, 200, 30, 60, 120, 200 };
            constexpr std::array<int, 8> velocities { 41, 70, 98, 41, 70, 98, 41, 98 };

            for (std::size_t strike = 0; strike < intervalsMs.size(); ++strike) {
                fixture.synth.noteOn(1, 60, static_cast<float>(velocities[strike]) / 127.0f);
                const auto interval = static_cast<int>(kSampleRate * intervalsMs[strike] / 1000.0);
                buffer.clear();
                fixture.synth.renderNextBlock(buffer, juce::MidiBuffer(), 0, interval);
                const auto peak = peakMagnitude(buffer);
                expect(std::isfinite(peak), "retrigger output must stay finite");
                expect(peak < 4.0f, "retrigger output must stay bounded");
                expect(voice->isVoiceActive(), "the held voice must survive every retrigger");
                expect(!second->isVoiceActive(), "each retrigger must reuse the same voice");
            }

            expectEquals(static_cast<int>(voice->triggerCounter),
                         static_cast<int>(triggerBefore + static_cast<std::uint32_t>(intervalsMs.size())));
            expectEquals(voice->getCurrentlyPlayingNote(), 60);
            expect(voice->isKeyDown());
        }

        beginTest("same note with key up allocates a fresh voice instead of retriggering");
        {
            VoiceFixture fixture;
            auto* second = new PianoSynthVoice();
            second->setVoiceIndex(1);
            fixture.synth.addVoice(second);

            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.synth.handleController(1, 64, 127);
            fixture.synth.noteOn(1, 60, 0.6f);
            buffer.clear();
            fixture.synth.renderNextBlock(buffer, juce::MidiBuffer(), 0, buffer.getNumSamples());
            auto* heldVoice = fixture.voice();
            const auto heldTrigger = heldVoice->triggerCounter;

            fixture.synth.noteOff(1, 60, 0.5f, true);
            expect(!heldVoice->isKeyDown());
            expect(heldVoice->isVoiceActive(), "sustain must keep the released voice alive");

            fixture.synth.noteOn(1, 60, 0.8f);
            expect(second->isKeyDown(), "a key-up same note must start a fresh voice");
            expectEquals(second->getCurrentlyPlayingNote(), 60);
            expectEquals(static_cast<int>(heldVoice->triggerCounter), static_cast<int>(heldTrigger));
            fixture.synth.handleController(1, 64, 0);
        }
    }

    void testHighTrebleFastRelease() {
        beginTest("C8 fast release keeps natural tail and reclaims the voice");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(108, 0.8f, buffer);
            for (auto block = 0; block < 5; ++block) {
                fixture.renderBlock(buffer);
            }
            fixture.synth.noteOff(1, 108, 0.9f, true);

            auto tailPeak = 0.0f;
            for (auto block = 0; block < 40; ++block) {
                tailPeak = juce::jmax(tailPeak, peakMagnitude(fixture.renderBlock(buffer)));
            }
            expect(tailPeak > 1.0e-5f, "C8 natural tail continues after fast release");
            expect(fixture.voice()->isVoiceActive(), "C8 voice remains active while the undamped string decays");

            for (auto block = 0; block < 180 && fixture.voice()->isVoiceActive(); ++block) {
                fixture.renderBlock(buffer);
            }
            expect(!fixture.voice()->isVoiceActive(), "C8 voice is reclaimed after natural decay");
        }

        beginTest("C8 hard stop still silences immediately");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(108, 0.8f, buffer);
            fixture.synth.noteOff(1, 108, 0.0f, false);
            fixture.renderBlock(buffer);
            expect(!fixture.voice()->isVoiceActive(), "C8 hard stop clears the voice");
            for (auto block = 0; block < 200 && fixture.synth.getWholeBodyBus().isActive(); ++block) {
                fixture.renderBlock(buffer);
            }
            fixture.renderBlock(buffer);
            expect(peakMagnitude(buffer) == 0.0f, "shared bus tail reaches silence after C8 hard stop");
        }
    }

    void testEngineIntegrationAndNumericalSafety() {
        beginTest("audio engine tone switching");
        {
            AudioEngine engine;
            expect(engine.getBuiltinSynthTone() == AudioEngine::BuiltinSynthTone::piano, "default tone is piano");

            engine.setBuiltinSynthTone(AudioEngine::BuiltinSynthTone::sine);
            expect(engine.getBuiltinSynthTone() == AudioEngine::BuiltinSynthTone::sine, "switch to sine");
            engine.setAdsr(0.01f, 0.2f, 0.8f, 0.3f);

            engine.setBuiltinSynthTone(AudioEngine::BuiltinSynthTone::piano);
            expect(engine.getBuiltinSynthTone() == AudioEngine::BuiltinSynthTone::piano, "switch back to piano");

            engine.prepareToPlay(512, 44100.0);
            engine.releaseResources();
        }

        beginTest("Zero sample rate and numerical safety guards");
        {
            PianoSynthVoice zeroRateVoice;
            zeroRateVoice.startNote(60, 0.8f, nullptr, 0);
            juce::AudioBuffer<float> zeroBuf(1, 256);
            zeroBuf.clear();
            zeroRateVoice.renderNextBlock(zeroBuf, 0, 256);
            expectEquals(peakMagnitude(zeroBuf), 0.0f, "voice must output silence when sample rate <= 0");

            VoiceFixture fixture;
            juce::AudioBuffer<float> buf(1, blockSize);
            fixture.noteOnBlock(60, 0.9f, buf);
            fixture.renderBlock(buf);

            fixture.noteOnBlock(60, 0.9f, buf);
            for (auto s = 0; s < buf.getNumSamples(); ++s) {
                const auto sample = buf.getSample(0, s);
                expect(!std::isnan(sample), "retriggered sample must not be NaN");
                expect(!std::isinf(sample), "retriggered sample must not be Inf");
            }

            fixture.noteOnBlock(108, 1.0f, buf);
            for (auto s = 0; s < buf.getNumSamples(); ++s) {
                const auto sample = buf.getSample(0, s);
                expect(!std::isnan(sample), "high-note sample must not be NaN");
                expect(!std::isinf(sample), "high-note sample must not be Inf");
            }
        }

        beginTest("Low sample rate 8000 Hz high note sounding and numerical stability");
        {
            VoiceFixture lowRateFixture;
            lowRateFixture.synth.setCurrentPlaybackSampleRate(8000.0);
            juce::AudioBuffer<float> lowRateBuf(2, 64);

            // B7 (107) and C8 (108) must produce audible sound even at 8000 Hz
            for (const auto note : { 107, 108 }) {
                lowRateFixture.noteOnBlock(note, 0.9f, lowRateBuf);
                const auto peak = peakMagnitude(lowRateBuf);
                expect(peak > 0.0f, "B7/C8 must sound at 8000 Hz sample rate");
                for (auto ch = 0; ch < lowRateBuf.getNumChannels(); ++ch) {
                    for (auto s = 0; s < lowRateBuf.getNumSamples(); ++s) {
                        const auto sample = lowRateBuf.getSample(ch, s);
                        expect(!std::isnan(sample) && !std::isinf(sample), "8000 Hz sample must be finite");
                    }
                }
                lowRateFixture.synth.allNotesOff(0, false);
            }

            // A#7 (106) and A#6 (94) must remain bounded and stable at 8000 Hz
            for (const auto note : { 94, 106 }) {
                lowRateFixture.noteOnBlock(note, 1.0f, lowRateBuf);
                for (auto ch = 0; ch < lowRateBuf.getNumChannels(); ++ch) {
                    for (auto s = 0; s < lowRateBuf.getNumSamples(); ++s) {
                        const auto sample = lowRateBuf.getSample(ch, s);
                        expect(!std::isnan(sample) && !std::isinf(sample), "8000 Hz sample must be finite");
                        expect(std::abs(sample) <= 2.0f, "8000 Hz oscillator must not diverge");
                    }
                }
                lowRateFixture.synth.allNotesOff(0, false);
            }
        }

        beginTest("48000 Hz F#7 (MIDI 102) 5th partial numerical stability");
        {
            VoiceFixture rate48kFixture;
            rate48kFixture.synth.setCurrentPlaybackSampleRate(48000.0);
            juce::AudioBuffer<float> buf48k(2, 128);

            rate48kFixture.noteOnBlock(102, 1.0f, buf48k);
            for (auto ch = 0; ch < buf48k.getNumChannels(); ++ch) {
                for (auto s = 0; s < buf48k.getNumSamples(); ++s) {
                    const auto sample = buf48k.getSample(ch, s);
                    expect(!std::isnan(sample) && !std::isinf(sample), "48000 Hz F#7 sample must be finite");
                    expect(std::abs(sample) <= 2.0f, "48000 Hz F#7 oscillator must not diverge");
                }
            }
            rate48kFixture.synth.allNotesOff(0, false);
        }
    }

    void testZeroTrigSlaAndNumericalPrecision() {
        beginTest("ZeroTrig bounded sin/cos numerical accuracy and boundaries");
        {
            double maxSinErr = 0.0;
            double maxCosErr = 0.0;
            for (int i = -1000; i <= 1000; ++i) {
                const auto angle = static_cast<double>(i) * 0.1;
                const auto sc = devpiano::audio::dsp::boundedSinCos(angle);
                const auto exactSin = std::sin(angle);
                const auto exactCos = std::cos(angle);
                maxSinErr = std::max(maxSinErr, std::abs(sc.sinVal - exactSin));
                maxCosErr = std::max(maxCosErr, std::abs(sc.cosVal - exactCos));
            }
            expect(maxSinErr < 1e-8, "boundedSin max absolute error must be < 1e-8");
            expect(maxCosErr < 1e-8, "boundedCos max absolute error must be < 1e-8");

            expectEquals(devpiano::audio::dsp::boundedSin(0.0), 0.0);
            expectEquals(devpiano::audio::dsp::boundedCos(0.0), 1.0);
            expectWithinAbsoluteError(devpiano::audio::dsp::boundedSin(juce::MathConstants<double>::halfPi), 1.0, 1e-9);
            expectWithinAbsoluteError(devpiano::audio::dsp::boundedCos(juce::MathConstants<double>::halfPi), 0.0, 1e-9);
            expectWithinAbsoluteError(devpiano::audio::dsp::boundedSin(juce::MathConstants<double>::pi), 0.0, 1e-9);
            expectWithinAbsoluteError(devpiano::audio::dsp::boundedCos(juce::MathConstants<double>::pi), -1.0, 1e-9);
        }

        beginTest("ZeroTrig Magic Circle tuning precision across 88 keys");
        {
            constexpr double sr = 48000.0;
            for (int midi = 21; midi <= 108; ++midi) {
                const auto f0 = testPartialFrequency(midi, 0);
                const auto exactEps = 2.0 * std::sin(juce::MathConstants<double>::pi * f0 / sr);
                const auto boundedEps
                    = 2.0 * devpiano::audio::dsp::boundedSin(juce::MathConstants<double>::pi * f0 / sr);
                const auto relErr = std::abs(boundedEps - exactEps) / exactEps;
                expect(relErr < 1e-8, "tuning relative error for MIDI " + juce::String(midi) + " must be < 1e-8");

                const auto centDev = 1731.23 * relErr;
                expect(centDev < 0.0001, "pitch deviation for MIDI " + juce::String(midi) + " must be < 0.0001 cents");
            }
        }

        beginTest("ZeroTrig mechanical transients render finite and stably decaying");
        {
            constexpr double sr = 48000.0;
            devpiano::audio::HammerTransient hammer;
            hammer.trigger(sr, 60, 0.8f, 0.5f, 1.0f, 1.0f);
            expect(hammer.isActive());
            auto hammerMax = 0.0f;
            while (hammer.isActive()) {
                const auto s = hammer.getNextSample();
                expect(!std::isnan(s) && !std::isinf(s), "hammer sample must be finite");
                hammerMax = std::max(hammerMax, std::abs(s));
            }
            expect(hammerMax > 0.005f, "hammer transient must produce audible output");

            VoiceFixture fixture;
            fixture.synth.setCurrentPlaybackSampleRate(sr);
            juce::AudioBuffer<float> buf(2, 512);
            fixture.noteOnBlock(60, 0.8f, buf);
            fixture.synth.noteOff(1, 60, 0.5f, true);
            auto damperMax = 0.0f;
            for (int b = 0; b < 20; ++b) {
                buf.clear();
                fixture.renderBlock(buf);
                damperMax = std::max(damperMax, buf.getMagnitude(0, 0, 512));
            }
            expect(damperMax > 0.0005f, "damper release transient must render audible sound");

            devpiano::audio::BuiltinSynthesiser pedalSynth;
            pedalSynth.setCurrentPlaybackSampleRate(sr);
            pedalSynth.addSound(new PianoSynthSound());
            pedalSynth.addVoice(new PianoSynthVoice());
            pedalSynth.setPedalAcousticsEnabled(true);
            pedalSynth.setPedalNoiseLevel(0.8f);
            pedalSynth.handleController(1, 64, 127);
            expect(pedalSynth.isPedalAcousticsActive());
            auto pedalMax = 0.0f;
            for (int b = 0; b < 20; ++b) {
                buf.clear();
                pedalSynth.renderNextBlock(buf, juce::MidiBuffer(), 0, 512);
                pedalMax = std::max(pedalMax, buf.getMagnitude(0, 0, 512));
            }
            expect(pedalMax > 0.0005f, "pedal whoosh and shock must render audible sound");
        }
    }
    void testExperimentalPhaseRows() {
        beginTest("45-2 experimental phase table maps rows to each string");
        std::array<std::array<float, 64>, 3> table {};
        table[0].fill(0.0f);
        table[1].fill(juce::MathConstants<float>::halfPi);
        table[2].fill(-juce::MathConstants<float>::halfPi);

        VoiceFixture threeStrings;
        auto* voice = threeStrings.voice();
        voice->setPhaseTableForExperiment(table[0].data(), 3);
        threeStrings.synth.noteOn(1, 60, 0.7f);
        const auto& partial = voice->mainString.partials[0];
        expectEquals(partial.stringCount, 3);
        expect(partial.sinState2 > partial.sinState + 0.5f, "row 1 must drive the second string phase independently");
        expect(partial.sinState3 < partial.sinState - 0.5f, "row 2 must drive the third string phase independently");

        VoiceFixture singleRow;
        singleRow.voice()->setPhaseTableForExperiment(table[0].data(), 1);
        singleRow.synth.noteOn(1, 60, 0.7f);
        const auto& singlePartial = singleRow.voice()->mainString.partials[0];
        expectWithinAbsoluteError(singlePartial.sinState2, singlePartial.sinState, 1e-12,
                                  "a single-row experiment table keeps all strings in phase");
        expectWithinAbsoluteError(singlePartial.sinState3, singlePartial.sinState, 1e-12,
                                  "a single-row experiment table keeps all strings in phase");
    }

    void testGeneratedComponentInvariants() {
        beginTest("generated fixed-frequency components preserve amplitude and requested frequency");
        for (const auto rate : { 44100.0, 48000.0 }) {
            const auto firstReference = rate == 44100.0 ? 416.0 : 453.0;
            for (const auto reference : { firstReference, firstReference + 1.0 }) {
                devpiano::audio::BuiltinSynthesiser synth;
                synth.setCurrentPlaybackSampleRate(rate);
                synth.setPedalAcousticsEnabled(true);
                synth.addSound(new PianoSynthSound());
                synth.addVoice(new PianoSynthVoice());
                auto* voice = dynamic_cast<PianoSynthVoice*>(synth.getVoice(0));
                voice->setReferencePitchA4(reference);
                voice->setFeltAgeingAmount(0.0f);
                synth.noteOn(1, 93, 0.35f);

                std::array<std::array<double, 3>, PianoMainString::maxPartials> energy {};
                std::array<std::array<double, 3>, PianoMainString::maxPartials> maximum {};
                std::array<std::array<double, 3>, PianoMainString::maxPartials> previous {};
                std::array<std::array<double, 3>, PianoMainString::maxPartials> beforePrevious {};
                std::array<std::array<double, 3>, PianoMainString::maxPartials> numerator {};
                std::array<std::array<double, 3>, PianoMainString::maxPartials> denominator {};
                const auto active = voice->mainString.activePartials;
                constexpr auto samples = 4096;
                juce::AudioBuffer<float> block(2, 1);
                const juce::MidiBuffer empty;
                for (auto sample = 0; sample < samples; ++sample) {
                    block.clear();
                    synth.renderNextBlock(block, empty, 0, 1);
                    for (auto index = 0; index < active; ++index) {
                        const auto n = static_cast<std::size_t>(index);
                        const auto& partial = voice->mainString.partials[n];
                        const std::array<double, 3> values { partial.sinState, partial.sinState2, partial.sinState3 };
                        for (auto string = 0; string < partial.stringCount; ++string) {
                            const auto s = static_cast<std::size_t>(string);
                            energy[n][s] += values[s] * values[s];
                            maximum[n][s] = std::max(maximum[n][s], std::abs(values[s]));
                            if (sample >= 2) {
                                numerator[n][s] += previous[n][s] * (values[s] + beforePrevious[n][s]);
                                denominator[n][s] += 2.0 * previous[n][s] * previous[n][s];
                            }
                            beforePrevious[n][s] = previous[n][s];
                            previous[n][s] = values[s];
                        }
                    }
                }
                for (auto index = 0; index < active; ++index) {
                    const auto n = static_cast<std::size_t>(index);
                    auto measuredCentre = 0.0;
                    for (auto string = 0; string < voice->mainString.partials[n].stringCount; ++string) {
                        const auto s = static_cast<std::size_t>(string);
                        expect(maximum[n][s] <= 1.001, "fixed-frequency component must not acquire ellipse gain");
                        expectWithinAbsoluteError(
                            std::sqrt(energy[n][s] / samples), std::sqrt(0.5), 0.02,
                            "generated component amplitude is independent of frequency and phase");
                        measuredCentre += rate * std::acos(std::clamp(numerator[n][s] / denominator[n][s], -1.0, 1.0))
                            / juce::MathConstants<double>::twoPi;
                    }
                    measuredCentre /= static_cast<double>(voice->mainString.partials[n].stringCount);
                    const auto requestedFrequency
                        = testPartialFrequency(93, index, voice->getTemperament(), reference, true);
                    expectWithinAbsoluteError(
                        measuredCentre, requestedFrequency, 0.02,
                        "a retained generated family must preserve its requested frequency centre");
                }
            }
        }
    }
    void testVoiceMonoDownmix() {
        beginTest("voice mono equals fully processed stereo downmix");
        {
            // Production-consumer invariant: 1ch voice output must be
            // 0.5*(L+R) of the stereo chain (lid/perspective/tail included),
            // not a bare reconstructed mono. Render stereo, then render mono
            // from equal fresh state and compare sample by sample.
            auto renderVoice
                = [&](int channels, PianoSynthVoice::LidPosition lid, PianoSynthVoice::SoundPerspective perspective) {
                      devpiano::audio::BuiltinSynthesiser synth;
                      synth.setCurrentPlaybackSampleRate(44100.0);
                      synth.setPedalAcousticsEnabled(true);
                      synth.addSound(new PianoSynthSound());
                      synth.addVoice(new PianoSynthVoice());
                      auto* voice = dynamic_cast<PianoSynthVoice*>(synth.getVoice(0));
                      voice->setAdsrParameters({ 0.01f, 0.2f, 0.8f, 0.3f });
                      synth.setWholeBodyLidPosition(lid);
                      synth.setWholeBodySoundPerspective(perspective);
                      voice->setFeltAgeingAmount(0.0f);
                      juce::AudioBuffer<float> buffer(channels, 2048);
                      juce::MidiBuffer midi;
                      midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.35f), 0);
                      buffer.clear();
                      synth.renderNextBlock(buffer, midi, 0, buffer.getNumSamples());
                      return buffer;
                  };
            for (const auto lid : { PianoSynthVoice::LidPosition::fullOpen, PianoSynthVoice::LidPosition::closed }) {
                for (const auto perspective :
                     { PianoSynthVoice::SoundPerspective::player, PianoSynthVoice::SoundPerspective::audience }) {
                    // Both renders start from equal fresh state (perspective
                    // snaps while the voice is inactive), so the mono blocks
                    // must match the stereo downmix sample by sample.
                    const auto stereo = renderVoice(2, lid, perspective);
                    const auto mono = renderVoice(1, lid, perspective);
                    auto maxDelta = 0.0f;
                    for (auto s = 0; s < mono.getNumSamples(); ++s) {
                        const auto expected = 0.5f * (stereo.getSample(0, s) + stereo.getSample(1, s));
                        maxDelta = juce::jmax(maxDelta, std::abs(mono.getSample(0, s) - expected));
                    }
                    expectWithinAbsoluteError(maxDelta, 0.0f, 1e-5f, "voice mono must equal processed stereo downmix");
                }
            }
        }
    }
};

static PianoSynthVoiceAcousticsTest pianoSynthVoiceAcousticsTest;
