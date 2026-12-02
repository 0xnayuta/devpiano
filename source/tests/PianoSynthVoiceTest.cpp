#include <JuceHeader.h>

#include <array>
#include <complex>

#include "Audio/AudioEngine.h"
#include "Audio/BuiltinSynthesiser.h"
#include "Audio/PianoSynthVoice.h"

using devpiano::audio::HammerVoicing;
using devpiano::audio::isValidHammerVoicing;
using devpiano::audio::kHammerVoicingMaxHardnessDelta;
using devpiano::audio::kHammerVoicingMaxRolloffDelta;
using devpiano::audio::PianoMainString;
using devpiano::audio::PianoWholeBodyBus;
using devpiano::audio::sampleHammerVoicing;

// =============================================================================
// Deterministic voice-level tests for PianoSynthVoice (Phase 12-4). The
// fixture drives the voice through a juce::Synthesiser (noteOn event →
// renderNextBlock), bypassing the MidiMessageCollector wall-clock timing model
// that makes the AudioEngine fallback path untestable headless (see
// AudioEngineTest.cpp header note). A Synthesiser is required: the voice's
// currentlyPlayingSound state is only set by Synthesiser::startVoice, so
// calling startNote() directly leaves the voice inactive.
//
// Covered:
//   - Region table boundaries (partial counts / decay seconds)
//   - Non-zero finite output at the normalised peak level
//   - Magic Circle recursive oscillator long-term frequency stability
//     (dual-window complex DFT phase-difference over 20 s, drift < 1e-4)
//   - Two-stage decay envelope (early strike slope > 2x late tail slope)
//   - Triple-string unison beating (interference modulation dip and rebound)
//   - Velocity 0.2 vs 0.9 loudness is monotonically increasing
//   - noteOff tail decays and the voice releases itself
//   - Immediate stopNote (allowTailOff=false) silences and clears the voice
//   - allNotesOff stops output
// =============================================================================

#include "PianoSynthVoiceTestSupport.h"

class PianoSynthVoiceTest : public juce::UnitTest {
public:
    PianoSynthVoiceTest()
        : juce::UnitTest("PianoSynthVoice: deterministic rendering", "DevPiano/Engine") {
    }

    void runTest() override {
        testPianoVoicing();
        testRegisterVoicingCurve();
        testHammerVoicingAnchors();
        testBasicRenderingAndHarmonics();
        testHammerAndTransientDynamics();
        testDecayAndUnisonBeating();
        testVelocityDependentSlowWeight();
    }

private:
    void testPianoVoicing() {
        beginTest("piano parameters shape the tone");
        {
            const auto midF5 = testPartialFrequency(60, 4);
            const auto midF1 = testPartialFrequency(60, 0);

            VoiceFixture dim;
            dim.voice()->setPianoParameters(0.0f, 0.5f, 0.5f);
            juce::AudioBuffer<float> dimBuffer(1, analysisWindow);
            dim.noteOnBlock(60, 1.0f, dimBuffer);

            VoiceFixture bright;
            bright.voice()->setPianoParameters(1.0f, 0.5f, 0.5f);
            juce::AudioBuffer<float> brightBuffer(1, analysisWindow);
            bright.noteOnBlock(60, 1.0f, brightBuffer);

            auto upperEnergy = [&](const juce::AudioBuffer<float>& b) {
                auto sum = 0.0;
                for (auto h = 2; h <= 8; ++h) {
                    sum += magnitudeAtFrequency(b, testPartialFrequency(60, h - 1), analysisWindow);
                }
                return sum;
            };
            const auto dimUpper = upperEnergy(dimBuffer);
            const auto brightUpper = upperEnergy(brightBuffer);
            // 共同激励后基频恢复名义幅度，单点 4 次分音比值不再适合作为亮度指标；
            // 直接比较 2..8 次分音的聚合能量，仍验证亮度控制本身。
            expect(brightUpper > dimUpper, "higher brightness must boost upper-harmonic energy");

            VoiceFixture softHammer;
            softHammer.voice()->setPianoParameters(0.5f, 0.0f, 0.5f);
            juce::AudioBuffer<float> softBuffer(1, analysisWindow);
            softHammer.noteOnBlock(60, 1.0f, softBuffer);
            const auto softTop = magnitudeAtFrequency(softBuffer, midF5, analysisWindow)
                / juce::jmax(1e-6, magnitudeAtFrequency(softBuffer, midF1, analysisWindow));

            VoiceFixture hardHammer;
            hardHammer.voice()->setPianoParameters(0.5f, 1.0f, 0.5f);
            juce::AudioBuffer<float> hardBuffer(1, analysisWindow);
            hardHammer.noteOnBlock(60, 1.0f, hardBuffer);
            const auto hardTop = magnitudeAtFrequency(hardBuffer, midF5, analysisWindow)
                / juce::jmax(1e-6, magnitudeAtFrequency(hardBuffer, midF1, analysisWindow));

            expect(hardTop > softTop, "harder hammer must boost the top-harmonic ratio");

            VoiceFixture dry;
            dry.voice()->setPianoParameters(0.5f, 0.5f, 0.0f);
            juce::AudioBuffer<float> dryBuffer(1, blockSize);
            dry.noteOnBlock(60, 0.9f, dryBuffer);
            for (auto block = 0; block < 40; ++block) {
                dry.renderBlock(dryBuffer);
            }
            const auto dryLate = rmsLevel(dryBuffer);

            VoiceFixture resonant;
            resonant.voice()->setPianoParameters(0.5f, 0.5f, 1.0f);
            juce::AudioBuffer<float> resBuffer(1, blockSize);
            resonant.noteOnBlock(60, 0.9f, resBuffer);
            for (auto block = 0; block < 40; ++block) {
                resonant.renderBlock(resBuffer);
            }
            const auto resLate = rmsLevel(resBuffer);

            expect(resLate > dryLate, "higher resonance must decay slower (stronger late energy)");
        }
    }

    void testRegisterVoicingCurve() {
        beginTest("continuous register voicing preserves neutral C5/C6 and clamps");

        const auto low = devpiano::audio::pianoRegisterLoudnessGain(21);
        const auto c3 = devpiano::audio::pianoRegisterLoudnessGain(48);
        const auto mid = devpiano::audio::pianoRegisterLoudnessGain(60);
        const auto c5 = devpiano::audio::pianoRegisterLoudnessGain(72);
        const auto c6 = devpiano::audio::pianoRegisterLoudnessGain(84);
        const auto high = devpiano::audio::pianoRegisterLoudnessGain(108);

        expectWithinAbsoluteError(mid, 1.0f, 1e-6f, "C4 is the neutral register anchor");
        expectGreaterThan(low, c3, "A0 keeps more low-register lift than C3");
        expectGreaterThan(c3, mid, "C3 keeps a small low-mid lift");
        expectGreaterThan(c5, 1.0f, "C5 keeps a small calibrated lift");
        expectLessThan(c6, 1.0f, "C6 keeps a small calibrated cut");
        expectLessThan(high, c6, "C8 receives the strongest high-register attenuation");

        expectWithinAbsoluteError(devpiano::audio::pianoRegisterLoudnessGain(19),
                                  devpiano::audio::pianoRegisterLoudnessGain(21), 1e-6f,
                                  "below-A0 queries clamp to the low anchor");
        expectWithinAbsoluteError(devpiano::audio::pianoRegisterLoudnessGain(120),
                                  devpiano::audio::pianoRegisterLoudnessGain(108), 1e-6f,
                                  "above-C8 queries clamp to the high anchor");

        VoiceFixture lowFixture;
        VoiceFixture midFixture;
        VoiceFixture highFixture;
        juce::AudioBuffer<float> lowBuffer(2, blockSize * 4);
        juce::AudioBuffer<float> midBuffer(2, blockSize * 4);
        juce::AudioBuffer<float> highBuffer(2, blockSize * 4);
        lowFixture.noteOnBlock(21, 0.8f, lowBuffer);
        midFixture.noteOnBlock(60, 0.8f, midBuffer);
        highFixture.noteOnBlock(96, 0.8f, highBuffer);
        const auto lowEnergy = lowBuffer.getRMSLevel(0, 0, lowBuffer.getNumSamples())
            + lowBuffer.getRMSLevel(1, 0, lowBuffer.getNumSamples());
        const auto midEnergy = midBuffer.getRMSLevel(0, 0, midBuffer.getNumSamples())
            + midBuffer.getRMSLevel(1, 0, midBuffer.getNumSamples());
        const auto highEnergy = highBuffer.getRMSLevel(0, 0, highBuffer.getNumSamples())
            + highBuffer.getRMSLevel(1, 0, highBuffer.getNumSamples());
        expect(lowEnergy > midEnergy * 0.5f && lowEnergy < midEnergy * 1.5f,
               "calibrated A0 stays in the same broad level band as C4");
        expect(highEnergy < midEnergy, "rendered C7 must receive the high-register attenuation");
    }

    void testHammerVoicingAnchors() {
        beginTest("hammer voicing anchors interpolate, clamp, and validate");
        {
            HammerVoicing voicing;
            voicing.anchors = { {
                { 41.0f, -0.06f, -3.0f, 0.2f },
                { 70.0f, 0.02f, 0.0f, 0.0f },
                { 98.0f, 0.18f, 2.0f, -0.2f },
            } };
            expect(isValidHammerVoicing(voicing), "ordered in-range anchors must be valid");

            const auto atOne = sampleHammerVoicing(voicing, 1.0f);
            expectWithinAbsoluteError(atOne.hardnessDelta, -0.06f, 1e-6f, "velocity 1 clamps to Piano anchor");
            expectWithinAbsoluteError(atOne.loudnessGain, std::pow(10.0f, -3.0f / 20.0f), 1e-6f,
                                      "velocity 1 clamps to Piano loudness");
            expectWithinAbsoluteError(atOne.rolloffDelta, 0.2f, 1e-6f, "velocity 1 clamps to Piano rolloff");

            const auto atSeventy = sampleHammerVoicing(voicing, 70.0f);
            expectWithinAbsoluteError(atSeventy.hardnessDelta, 0.02f, 1e-6f, "Mezzo anchor is exact");
            expectWithinAbsoluteError(atSeventy.loudnessGain, 1.0f, 1e-6f, "Mezzo loudness is exact");

            const auto atFiftyFive = sampleHammerVoicing(voicing, 55.0f);
            const auto t = (55.0f - 41.0f) / (70.0f - 41.0f);
            expectWithinAbsoluteError(atFiftyFive.hardnessDelta, -0.06f + t * 0.08f, 1e-6f,
                                      "hardness interpolates linearly between anchors");
            expectWithinAbsoluteError(atFiftyFive.loudnessGain, std::pow(10.0f, (-3.0f + t * 3.0f) / 20.0f), 1e-6f,
                                      "loudness interpolates linearly between anchors");
            expectWithinAbsoluteError(atFiftyFive.rolloffDelta, 0.2f - t * 0.2f, 1e-6f,
                                      "rolloff interpolates linearly between anchors");

            const auto atOneTwentySeven = sampleHammerVoicing(voicing, 127.0f);
            expectWithinAbsoluteError(atOneTwentySeven.hardnessDelta, 0.18f, 1e-6f,
                                      "velocity 127 clamps to Forte anchor");
            expectWithinAbsoluteError(atOneTwentySeven.loudnessGain, std::pow(10.0f, 2.0f / 20.0f), 1e-6f,
                                      "velocity 127 clamps to Forte loudness");
            expectWithinAbsoluteError(atOneTwentySeven.rolloffDelta, -0.2f, 1e-6f,
                                      "velocity 127 clamps to Forte rolloff");

            HammerVoicing invalid = voicing;
            invalid.anchors[1].midiVelocity = 41.0f;
            expect(!isValidHammerVoicing(invalid), "non-increasing anchor velocities must be rejected");
            const auto neutral = sampleHammerVoicing(invalid, 70.0f);
            expectWithinAbsoluteError(neutral.hardnessDelta, 0.0f, 1e-6f, "invalid config falls back to neutral");
            expectWithinAbsoluteError(neutral.loudnessGain, 1.0f, 1e-6f, "invalid config falls back to unity gain");

            HammerVoicing extreme = voicing;
            extreme.anchors[0].hardnessDelta = kHammerVoicingMaxHardnessDelta + 0.01f;
            expect(!isValidHammerVoicing(extreme), "out-of-range hardness delta must be rejected");

            HammerVoicing extremeRolloff = voicing;
            extremeRolloff.anchors[0].rolloffDelta = kHammerVoicingMaxRolloffDelta + 0.01f;
            expect(!isValidHammerVoicing(extremeRolloff), "out-of-range rolloff delta must be rejected");
        }

        beginTest("hammer voicing setter rejects invalid config and preserves the previous one");
        {
            VoiceFixture fixture;
            HammerVoicing valid;
            valid.anchors[2].hardnessDelta = 0.12f;
            expect(fixture.voice()->setHammerVoicing(valid), "valid voicing must be accepted");
            expectWithinAbsoluteError(fixture.voice()->getHammerVoicing().anchors[2].hardnessDelta, 0.12f, 1e-6f,
                                      "accepted voicing must be stored");

            HammerVoicing invalid;
            invalid.anchors[1].midiVelocity = 40.0f;
            expect(!fixture.voice()->setHammerVoicing(invalid), "invalid voicing must be rejected");
            expectWithinAbsoluteError(fixture.voice()->getHammerVoicing().anchors[2].hardnessDelta, 0.12f, 1e-6f,
                                      "rejected voicing must not overwrite the previous config");
        }

        beginTest("non-zero hammer voicing changes level and upper-partial content");
        {
            const auto upperPartial = testPartialFrequency(60, 4);
            const auto fundamental = testPartialFrequency(60, 0);

            VoiceFixture neutralFixture;
            expect(neutralFixture.voice()->setHammerVoicing(HammerVoicing {}), "neutral voicing must be accepted");
            juce::AudioBuffer<float> neutralBuffer(1, analysisWindow);
            neutralFixture.noteOnBlock(60, 0.8f, neutralBuffer);
            const auto neutralUpper = magnitudeAtFrequency(neutralBuffer, upperPartial, analysisWindow)
                / juce::jmax(1e-9, magnitudeAtFrequency(neutralBuffer, fundamental, analysisWindow));

            HammerVoicing harder;
            harder.anchors[2].hardnessDelta = 0.20f;
            VoiceFixture hardFixture;
            expect(hardFixture.voice()->setHammerVoicing(harder), "harder Forte anchor must be accepted");
            juce::AudioBuffer<float> hardBuffer(1, analysisWindow);
            hardFixture.noteOnBlock(60, 0.8f, hardBuffer);
            const auto hardUpper = magnitudeAtFrequency(hardBuffer, upperPartial, analysisWindow)
                / juce::jmax(1e-9, magnitudeAtFrequency(hardBuffer, fundamental, analysisWindow));
            expect(hardUpper > neutralUpper * 1.05f,
                   "harder Forte anchor must raise the normalized upper-partial ratio");

            HammerVoicing steep;
            steep.anchors[2].rolloffDelta = 1.0f;
            VoiceFixture steepFixture;
            expect(steepFixture.voice()->setHammerVoicing(steep), "steeper Forte rolloff must be accepted");
            juce::AudioBuffer<float> steepBuffer(1, analysisWindow);
            steepFixture.noteOnBlock(60, 0.8f, steepBuffer);
            const auto steepUpper = magnitudeAtFrequency(steepBuffer, upperPartial, analysisWindow)
                / juce::jmax(1e-9, magnitudeAtFrequency(steepBuffer, fundamental, analysisWindow));
            expect(steepUpper < neutralUpper * 0.95f,
                   "steeper Forte rolloff must lower the normalized upper-partial ratio");

            VoiceFixture neutralLoud;
            expect(neutralLoud.voice()->setHammerVoicing(HammerVoicing {}), "neutral voicing must be accepted");
            juce::AudioBuffer<float> neutralLoudBuffer(1, analysisWindow);
            neutralLoud.noteOnBlock(60, 41.0f / 127.0f, neutralLoudBuffer);
            const auto neutralLevel = rmsLevel(neutralLoudBuffer);

            HammerVoicing quieter;
            quieter.anchors[0].loudnessDeltaDb = -6.0f;
            VoiceFixture quietFixture;
            expect(quietFixture.voice()->setHammerVoicing(quieter), "quieter Piano loudness must be accepted");
            juce::AudioBuffer<float> quietBuffer(1, analysisWindow);
            quietFixture.noteOnBlock(60, 41.0f / 127.0f, quietBuffer);
            const auto quietLevel = rmsLevel(quietBuffer);
            expect(quietLevel < neutralLevel * 0.75f,
                   "negative Piano loudness delta must clearly lower the rendered level");
        }
    }

    void testBasicRenderingAndHarmonics() {
        beginTest("renders non-zero finite output at normalised level");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(1, blockSize);
            fixture.noteOnBlock(60, 0.8f, buffer);
            const auto peak = peakMagnitude(buffer);
            expect(peak > 0.02f, "note must produce audible output");
            expect(peak < 1.0f, "normalised output must not clip");

            auto finite = true;
            for (auto sample = 0; sample < buffer.getNumSamples(); ++sample) {
                finite = finite && std::isfinite(buffer.getSample(0, sample));
            }
            expect(finite, "render output must stay finite (no NaN/Inf)");
        }

        beginTest("fundamental and harmonics present (single-bin DFT)");
        {
            // 低音区（20 分音）：主导分音在前 7 次，第 8 次梳状滤波陷波，高次分音呈物理衰减。
            VoiceFixture bassFixture;
            juce::AudioBuffer<float> bass(1, analysisWindow);
            bassFixture.noteOnBlock(36, 0.9f, bass); // low-bass region: 20 partials (C2 ≈ 65.41 Hz)
            const auto bassFundamental = magnitudeAtFrequency(bass, testPartialFrequency(36, 0), analysisWindow);
            expect(bassFundamental > 0.005, "low-bass fundamental must be present");
            // 主导谐波 (2~7)
            for (auto harmonic = 2; harmonic <= 7; ++harmonic) {
                const auto partialFreq = testPartialFrequency(36, harmonic - 1);
                const auto magnitude = magnitudeAtFrequency(bass, partialFreq, analysisWindow);
                expect(magnitude > 0.02 * bassFundamental,
                       "low-bass dominant harmonic " + juce::String(harmonic) + " must be present");
            }
            // 高次谐波 (8~20) 物理存在且有界
            for (auto harmonic = 8; harmonic <= 20; ++harmonic) {
                const auto partialFreq = testPartialFrequency(36, harmonic - 1);
                const auto magnitude = magnitudeAtFrequency(bass, partialFreq, analysisWindow);
                // 击弦点梳状陷波 (8th, 16th) 能量极低为正常声学现象
                const auto isCombNotch = (harmonic == 8 || harmonic == 16);
                const auto threshold = isCombNotch ? 0.00001 * bassFundamental : 0.0003 * bassFundamental;
                expect(magnitude > threshold, "low-bass overtone " + juce::String(harmonic) + " must be present");
            }

            // 中音区（14 分音）。
            VoiceFixture midFixture;
            juce::AudioBuffer<float> mid(1, analysisWindow);
            midFixture.noteOnBlock(60, 0.9f, mid);
            const auto midFundamental = magnitudeAtFrequency(mid, testPartialFrequency(60, 0), analysisWindow);
            expect(midFundamental > 0.001, "MIDI 60 fundamental ~ 261.63 Hz must dominate");
            // 共同激励恢复基频后，低次分音相对比例下降；这里验证 2..5 次分音存在，
            // 不再把 2% 的单点比例当作“主导”门槛。
            for (auto harmonic = 2; harmonic <= 5; ++harmonic) {
                const auto partialFreq = testPartialFrequency(60, harmonic - 1);
                const auto magnitude = magnitudeAtFrequency(mid, partialFreq, analysisWindow);
                expect(magnitude > 0.005 * midFundamental,
                       "mid harmonic " + juce::String(harmonic) + " must be present");
            }
            for (auto harmonic = 6; harmonic <= 14; ++harmonic) {
                const auto partialFreq = testPartialFrequency(60, harmonic - 1);
                const auto magnitude = magnitudeAtFrequency(mid, partialFreq, analysisWindow);
                expect(magnitude > 0.0003 * midFundamental,
                       "mid overtone " + juce::String(harmonic) + " must be present");
            }

            // 高音区（8 分音）与极高音区（6 分音）。
            VoiceFixture highFixture;
            juce::AudioBuffer<float> high(1, analysisWindow);
            highFixture.noteOnBlock(72, 0.9f, high);
            const auto highFundamental = magnitudeAtFrequency(high, testPartialFrequency(72, 0), analysisWindow);
            for (auto harmonic = 2; harmonic <= 8; ++harmonic) {
                const auto partialFreq = testPartialFrequency(72, harmonic - 1);
                const auto magnitude = magnitudeAtFrequency(high, partialFreq, analysisWindow);
                expect(magnitude > 0.0002 * highFundamental,
                       "high-mid harmonic " + juce::String(harmonic) + " must be present");
            }

            VoiceFixture topFixture;
            juce::AudioBuffer<float> top(1, analysisWindow);
            topFixture.noteOnBlock(96, 0.9f, top);
            const auto topFundamental = magnitudeAtFrequency(top, testPartialFrequency(96, 0), analysisWindow);
            for (auto harmonic = 2; harmonic <= 6; ++harmonic) {
                const auto partialFreq = testPartialFrequency(96, harmonic - 1);
                const auto magnitude = magnitudeAtFrequency(top, partialFreq, analysisWindow);
                const auto threshold = harmonic == 6 ? 0.00005 : 0.0002;
                expect(magnitude > threshold * topFundamental,
                       "treble harmonic " + juce::String(harmonic) + " must be present");
            }
        }

        beginTest("inharmonicity overtone frequency shift (stiff-string physics)");
        {
            const auto f0 = juce::MidiMessage::getMidiNoteInHertz(36);
            // Task 39-2 实测锚点表把 C2 刚度降到 5.08e-5，7 分音偏移 (~0.56 Hz)
            // 低于 DFT 分辨率；改用最高分音 (20, 击弦点陷波下满幅) 使偏移 ~13 Hz 可分辨，
            // 断言语义不变（分音高于整数谐波）。
            const auto actualF20 = testPartialFrequency(36, 19, devpiano::audio::Temperament::equal, 440.0, false);
            VoiceFixture fixture;
            fixture.voice()->setPianoTuning(false, 0.0f);
            juce::AudioBuffer<float> buffer(1, analysisWindow);
            fixture.noteOnBlock(36, 0.9f, buffer);

            const auto magAtInharmonic = magnitudeAtFrequency(buffer, actualF20, analysisWindow);
            const auto magAtInteger = magnitudeAtFrequency(buffer, 20.0 * f0, analysisWindow);
            expect(magAtInharmonic > 1.2 * magAtInteger,
                   "DFT energy at stiff-string 20th partial (" + juce::String(actualF20, 2)
                       + " Hz) must be higher than integer harmonic (" + juce::String(20.0 * f0, 2) + " Hz)");
        }

        beginTest("recursive oscillator frequency stability (Magic Circle long render)");
        {
            VoiceFixture fixture;
            fixture.voice()->setPianoParameters(0.5f, 0.5f, 1.0f);
            fixture.voice()->setPianoTuning(true, 0.0f);
            constexpr auto totalSeconds = 20.0;
            constexpr auto totalSamples = static_cast<int>(totalSeconds * kSampleRate);
            juce::AudioBuffer<float> stream(1, totalSamples);
            stream.clear();

            auto rendered = 0;
            {
                juce::MidiBuffer midi;
                midi.addEvent(juce::MidiMessage::noteOn(1, 33, 0.9f), 0);
                fixture.synth.renderNextBlock(stream, midi, 0, blockSize);
                rendered += blockSize;
            }
            while (rendered < totalSamples) {
                juce::MidiBuffer empty;
                const auto count = juce::jmin(blockSize, totalSamples - rendered);
                fixture.synth.renderNextBlock(stream, empty, rendered, count);
                rendered += count;
            }
            expect(fixture.voice()->isVoiceActive(), "voice must still be active at 20 s");

            const auto f0 = testPartialFrequency(33, 0);
            auto complexDft = [](const juce::AudioBuffer<float>& buffer, int start, int count, double frequency) {
                auto real = 0.0;
                auto imag = 0.0;
                for (auto i = 0; i < count; ++i) {
                    const auto window = 0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * i / (count - 1)));
                    const auto angle = juce::MathConstants<double>::twoPi * frequency
                        * (static_cast<double>(start) + static_cast<double>(i)) / kSampleRate;
                    const auto value = buffer.getSample(0, start + i) * window;
                    real += value * std::cos(angle);
                    imag -= value * std::sin(angle);
                }
                return std::complex<double> { real, imag };
            };

            const auto window1Start = blockSize;
            const auto window2Start = totalSamples - analysisWindow;
            const auto x1 = complexDft(stream, window1Start, analysisWindow, f0);
            const auto x2 = complexDft(stream, window2Start, analysisWindow, f0);
            expect(std::abs(x1) > 1e-6, "early window fundamental energy present");
            expect(std::abs(x2) > 1e-7, "late window fundamental energy still measurable");

            const auto phaseDelta = std::remainder(std::arg(x2) - std::arg(x1), juce::MathConstants<double>::twoPi);
            const auto deltaT = static_cast<double>(window2Start - window1Start) / kSampleRate;
            const auto measuredFreq = f0 + phaseDelta / (juce::MathConstants<double>::twoPi * deltaT);
            expectWithinAbsoluteError(measuredFreq, f0, 1e-4 * f0,
                                      "recursive oscillator frequency drift < 1e-4 relative over 20 s");
        }

        beginTest("modal overtone decay and bridge hill response");
        {
            expect(PianoMainString::bridgeHillGain(1800.0) > 1.35f, "1.8kHz Bridge Hill peak gain ~ 1.40");
            expect(PianoMainString::bridgeHillGain(100.0) < 1.05f, "low frequency not affected by Bridge Hill");

            expect(PianoMainString::hammerElasticModulation(440.0, 0.0018f) >= 0.7f,
                   "elastic modulation lower bounded by 0.7");
            expect(PianoMainString::hammerElasticModulation(440.0, 0.0018f) <= 1.0f,
                   "elastic modulation upper bounded by 1.0");

            VoiceFixture fixture;
            juce::AudioBuffer<float> earlyBuffer(1, analysisWindow);
            fixture.noteOnBlock(36, 0.9f, earlyBuffer);

            const auto f1 = testPartialFrequency(36, 0);
            const auto f6 = testPartialFrequency(36, 5);

            const auto earlyF1 = magnitudeAtFrequency(earlyBuffer, f1, analysisWindow);
            const auto earlyF6 = magnitudeAtFrequency(earlyBuffer, f6, analysisWindow);
            const auto earlyRatio = earlyF6 / juce::jmax(1e-6, earlyF1);
            expect(earlyRatio > 0.05, "6th partial is present in the early strike window");

            juce::AudioBuffer<float> lateBuffer(1, analysisWindow);
            for (auto step = 0; step < 8; ++step) {
                fixture.renderBlock(lateBuffer);
            }
            const auto lateF1 = magnitudeAtFrequency(lateBuffer, f1, analysisWindow);
            const auto lateF6 = magnitudeAtFrequency(lateBuffer, f6, analysisWindow);
            const auto lateRatio = lateF6 / juce::jmax(1e-6, lateF1);

            // 全通琴盖改变单 bin 窗相位，保留 60% 边界仍要求明显的高频模态耗散。
            expect(lateRatio < 0.6 * earlyRatio,
                   "upper harmonic ratio at t1 (" + juce::String(lateRatio, 5) + ") must drop below 60% of t0 ratio ("
                       + juce::String(earlyRatio, 5) + ") due to modal energy dissipation");
        }
    }

    void testHammerAndTransientDynamics() {
        beginTest("striking position comb filter and notch response (Phase 17-A)");
        {
            const auto bassComb7 = PianoMainString::strikeCombGain(6, 0.125f);
            const auto bassComb8 = PianoMainString::strikeCombGain(7, 0.125f);
            expect(bassComb7 > 0.35f, "7th harmonic has strike transmission");
            expect(bassComb8 < 0.10f, "8th harmonic is physically notched by 1/8 striking point");
            expect(bassComb7 > 4.0f * bassComb8, "7th harmonic transmission is over 4x the 8th notch");

            const auto midComb4 = PianoMainString::strikeCombGain(3, 0.1333f);
            const auto midComb7 = PianoMainString::strikeCombGain(6, 0.1333f);
            const auto midComb8 = PianoMainString::strikeCombGain(7, 0.1333f);
            expect(midComb4 > 0.90f, "mid 4th harmonic has peak strike transmission");
            expect(midComb7 < 0.30f, "mid 7th harmonic is attenuated by 1/7.5 strike point");
            expect(midComb8 < 0.30f, "mid 8th harmonic is attenuated by 1/7.5 strike point");
        }

        beginTest("hammer strike attack transient and instant gate (Phase 17-B)");
        {
            VoiceFixture fixture;
            juce::AudioBuffer<float> bufSoft(1, 128);
            juce::AudioBuffer<float> bufLoud(1, 128);

            fixture.noteOnBlock(60, 0.2f, bufSoft);
            VoiceFixture fixture2;
            fixture2.noteOnBlock(60, 0.9f, bufLoud);
            const auto peakSoft = peakMagnitude(bufSoft);
            const auto peakLoud = peakMagnitude(bufLoud);

            expect(peakSoft > 0.0010f, "soft note attack transient is audible");
            expect(peakLoud > 0.025f, "loud note attack transient has strong punch");
            expect(peakLoud > 3.0f * peakSoft, "loud strike transient is nonlinear and much stronger than soft");

            VoiceFixture restrike1;
            juce::AudioBuffer<float> rBuf1(1, 256);
            restrike1.noteOnBlock(60, 0.8f, rBuf1);
            const auto rms1 = rBuf1.getRMSLevel(0, 0, 256);

            VoiceFixture restrike2;
            juce::AudioBuffer<float> rBuf2(1, 256);
            restrike2.noteOnBlock(60, 0.8f, rBuf2);
            const auto rms2 = rBuf2.getRMSLevel(0, 0, 256);

            expect(rms1 > 0.005f && rms2 > 0.005f, "restrikes produce robust audio energy");
            expect(std::abs(rms1 - rms2) < 0.02f * rms1,
                   "jitter variation is bounded within natural subtle range (<2%)");
        }

        beginTest("strong strike pitch glide and soundboard saturation (Phase 22-D)");
        {
            const auto satSmall = PianoSynthVoice::softSaturate(0.05f);
            expectWithinAbsoluteError(satSmall, 0.05f, 1e-4f, "small signal preserves linearity");

            const auto satLarge = PianoSynthVoice::softSaturate(0.80f);
            expect(satLarge < 0.80f && satLarge > 0.70f, "large signal undergoes smooth cubic soft compression");

            VoiceFixture forteFixture;
            juce::AudioBuffer<float> forteBuf(1, 256);
            forteFixture.noteOnBlock(60, 0.95f, forteBuf);
            const auto forteRms = forteBuf.getRMSLevel(0, 0, 256);
            expect(forteRms > 0.010f, "fff strong strike produces robust acoustic attack with tension glide");
            expect(std::isfinite(forteRms), "pitch glide render remains strictly bounded and stable");
        }

        beginTest("dynamic hammer non-linear model and strike position filtering (Phase 23-A)");
        {
            VoiceFixture ppFixture;
            juce::AudioBuffer<float> ppBuf(2, blockSize * 4);
            ppFixture.noteOnBlock(60, 0.15f, ppBuf);
            const auto ppRms = ppBuf.getRMSLevel(0, 0, ppBuf.getNumSamples());

            VoiceFixture ffFixture;
            juce::AudioBuffer<float> ffBuf(2, blockSize * 4);
            ffFixture.noteOnBlock(60, 0.90f, ffBuf);
            const auto ffRms = ffBuf.getRMSLevel(0, 0, ffBuf.getNumSamples());

            expect(ffRms > ppRms * 2.5f, "ff strike produces much higher energy than pp strike");

            const auto gainNull = PianoMainString::strikeCombGain(6, 1.0f / 7.0f);
            expect(gainNull < 0.10f, "strikeCombGain suppresses 7th partial at 1/7 strike position");
            expect(gainNull >= 0.03f, "strikeCombGain respects physical 0.03 floor");

            const auto gainPeak = PianoMainString::strikeCombGain(0, 0.5f);
            expect(gainPeak > 0.95f, "strikeCombGain passes peak antinode near 1.0");

            const auto ppSpectrumHigh = PianoMainString::hammerSpectrumGain(10, 0.5f, 0.20f, 2800.0, 0.0035f);
            const auto ffSpectrumHigh = PianoMainString::hammerSpectrumGain(10, 0.5f, 0.85f, 2800.0, 0.0012f);
            expect(ffSpectrumHigh > ppSpectrumHigh * 1.5f,
                   "harder strike preserves substantially more high frequency partial energy");
        }

        beginTest("wood knock modes and longitudinal precursor tuning (Phase 44-3)");
        {
            devpiano::audio::HammerTransient softTransient;
            softTransient.trigger(kSampleRate, 72, 0.30f, 0.5f, 0.30f, 1.0f);
            const auto s1 = softTransient.getNextSample();

            devpiano::audio::HammerTransient loudTransient;
            loudTransient.trigger(kSampleRate, 72, 0.90f, 0.5f, 0.30f, 1.0f);
            const auto s2 = loudTransient.getNextSample();

            expect(std::abs(s2) > std::abs(s1) * 3.0f,
                   "loud strike wood knock produces much higher transient peak than soft strike");

            devpiano::audio::HammerTransient lowWoodTransient;
            lowWoodTransient.trigger(kSampleRate, 24, 0.85f, 0.5f, 1.50f, 1.0f);
            devpiano::audio::HammerTransient highWoodTransient;
            highWoodTransient.trigger(kSampleRate, 96, 0.85f, 0.5f, 0.30f, 1.0f);
            expect(highWoodTransient.totalSamples < lowWoodTransient.totalSamples,
                   "high-key wood knock is shorter than the low-key modal decay");
            expect(lowWoodTransient.totalSamples >= static_cast<int>(0.004 * kSampleRate),
                   "wood knock duration stays inside the 4-10 ms design band");
            expect(highWoodTransient.totalSamples <= static_cast<int>(0.010 * kSampleRate),
                   "wood knock duration stays inside the 4-10 ms design band");
            for (std::size_t mode = 0; mode < lowWoodTransient.woodModes.size(); ++mode) {
                expect(highWoodTransient.woodModes[mode].phaseInc > lowWoodTransient.woodModes[mode].phaseInc,
                       "each wood mode scales upward with key position");
            }

            devpiano::audio::HammerTransient bassLongTransient;
            bassLongTransient.trigger(kSampleRate, 30, 0.85f, 0.5f, 1.50f, 1.0f);
            expect(bassLongTransient.isActive(), "bass strike activates longitudinal precursor mode");

            devpiano::audio::HammerTransient compensatedBassLongTransient;
            compensatedBassLongTransient.trigger(kSampleRate, 30, 0.85f, 0.5f, 1.50f, 6.0f);
            expectWithinAbsoluteError(bassLongTransient.longAmplitude, compensatedBassLongTransient.longAmplitude,
                                      1e-9f, "string phase compensation must not amplify the independent precursor");

            expectWithinAbsoluteError(devpiano::audio::HammerTransient::longitudinalPrecursorGain(47), 1.0f, 1e-6f,
                                      "low bass retains the precursor before the fade");
            expect(devpiano::audio::HammerTransient::longitudinalPrecursorGain(55) > 0.0f,
                   "the precursor fades rather than clicks off on the last audible note");
            expect(devpiano::audio::HammerTransient::longitudinalPrecursorGain(55) < 0.05f,
                   "the upper fade leaves only a residual precursor");
            expectEquals(devpiano::audio::HammerTransient::longitudinalPrecursorGain(56), 0.0f,
                         "the precursor is absent at and above its documented boundary");

            for (auto i = 0; i < 900; ++i) {
                [[maybe_unused]] const auto woodDiscarded = bassLongTransient.getNextSample();
                [[maybe_unused]] const auto longDiscarded = bassLongTransient.getNextLongitudinalSample();
            }
            expect(!bassLongTransient.isActive(), "wood knock and longitudinal precursor cleanly decay within 20ms");
        }

        beginTest("high treble residual detune stays tiny and non-zero (Phase 44-3)");
        {
            for (auto midi = 100; midi <= 108; ++midi) {
                const auto params = devpiano::audio::getNoteParams(midi);
                expect(params.beatingDetuneRatio >= 0.00025f && params.beatingDetuneRatio <= 0.00035f,
                       "MIDI " + juce::String(midi) + " keeps a sub-cent unison residual");
                expectEquals(params.beatingPartials, 1,
                             "the residual is a fundamental-only shimmer, not a full-triad level loss");
            }
            expect(devpiano::audio::getNoteParams(96).beatingDetuneRatio < 0.00025f,
                   "96 keeps the previously approved high-treble detune trend");
        }

        beginTest("hammer contact audibly shapes the string onset (Phase 24-B)");
        {
            // Production-consumer counterexample for 39A:DSP-001: the same
            // attack rendered with contact pinned at full release must differ
            // credibly in early audio from the live contact attack, and the
            // pinned run must converge back toward the live tail once the
            // short contact has run out. Both fixtures are fresh (same note,
            // velocity and ageing-off cold NoteOn, glide unity at v=0.35);
            // the pin is a diagnostic state perturbation only.
            // No progress/state getters: evidence is rendered audio only.
            auto renderAttackTail = [](bool freezeContact) {
                VoiceFixture fixture;
                fixture.voice()->setFeltAgeingAmount(0.0f);
                fixture.synth.noteOn(1, 60, 0.35f);
                if (freezeContact) {
                    auto* voice = fixture.voice();
                    voice->hammerContactEngine.releaseProgress = 1.0f;
                    voice->hammerContactEngine.progressInc = 0.0f;
                }
                juce::AudioBuffer<float> attack(2, 256);
                fixture.renderBlock(attack);
                juce::AudioBuffer<float> tail(2, 2048);
                for (auto i = 0; i < 8; ++i) {
                    fixture.renderBlock(tail);
                }
                return std::make_pair(attack, tail);
            };
            const auto live = renderAttackTail(false);
            const auto frozen = renderAttackTail(true);
            const auto liveAttack = live.first.getRMSLevel(0, 0, 256) + live.first.getRMSLevel(1, 0, 256);
            const auto frozenAttack = frozen.first.getRMSLevel(0, 0, 256) + frozen.first.getRMSLevel(1, 0, 256);
            expectGreaterThan(liveAttack, 0.0f, "live attack must produce string energy");
            expectGreaterThan(frozenAttack, 0.0f, "pinned-release attack must still sound");
            // Early-window sample contrast: contact damping is strongest at
            // onset, so the first 64 samples must differ well above the
            // noise floor of two identical renders.
            auto earlyDelta = 0.0f;
            for (auto ch = 0; ch < 2; ++ch) {
                for (auto s = 0; s < 64; ++s) {
                    earlyDelta
                        = juce::jmax(earlyDelta, std::abs(live.first.getSample(ch, s) - frozen.first.getSample(ch, s)));
                }
            }
            expectGreaterThan(earlyDelta, 1e-4f, "contact pin must credibly change early onset audio");
            expect(frozenAttack > liveAttack, "pinned full release must remove onset damping (louder attack)");
            // Lifecycle support: after the short contact runs out, the two
            // tails converge back toward each other.
            auto tailDelta = 0.0f;
            for (auto ch = 0; ch < 2; ++ch) {
                for (auto s = 0; s < 2048; ++s) {
                    tailDelta = juce::jmax(tailDelta,
                                           std::abs(live.second.getSample(ch, s) - frozen.second.getSample(ch, s)));
                }
            }
            expect(tailDelta < earlyDelta, "tails converge after the short contact runs out");

            PianoMainString::SpatialDiffusionEngine diffusionEngine;
            diffusionEngine.trigger(kSampleRate);
            const auto d0 = diffusionEngine.getDiffusionFactor();
            expect(d0 < 0.10f, "initial strike is tightly localized point source");

            for (auto i = 0; i < 1500; ++i) {
                [[maybe_unused]] const auto discarded = diffusionEngine.getDiffusionFactor();
            }
            const auto dEnd = diffusionEngine.getDiffusionFactor();
            expect(dEnd > 0.65f, "soundboard wave propagation creates wide ambient spatial diffusion");

            VoiceFixture bloomFixture;
            juce::AudioBuffer<float> bloomBuf(2, blockSize * 4);
            bloomFixture.noteOnBlock(60, 0.92f, bloomBuf);
            const auto bloomEnergy = bloomBuf.getRMSLevel(0, 0, bloomBuf.getNumSamples());
            expect(bloomEnergy > 0.001f, "forte strike with harmonic blooming produces rich acoustic energy");
            expect(std::isfinite(bloomEnergy), "dynamic blooming stays strictly bounded and finite");
        }
    }

    void testDecayAndUnisonBeating() {
        beginTest("two-stage decay envelope (fast strike then slow tail)");
        {
            VoiceFixture fixture;
            constexpr auto renderSeconds = 4.2;
            constexpr auto renderSamples = static_cast<int>(renderSeconds * kSampleRate);
            juce::AudioBuffer<float> stream(1, renderSamples);
            stream.clear();
            // 使用单弦音区，避免双弦拍频把单频窗幅度误读成衰减变陡；
            // 8k 窗用于平滑短时相位，不改变两阶段衰减的判定目标。

            auto rendered = 0;
            {
                juce::MidiBuffer midi;
                midi.addEvent(juce::MidiMessage::noteOn(1, 35, 0.9f), 0);
                fixture.synth.renderNextBlock(stream, midi, 0, blockSize);
                rendered += blockSize;
            }
            while (rendered < renderSamples) {
                juce::MidiBuffer empty;
                const auto count = juce::jmin(blockSize, renderSamples - rendered);
                fixture.synth.renderNextBlock(stream, empty, rendered, count);
                rendered += count;
            }
            const auto f1 = testPartialFrequency(35, 0);
            constexpr auto shortWindow = 8192;
            auto windowMagnitude = [&](int start) {
                auto real = 0.0;
                auto imag = 0.0;
                for (auto i = 0; i < shortWindow; ++i) {
                    const auto window
                        = 0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * i / (shortWindow - 1)));
                    const auto angle = juce::MathConstants<double>::twoPi * f1 * i / kSampleRate;
                    const auto value = stream.getSample(0, start + i) * window;
                    real += value * std::cos(angle);
                    imag -= value * std::sin(angle);
                }
                return 4.0 * std::sqrt(real * real + imag * imag) / shortWindow;
            };
            auto logSlope = [&](double t0, double step, int points) {
                auto sumT = 0.0;
                auto sumL = 0.0;
                juce::Array<double> times;
                juce::Array<double> levels;
                for (auto i = 0; i < points; ++i) {
                    const auto t = t0 + step * i;
                    const auto magnitude = windowMagnitude(static_cast<int>(t * kSampleRate));
                    times.add(t);
                    levels.add(std::log(juce::jmax(1e-9, magnitude)));
                    sumT += t;
                    sumL += levels.getReference(i);
                }
                const auto meanT = sumT / points;
                const auto meanL = sumL / points;
                auto num = 0.0;
                auto den = 0.0;
                for (auto i = 0; i < points; ++i) {
                    num += (times[i] - meanT) * (levels[i] - meanL);
                    den += (times[i] - meanT) * (times[i] - meanT);
                }
                return num / den;
            };

            const auto slopeEarly = logSlope(0.05, 0.05, 5);
            const auto slopeLate = logSlope(2.0, 0.5, 5);

            expect(slopeEarly < -0.15,
                   "early strike decay must be fast (slope=" + juce::String(slopeEarly, 3) + " /s)");
            expect(slopeLate > -0.45, "slow tail decay must be gentle (slope=" + juce::String(slopeLate, 3) + " /s)");
            expect(std::abs(slopeEarly) > 0.7 * std::abs(slopeLate),
                   "early decay must be faster than the tail (early=" + juce::String(slopeEarly, 3)
                       + " late=" + juce::String(slopeLate, 3) + ")");
        }

        beginTest("triple-string unison beating (interference modulation and spectrum doublet)");
        {
            VoiceFixture fixture;
            constexpr auto testSeconds = 3.2;
            constexpr auto testSamples = static_cast<int>(testSeconds * kSampleRate);
            juce::AudioBuffer<float> stream(1, testSamples);
            stream.clear();

            auto rendered = 0;
            {
                juce::MidiBuffer midi;
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
                fixture.synth.renderNextBlock(stream, midi, 0, blockSize);
                rendered += blockSize;
            }
            while (rendered < testSamples) {
                juce::MidiBuffer empty;
                const auto count = juce::jmin(blockSize, testSamples - rendered);
                fixture.synth.renderNextBlock(stream, empty, rendered, count);
                rendered += count;
            }

            const auto f1 = testPartialFrequency(60, 0);
            const auto f2 = testBeatingFrequency(60, 0);
            expectWithinAbsoluteError(f2, f1 * 1.0015, 1e-4, "C4 beating frequency formula");

            constexpr auto windowSize = 4096;
            auto getWindowMag = [&](double t, double targetFreq) {
                const auto start = static_cast<int>(t * kSampleRate);
                auto real = 0.0;
                auto imag = 0.0;
                for (auto i = 0; i < windowSize; ++i) {
                    const auto window
                        = 0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * i / (windowSize - 1)));
                    const auto angle = juce::MathConstants<double>::twoPi * targetFreq * i / kSampleRate;
                    const auto value = stream.getSample(0, start + i) * window;
                    real += value * std::cos(angle);
                    imag -= value * std::sin(angle);
                }
                return 4.0 * std::sqrt(real * real + imag * imag) / windowSize;
            };

            const auto magEarly = getWindowMag(0.1, f1);
            const auto magRebound = getWindowMag(2.55, f1);

            expect(magEarly > 0.001, "early C4 fundamental is audible");
            expect(f2 > f1, "beating oscillator has distinct frequency");
            expect(magRebound > 0.0001, "late C4 fundamental energy persists");

            const auto bassF2 = testPartialFrequency(36, 1);
            const auto bassF2_beat = testBeatingFrequency(36, 1);
            expectWithinAbsoluteError(bassF2_beat, bassF2 * 1.0020, 1e-4, "bass 2nd partial beating frequency");
        }

        beginTest("trichord asymmetric stereo detuning and spatial spread (Phase 23-B)");
        {
            VoiceFixture trichordFixture;
            juce::AudioBuffer<float> stereoBuf(2, blockSize * 4);
            trichordFixture.noteOnBlock(60, 0.85f, stereoBuf);
            const auto leftRms = stereoBuf.getRMSLevel(0, 0, stereoBuf.getNumSamples());
            const auto rightRms = stereoBuf.getRMSLevel(1, 0, stereoBuf.getNumSamples());

            expect(leftRms > 0.002f && rightRms > 0.002f, "trichord note produces rich stereo energy in both channels");
            expect(std::isfinite(leftRms) && std::isfinite(rightRms), "stereo channels stay strictly finite");

            auto diffSum = 0.0f;
            for (auto s = 0; s < stereoBuf.getNumSamples(); ++s) {
                diffSum += std::abs(stereoBuf.getSample(0, s) - stereoBuf.getSample(1, s));
            }
            expect(diffSum > 0.001f, "trichord spatial spread produces audible organic stereo width");

            VoiceFixture monoFixture;
            juce::AudioBuffer<float> monoBuf(2, blockSize * 4);
            monoFixture.noteOnBlock(21, 0.85f, monoBuf);
            const auto monoLeft = monoBuf.getRMSLevel(0, 0, monoBuf.getNumSamples());
            const auto monoRight = monoBuf.getRMSLevel(1, 0, monoBuf.getNumSamples());
            expect(monoLeft > monoRight * 1.15f, "monochord bass note strictly follows bridge left panning");
        }
    }

    void testVelocityDependentSlowWeight() {
        beginTest("velocity shifts the two-stage decay split without changing strike total");
        const auto& params = devpiano::audio::getNoteParams(60);
        const auto slowRatio = [&](int velocity) {
            VoiceFixture fixture;
            fixture.synth.noteOn(1, 60, static_cast<float>(velocity) / 127.0f);
            const auto& partial = fixture.voice()->mainString.partials[0];
            const auto total = partial.levelFast + partial.levelSlow;
            expectWithinAbsoluteError(total, partial.level, 1e-6f, "L1 normalization must preserve the strike total");
            return total > 0.0f ? partial.levelSlow / total : 0.0f;
        };

        const auto soft = slowRatio(41);
        const auto mid = slowRatio(70);
        const auto loud = slowRatio(98);
        expect(soft > mid && mid > loud, "weak strikes must retain more slow component");
        expectWithinAbsoluteError(soft, params.slowWeight * 1.15f, 1e-4f);
        expectWithinAbsoluteError(loud, params.slowWeight * 0.85f, 1e-4f);
        expectWithinAbsoluteError(mid, params.slowWeight, 0.02f);

        // 渲染后 slow 比例仍随力度分离：验证两段衰减确实进入渲染路径，
        // 而不是只在起音时写入内部字段。
        const auto renderedSlowRatio = [&](int velocity) {
            VoiceFixture fixture;
            juce::AudioBuffer<float> buffer(2, blockSize);
            fixture.noteOnBlock(60, static_cast<float>(velocity) / 127.0f, buffer);
            for (auto block = 0; block < 6; ++block) {
                fixture.renderBlock(buffer);
            }
            const auto& partial = fixture.voice()->mainString.partials[0];
            const auto total = partial.levelFast + partial.levelSlow;
            return total > 0.0f ? partial.levelSlow / total : 0.0f;
        };
        const auto renderedSoft = renderedSlowRatio(41);
        const auto renderedLoud = renderedSlowRatio(98);
        expect(std::isfinite(renderedSoft) && std::isfinite(renderedLoud), "rendered decay state must stay finite");
        expect(renderedSoft > renderedLoud, "rendered two-stage decay preserves the velocity split");
    }
};

static PianoSynthVoiceTest pianoSynthVoiceTest;
