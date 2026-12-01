#include <JuceHeader.h>

#include <array>
#include <cmath>

#include "Audio/PianoSpatialDiffusion.h"
#include "Audio/PianoWholeBodyBus.h"

class PianoSpatialDiffusionTest final : public juce::UnitTest {
public:
    PianoSpatialDiffusionTest()
        : juce::UnitTest("PianoSpatialDiffusion", "DevPiano/Audio") {
    }

    void runTest() override {
        testMidIsPreserved();
        testCenterSignalGainsSide();
        testZeroGainIsTransparent();
        testResetSilencesTail();
        testWholeBodyBusWidensSide();
    }

private:
    static constexpr int kSampleRate = 48000;
    static constexpr int kSampleCount = 8192;

    static double rms(const std::array<float, kSampleCount>& values, int start, int end) {
        auto sum = 0.0;
        for (auto index = start; index < end; ++index) {
            sum += static_cast<double>(values[static_cast<std::size_t>(index)])
                * values[static_cast<std::size_t>(index)];
        }
        return std::sqrt(sum / static_cast<double>(end - start));
    }

    void testMidIsPreserved() {
        beginTest("mid channel is bit-stable when side diffusion is active");
        devpiano::audio::PianoSpatialDiffusion diffuser;
        diffuser.prepare(kSampleRate);
        for (auto sample = 0; sample < kSampleCount; ++sample) {
            const auto angle = juce::MathConstants<double>::twoPi * 440.0 * sample / kSampleRate;
            auto left = static_cast<float>(0.40 * std::sin(angle));
            auto right = static_cast<float>(0.25 * std::sin(angle) + 0.10 * std::cos(angle));
            const auto midBefore = 0.5f * (left + right);
            diffuser.processStereo(left, right);
            const auto midAfter = 0.5f * (left + right);
            expectWithinAbsoluteError(midAfter, midBefore, 1.0e-7f);
        }
    }

    void testCenterSignalGainsSide() {
        beginTest("a centered signal gains a decorrelated side component");
        devpiano::audio::PianoSpatialDiffusion diffuser;
        diffuser.prepare(kSampleRate);
        diffuser.setSpreadGain(0.35f);
        std::array<float, kSampleCount> left {};
        std::array<float, kSampleCount> right {};
        for (auto sample = 0; sample < kSampleCount; ++sample) {
            const auto angle = juce::MathConstants<double>::twoPi * 440.0 * sample / kSampleRate;
            const auto value = static_cast<float>(0.40 * std::sin(angle));
            left[static_cast<std::size_t>(sample)] = value;
            right[static_cast<std::size_t>(sample)] = value;
            diffuser.processStereo(left[static_cast<std::size_t>(sample)], right[static_cast<std::size_t>(sample)]);
        }
        std::array<float, kSampleCount> side {};
        std::array<float, kSampleCount> mid {};
        for (std::size_t index = 0; index < left.size(); ++index) {
            mid[index] = 0.5f * (left[index] + right[index]);
            side[index] = 0.5f * (left[index] - right[index]);
        }
        const auto start = 2048;
        const auto midRms = rms(mid, start, kSampleCount);
        const auto sideRms = rms(side, start, kSampleCount);
        expect(midRms > 0.05, "mid remains audible");
        expect(sideRms > 0.001, "side is no longer zero");
        const auto ratioDb = 20.0 * std::log10(sideRms / midRms);
        expect(ratioDb > -24.0 && ratioDb < -3.0, "side/mid lands in the intended diffusion band");
    }

    void testZeroGainIsTransparent() {
        beginTest("spreadGain zero leaves the stereo image unchanged");
        devpiano::audio::PianoSpatialDiffusion diffuser;
        diffuser.prepare(kSampleRate);
        diffuser.setSpreadGain(0.0f);
        for (auto sample = 0; sample < kSampleCount; ++sample) {
            const auto angle = juce::MathConstants<double>::twoPi * 220.0 * sample / kSampleRate;
            auto left = static_cast<float>(0.30 * std::sin(angle) + 0.20);
            auto right = static_cast<float>(0.20 * std::sin(angle) - 0.10);
            const auto leftBefore = left;
            const auto rightBefore = right;
            diffuser.processStereo(left, right);
            expectWithinAbsoluteError(left, leftBefore, 1.0e-6f);
            expectWithinAbsoluteError(right, rightBefore, 1.0e-6f);
        }
    }

    void testResetSilencesTail() {
        beginTest("reset clears the delayed mid history");
        devpiano::audio::PianoSpatialDiffusion diffuser;
        diffuser.prepare(kSampleRate);
        for (auto sample = 0; sample < 1024; ++sample) {
            auto left = 0.5f;
            auto right = 0.5f;
            diffuser.processStereo(left, right);
        }
        diffuser.reset();
        for (auto sample = 0; sample < 2048; ++sample) {
            auto left = 0.0f;
            auto right = 0.0f;
            diffuser.processStereo(left, right);
            expectWithinAbsoluteError(left, 0.0f, 1.0e-7f);
            expectWithinAbsoluteError(right, 0.0f, 1.0e-7f);
        }
    }

    void testWholeBodyBusWidensSide() {
        beginTest("whole-body bus side energy increases with diffusion");
        const auto render = [](float spreadGain) {
            devpiano::audio::PianoWholeBodyBus bus;
            bus.prepare(kSampleRate);
            bus.spatialDiffusion.setSpreadGain(spreadGain);
            std::array<float, 4096> dryLeft {};
            std::array<float, 4096> dryRight {};
            std::array<float, 4096> drive {};
            for (auto sample = 0; sample < 512; ++sample) {
                const auto angle = juce::MathConstants<double>::twoPi * 196.0 * sample / kSampleRate;
                drive[static_cast<std::size_t>(sample)] = static_cast<float>(0.20 * std::sin(angle));
            }
            devpiano::audio::PianoBusInput input {
                dryLeft.data(), dryRight.data(), drive.data(), static_cast<int>(dryLeft.size()), true,
            };
            juce::AudioBuffer<float> output(2, static_cast<int>(dryLeft.size()));
            output.clear();
            bus.render(input, output, 0, static_cast<int>(dryLeft.size()));
            auto midEnergy = 0.0;
            auto sideEnergy = 0.0;
            for (auto sample = 0; sample < output.getNumSamples(); ++sample) {
                const auto mid = 0.5 * (output.getSample(0, sample) + output.getSample(1, sample));
                const auto side = 0.5 * (output.getSample(0, sample) - output.getSample(1, sample));
                midEnergy += mid * mid;
                sideEnergy += side * side;
            }
            return std::pair { midEnergy, sideEnergy };
        };

        const auto dry = render(0.0f);
        const auto wide = render(0.35f);
        expect(dry.second > 0.0, "baseline already has some side energy from body weights");
        expect(wide.second > dry.second * 1.05, "diffusion increases side energy");
        expectWithinAbsoluteError(wide.first, dry.first, dry.first * 0.02);
    }
};

static PianoSpatialDiffusionTest pianoSpatialDiffusionTest;
