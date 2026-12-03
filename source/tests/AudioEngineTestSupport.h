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

namespace {
juce::AudioBuffer<float> makeBlock(int numChannels, int numSamples) {
    juce::AudioBuffer<float> buffer(numChannels, numSamples);
    buffer.clear();
    return buffer;
}

[[maybe_unused]] int countNonZeroSamples(const juce::AudioBuffer<float>& buf, int start, int n) {
    int c = 0;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        for (int i = 0; i < n; ++i) {
            if (buf.getReadPointer(ch, start)[i] != 0.0f) {
                ++c;
            }
        }
    }
    return c;
}

void exhaustWarmup(AudioEngine& engine, int blockSize) {
    // TEST-019：消费生产定义的 warmup 块数（warmupSeconds=0.025 → 44.1k/512
    // 下 3 块），而非硬编码 5——生产改 warmupSeconds 时测试自动跟随。
    const auto warmupBlocks = AudioEngine::calculateWarmupBlockCount(44100.0, blockSize);
    for (int i = 0; i < warmupBlocks; ++i) {
        auto buf = makeBlock(2, blockSize);
        const juce::AudioSourceChannelInfo info(&buf, 0, buf.getNumSamples());
        engine.getNextAudioBlock(info);
    }
}
} // namespace
