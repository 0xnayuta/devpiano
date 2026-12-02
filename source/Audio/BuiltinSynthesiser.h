#pragma once

#include "PianoPedalAcoustics.h"
#include "PianoVoiceCount.h"
#include "PianoWholeBodyBus.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>

namespace devpiano::audio {

// 实时与离线共用的声部分配：Piano 默认 16，可配置 12/16/20/24；Sine 保持 8。
inline constexpr int kSineVoiceCount = 8;

class BuiltinSynthesiser : public juce::Synthesiser {
public:
    struct SoftPedalState {
        bool isDown = false;
        float amount = 0.0f;
    };

    BuiltinSynthesiser();
    ~BuiltinSynthesiser() override = default;

    // Cold configuration and container lifecycle
    void clearVoices();
    [[nodiscard]] int getNumVoices() const noexcept;
    [[nodiscard]] juce::SynthesiserVoice* getVoice(int index) const noexcept;
    juce::SynthesiserVoice* addVoice(juce::SynthesiserVoice* newVoice);
    void removeVoice(int index);

    void clearSounds();
    [[nodiscard]] int getNumSounds() const noexcept;
    [[nodiscard]] juce::SynthesiserSound::Ptr getSound(int index) const noexcept;
    juce::SynthesiserSound* addSound(const juce::SynthesiserSound::Ptr& newSound);
    void removeSound(int index);

    void setCurrentPlaybackSampleRate(double newRate) override;
    [[nodiscard]] double getSampleRate() const noexcept;

    void setMinimumRenderingSubdivisionSize(int numSamples, bool shouldBeStrict = false) noexcept;
    void setNoteStealingEnabled(bool shouldSteal) noexcept;
    [[nodiscard]] bool isNoteStealingEnabled() const noexcept;

    // 固定 24 槽位池的运行时可用上限；只影响新分配与偷声部，
    // 超出上限的已有音符继续渲染并响应 NoteOff/踏板。
    void setActiveVoiceLimit(int voiceLimit) noexcept;
    [[nodiscard]] int getActiveVoiceLimit() const noexcept;

    // Audio-thread realtime rendering (lock-free)
    void renderNextBlock(juce::AudioBuffer<float>& outputAudio, const juce::MidiBuffer& inputMidi, int startSample,
                         int numSamples);
    void renderNextBlock(juce::AudioBuffer<double>& outputAudio, const juce::MidiBuffer& inputMidi, int startSample,
                         int numSamples);

    void renderVoices(juce::AudioBuffer<float>& outputAudio, int startSample, int numSamples) override;
    void renderVoices(juce::AudioBuffer<double>& outputAudio, int startSample, int numSamples) override;

    // Realtime MIDI events and voice dispatch (lock-free)
    void handleMidiEvent(const juce::MidiMessage& m) override;
    void noteOn(int midiChannel, int midiNoteNumber, float velocity) override;
    void noteOff(int midiChannel, int midiNoteNumber, float velocity, bool allowTailOff) override;
    void allNotesOff(int midiChannel, bool allowTailOff) override;

    void handlePitchWheel(int midiChannel, int wheelValue) override;
    void handleController(int midiChannel, int controllerNumber, int controllerValue) override;
    void controller(int midiChannel, int controllerNumber, int controllerValue);
    void handleSoftPedal(int midiChannel, bool isDown) override;
    void handleSustainPedal(int midiChannel, bool isDown) override;
    void handleSostenutoPedal(int midiChannel, bool isDown) override;
    void handleAftertouch(int midiChannel, int midiNoteNumber, int aftertouchValue) override;
    void handleChannelPressure(int midiChannel, int channelPressureValue) override;
    void handleProgramChange(int midiChannel, int programNumber) override;

    // Voice allocation / stealing heuristics (lock-free, zero allocation)
    [[nodiscard]] juce::SynthesiserVoice* findFreeVoice(juce::SynthesiserSound* soundToPlay, int midiChannel,
                                                        int midiNoteNumber, bool stealIfNoneAvailable) const override;
    [[nodiscard]] juce::SynthesiserVoice* findVoiceToSteal(juce::SynthesiserSound* soundToPlay, int midiChannel,
                                                           int midiNoteNumber) const override;

    // Soft pedal state inspection and explicit control
    [[nodiscard]] bool isSoftPedalDown(int midiChannel = 1) const noexcept {
        const auto ch = (midiChannel >= 1 && midiChannel <= 16) ? static_cast<std::size_t>(midiChannel) : 1;
        return softPedalByChannel[ch].isDown;
    }

    [[nodiscard]] float getSoftPedalAmount(int midiChannel = 1) const noexcept {
        const auto ch = (midiChannel >= 1 && midiChannel <= 16) ? static_cast<std::size_t>(midiChannel) : 1;
        return softPedalByChannel[ch].amount;
    }

    void setSoftPedal(int midiChannel, bool isDown, float amount = 1.0f) noexcept;
    void resetSoftPedalState() noexcept;

    // Whole-piano mechanical pedal acoustics. The owner is cold-created with
    // the Piano synthesizer and is not used by SineSynthVoice or VST3.
    void setPedalAcousticsEnabled(bool enabled) noexcept;
    [[nodiscard]] bool isPedalAcousticsEnabled() const noexcept {
        return pedalAcousticsEnabled;
    }
    void setPedalNoiseLevel(float level) noexcept;
    void setWholeBodyLidPosition(LidPosition position) noexcept;
    void setWholeBodySoundPerspective(SoundPerspective perspective) noexcept;
    void setWholeBodyTuning(Temperament temperament, double referencePitchA4, bool stretchTuningEnabled) noexcept {
        wholeBodyBus.applyTuning(temperament, referencePitchA4, stretchTuningEnabled);
    }
    [[nodiscard]] PianoWholeBodyBus& getWholeBodyBus() noexcept {
        return wholeBodyBus;
    }
    [[nodiscard]] const PianoWholeBodyBus& getWholeBodyBus() const noexcept {
        return wholeBodyBus;
    }
    [[nodiscard]] PianoPedalAcoustics& getPedalAcoustics() noexcept {
        return pedalAcoustics;
    }
    [[nodiscard]] const PianoPedalAcoustics& getPedalAcoustics() const noexcept {
        return pedalAcoustics;
    }
    [[nodiscard]] bool isPedalAcousticsActive() const noexcept {
        return pedalAcoustics.isActive() || wholeBodyBus.isActive();
    }

    [[nodiscard]] bool isSustainPedalDown(int midiChannel = 1) const noexcept {
        const auto ch = (midiChannel >= 1 && midiChannel <= 16) ? static_cast<std::size_t>(midiChannel) : 1;
        return sustainPedalByChannel[ch];
    }

    [[nodiscard]] bool isSostenutoPedalDown(int midiChannel = 1) const noexcept {
        const auto ch = (midiChannel >= 1 && midiChannel <= 16) ? static_cast<std::size_t>(midiChannel) : 1;
        return sostenutoPedalByChannel[ch];
    }

private:
    template <typename FloatType>
    void processNextBlock(juce::AudioBuffer<FloatType>& outputAudio, const juce::MidiBuffer& midiData, int startSample,
                          int numSamples);

    void handleMidiMetadata(const juce::MidiMessageMetadata& metadata) noexcept;
    void dispatchRawMidi(const uint8_t* data, int numBytes) noexcept;

    void setSoftPedalInternal(int midiChannel, bool isDown, float amount) noexcept;
    void applySoftPedalToVoice(juce::SynthesiserVoice* voice, int midiChannel) noexcept;

    // Single control entry for CC64. It updates the existing per-channel truth
    // and emits at most one owner edge for a broadcast operation.
    void applySustainPedal(int midiChannel, int controllerValue) noexcept;
    void updateVoiceSustainForChannel(int midiChannel, int controllerValue) noexcept;
    void clearSustainState(int midiChannel) noexcept;
    [[nodiscard]] bool anySustainDown() const noexcept;

    // allowTailOff=false is a hard stop. preservePedalState=true is used only
    // by CC123, which must honor sustain/sostenuto and must not flush the
    // whole-piano pedal tail.
    void allNotesOffInternal(int midiChannel, bool allowTailOff, bool preservePedalState) noexcept;

    // JUCE keeps noteOnTime private. A same-pitch retrigger reuses the voice
    // without calling startVoice, so track our own recency for stealing.
    void markVoiceStartOrder(juce::SynthesiserVoice* voice) noexcept;

    template <typename FloatType>
    void renderVoicesImpl(juce::AudioBuffer<FloatType>& outputAudio, int startSample, int numSamples) noexcept;

    double currentPlaybackSampleRate = 0.0;
    int minimumSubBlockSize = 1;
    bool subBlockSubdivisionIsStrict = true;
    bool noteStealing = true;
    bool pedalAcousticsEnabled = false;
    std::atomic<int> activeVoiceLimit { devpiano::audio::kDefaultPianoVoiceCount };
    std::array<std::uint64_t, 128> voiceStartOrder {};
    std::uint64_t voiceStartSequence = 0;

    std::array<int, 17> lastSustainControllerValues {};
    std::array<SoftPedalState, 17> softPedalByChannel {};
    std::array<bool, 17> sustainPedalByChannel {};
    std::array<bool, 17> sostenutoPedalByChannel {};
    PianoPedalAcoustics pedalAcoustics;
    // 总线持有琴盖延迟线（4x4096 采样）与完整模态状态，堆上创建避免
    // AudioEngine 内联占用；引用保持既有调用点，生命周期与合成器一致。
    std::unique_ptr<PianoWholeBodyBus> wholeBodyBusStorage;
    PianoWholeBodyBus& wholeBodyBus;
    // 3-channel input scratch: dry L/R and wet body/sympathetic drive.
    juce::AudioBuffer<float> busScratch { 3, 2048 };
};

} // namespace devpiano::audio
