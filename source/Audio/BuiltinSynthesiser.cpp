#include "Audio/BuiltinSynthesiser.h"
#include "Audio/PianoSynthVoice.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace devpiano::audio {

BuiltinSynthesiser::BuiltinSynthesiser()
    : wholeBodyBusStorage(std::make_unique<PianoWholeBodyBus>())
    , wholeBodyBus(*wholeBodyBusStorage) {
    setMinimumRenderingSubdivisionSize(1, true);
    for (auto& pitchWheel : lastPitchWheelValues) {
        pitchWheel = 0x2000;
    }
}

void BuiltinSynthesiser::clearVoices() {
    allNotesOff(0, false);
    voices.clear();
    voiceStartOrder = {};
    voiceStartSequence = 0;
}

int BuiltinSynthesiser::getNumVoices() const noexcept {
    return voices.size();
}

juce::SynthesiserVoice* BuiltinSynthesiser::getVoice(int index) const noexcept {
    return (index >= 0 && index < voices.size()) ? voices[index] : nullptr;
}

juce::SynthesiserVoice* BuiltinSynthesiser::addVoice(juce::SynthesiserVoice* newVoice) {
    if (newVoice != nullptr) {
        if (currentPlaybackSampleRate > 0.0) {
            newVoice->setCurrentPlaybackSampleRate(currentPlaybackSampleRate);
        }
        if (auto* pianoVoice = dynamic_cast<PianoSynthVoice*>(newVoice)) {
            pianoVoice->setWholeBodyBus(&wholeBodyBus);
        }
        return voices.add(newVoice);
    }
    return nullptr;
}

void BuiltinSynthesiser::removeVoice(int index) {
    voices.remove(index);
}

void BuiltinSynthesiser::clearSounds() {
    sounds.clear();
}

int BuiltinSynthesiser::getNumSounds() const noexcept {
    return sounds.size();
}

juce::SynthesiserSound::Ptr BuiltinSynthesiser::getSound(int index) const noexcept {
    return (index >= 0 && index < sounds.size()) ? sounds[index] : nullptr;
}

juce::SynthesiserSound* BuiltinSynthesiser::addSound(const juce::SynthesiserSound::Ptr& newSound) {
    return sounds.add(newSound);
}

void BuiltinSynthesiser::removeSound(int index) {
    sounds.remove(index);
}

void BuiltinSynthesiser::setCurrentPlaybackSampleRate(double newRate) {
    if (std::abs(currentPlaybackSampleRate - newRate) > 1e-6) {
        allNotesOff(0, false);
        currentPlaybackSampleRate = newRate;
        for (auto* voice : voices) {
            if (voice != nullptr) {
                voice->setCurrentPlaybackSampleRate(newRate);
            }
        }
        pedalAcoustics.prepare(newRate);
        wholeBodyBus.prepare(newRate);
    }
}

double BuiltinSynthesiser::getSampleRate() const noexcept {
    return currentPlaybackSampleRate;
}

void BuiltinSynthesiser::setMinimumRenderingSubdivisionSize(int numSamples, bool shouldBeStrict) noexcept {
    jassert(numSamples > 0);
    minimumSubBlockSize = (numSamples > 0) ? numSamples : 1;
    subBlockSubdivisionIsStrict = shouldBeStrict;
}

void BuiltinSynthesiser::setNoteStealingEnabled(bool shouldSteal) noexcept {
    noteStealing = shouldSteal;
}

bool BuiltinSynthesiser::isNoteStealingEnabled() const noexcept {
    return noteStealing;
}

void BuiltinSynthesiser::setActiveVoiceLimit(int voiceLimit) noexcept {
    const auto count = std::clamp(voiceLimit, 1, std::max(1, getNumVoices()));
    activeVoiceLimit.store(count, std::memory_order_relaxed);
}

int BuiltinSynthesiser::getActiveVoiceLimit() const noexcept {
    return activeVoiceLimit.load(std::memory_order_relaxed);
}

void BuiltinSynthesiser::renderNextBlock(juce::AudioBuffer<float>& outputAudio, const juce::MidiBuffer& inputMidi,
                                         int startSample, int numSamples) {
    processNextBlock(outputAudio, inputMidi, startSample, numSamples);
}

void BuiltinSynthesiser::renderNextBlock(juce::AudioBuffer<double>& outputAudio, const juce::MidiBuffer& inputMidi,
                                         int startSample, int numSamples) {
    processNextBlock(outputAudio, inputMidi, startSample, numSamples);
}

template <typename FloatType>
void BuiltinSynthesiser::renderVoicesImpl(juce::AudioBuffer<FloatType>& outputAudio, int startSample,
                                          int numSamples) noexcept {
    // The whole-body bus is the only production path for piano voices, so it
    // must run regardless of the pedal-mechanical switch. The switch gates the
    // pedal whoosh/thump and shock excitation only.
    const auto scratchCapacity = busScratch.getNumSamples();
    for (auto offset = 0; offset < numSamples; offset += scratchCapacity) {
        const auto count = std::min(scratchCapacity, numSamples - offset);
        busScratch.clear();
        PianoBusInput input {
            busScratch.getWritePointer(0), busScratch.getWritePointer(1), busScratch.getWritePointer(2), count, false,
        };
        for (auto* voice : voices) {
            if (auto* pianoVoice = dynamic_cast<PianoSynthVoice*>(voice)) {
                pianoVoice->renderToBus(input, 0, count);
            } else if (voice != nullptr) {
                voice->renderNextBlock(outputAudio, startSample + offset, count);
            }
        }
        if (pedalAcousticsEnabled) {
            pedalAcoustics.renderToBus(input, count);
        }
        wholeBodyBus.render(input, outputAudio, startSample + offset, count);
    }
}

void BuiltinSynthesiser::renderVoices(juce::AudioBuffer<float>& buffer, int startSample, int numSamples) {
    renderVoicesImpl(buffer, startSample, numSamples);
}

void BuiltinSynthesiser::renderVoices(juce::AudioBuffer<double>& buffer, int startSample, int numSamples) {
    renderVoicesImpl(buffer, startSample, numSamples);
}

template <typename FloatType>
void BuiltinSynthesiser::processNextBlock(juce::AudioBuffer<FloatType>& outputAudio, const juce::MidiBuffer& midiData,
                                          int startSample, int numSamples) {
    if (numSamples <= 0) {
        for (auto it = midiData.findNextSamplePosition(startSample); it != midiData.cend(); ++it) {
            const auto metadata = *it;
            if (metadata.samplePosition > startSample) {
                break;
            }
            handleMidiMetadata(metadata);
        }
        return;
    }

    const int targetChannels = outputAudio.getNumChannels();
    const int blockEndSample = startSample + numSamples;
    auto midiIterator = midiData.findNextSamplePosition(startSample);
    bool firstEvent = true;

    for (; numSamples > 0; ++midiIterator) {
        if (midiIterator == midiData.cend()) {
            if (targetChannels > 0) {
                renderVoices(outputAudio, startSample, numSamples);
            }
            return;
        }

        const auto metadata = *midiIterator;
        const int samplesToNextMidiMessage = metadata.samplePosition - startSample;

        if (samplesToNextMidiMessage >= numSamples) {
            if (targetChannels > 0) {
                renderVoices(outputAudio, startSample, numSamples);
            }
            break;
        }

        if (samplesToNextMidiMessage < ((firstEvent && !subBlockSubdivisionIsStrict) ? 1 : minimumSubBlockSize)) {
            handleMidiMetadata(metadata);
            continue;
        }

        firstEvent = false;

        if (targetChannels > 0 && samplesToNextMidiMessage > 0) {
            renderVoices(outputAudio, startSample, samplesToNextMidiMessage);
        }

        handleMidiMetadata(metadata);
        startSample += samplesToNextMidiMessage;
        numSamples -= samplesToNextMidiMessage;
    }

    for (; midiIterator != midiData.cend(); ++midiIterator) {
        const auto metadata = *midiIterator;
        if (metadata.samplePosition > blockEndSample) {
            break;
        }
        handleMidiMetadata(metadata);
    }
}

void BuiltinSynthesiser::handleMidiMetadata(const juce::MidiMessageMetadata& metadata) noexcept {
    dispatchRawMidi(metadata.data, metadata.numBytes);
}

void BuiltinSynthesiser::handleMidiEvent(const juce::MidiMessage& m) {
    dispatchRawMidi(m.getRawData(), m.getRawDataSize());
}

void BuiltinSynthesiser::dispatchRawMidi(const uint8_t* data, int numBytes) noexcept {
    if (data == nullptr || numBytes < 1 || numBytes > 3) {
        return;
    }

    const uint8_t status = data[0];
    if (status < 0x80 || status >= 0xF0) {
        return;
    }

    const int channel = (status & 0x0F) + 1;
    const auto messageType = static_cast<uint8_t>(status & 0xF0);

    switch (messageType) {
    case 0x80: {
        if (numBytes >= 3) {
            const int note = data[1] & 0x7F;
            const float velocity = static_cast<float>(data[2] & 0x7F) / 127.0f;
            noteOff(channel, note, velocity, true);
        }
        break;
    }
    case 0x90: {
        if (numBytes >= 3) {
            const int note = data[1] & 0x7F;
            const int velByte = data[2] & 0x7F;
            if (velByte == 0) {
                noteOff(channel, note, 0.0f, true);
            } else {
                const float velocity = static_cast<float>(velByte) / 127.0f;
                noteOn(channel, note, velocity);
            }
        }
        break;
    }
    case 0xA0: {
        if (numBytes >= 3) {
            const int note = data[1] & 0x7F;
            const int pressure = data[2] & 0x7F;
            handleAftertouch(channel, note, pressure);
        }
        break;
    }
    case 0xB0: {
        if (numBytes >= 3) {
            const int controllerNumber = data[1] & 0x7F;
            const int controllerValue = data[2] & 0x7F;
            handleController(channel, controllerNumber, controllerValue);
        }
        break;
    }
    case 0xC0: {
        if (numBytes >= 2) {
            const int programNumber = data[1] & 0x7F;
            handleProgramChange(channel, programNumber);
        }
        break;
    }
    case 0xD0: {
        if (numBytes >= 2) {
            const int channelPressureValue = data[1] & 0x7F;
            handleChannelPressure(channel, channelPressureValue);
        }
        break;
    }
    case 0xE0: {
        if (numBytes >= 3) {
            const int lsb = data[1] & 0x7F;
            const int msb = data[2] & 0x7F;
            const int wheelValue = (lsb & 0x7F) | ((msb & 0x7F) << 7);
            if (channel >= 1 && channel <= 16) {
                lastPitchWheelValues[channel - 1] = wheelValue;
            }
            handlePitchWheel(channel, wheelValue);
        }
        break;
    }
    default:
        break;
    }
}

void BuiltinSynthesiser::noteOn(int midiChannel, int midiNoteNumber, float velocity) {
    if (midiChannel < 1 || midiChannel > 16) {
        return;
    }
    if (velocity <= 0.0f) {
        noteOff(midiChannel, midiNoteNumber, 0.0f, true);
        return;
    }
    wholeBodyBus.setSustainPedal(anySustainDown());
    // 同一次 noteOn 内每个 voice 至多重击一次：多层 sound 需要各自的 voice，
    // 不能把同一个 Piano voice 重复重击。
    std::array<PianoSynthVoice*, 16> retriggeredVoices {};
    auto retriggeredCount = std::size_t { 0 };
    for (auto* sound : sounds) {
        if (sound != nullptr && sound->appliesToNote(midiNoteNumber) && sound->appliesToChannel(midiChannel)) {
            // 45-1: 同音且按键仍按下时复用该 voice 重新击弦，不先释放再分配。
            // 只扫描 active limit 内槽位；超出上限的旧音符只自然排空，不参与新分配。
            auto* retriggerVoice = static_cast<PianoSynthVoice*>(nullptr);
            const auto limit = std::clamp(activeVoiceLimit.load(std::memory_order_relaxed), 0, getNumVoices());
            for (auto index = 0; index < limit; ++index) {
                auto* voice = voices[index];
                if (voice == nullptr || voice->getCurrentlyPlayingNote() != midiNoteNumber
                    || !voice->isPlayingChannel(midiChannel) || !voice->canPlaySound(sound)) {
                    continue;
                }

                if (voice->isKeyDown()) {
                    auto* pianoVoice = dynamic_cast<PianoSynthVoice*>(voice);
                    if (pianoVoice != nullptr) {
                        auto alreadyRetriggered = false;
                        for (auto retriggerIndex = std::size_t { 0 }; retriggerIndex < retriggeredCount;
                             ++retriggerIndex) {
                            if (retriggeredVoices[retriggerIndex] == pianoVoice) {
                                alreadyRetriggered = true;
                                break;
                            }
                        }
                        if (alreadyRetriggered) {
                            continue;
                        }
                        if (retriggerVoice == nullptr) {
                            retriggerVoice = pianoVoice;
                            continue;
                        }
                    }
                }
                stopVoice(voice, 1.0f, true);
            }

            if (retriggerVoice != nullptr) {
                const auto sustainDown = sustainPedalByChannel[static_cast<std::size_t>(midiChannel)];
                applySoftPedalToVoice(retriggerVoice, midiChannel);
                retriggerVoice->retriggerNote(velocity);
                retriggerVoice->setSustainPedalDown(sustainDown);
                markVoiceStartOrder(retriggerVoice);
                if (retriggeredCount < retriggeredVoices.size()) {
                    retriggeredVoices[retriggeredCount++] = retriggerVoice;
                }
                continue;
            }

            auto* voice = findFreeVoice(sound, midiChannel, midiNoteNumber, noteStealing);
            if (voice != nullptr) {
                applySoftPedalToVoice(voice, midiChannel);
                startVoice(voice, sound, midiChannel, midiNoteNumber, velocity);
                markVoiceStartOrder(voice);
                const auto sustainDown = sustainPedalByChannel[static_cast<std::size_t>(midiChannel)];
                voice->setSustainPedalDown(sustainDown);
            }
        }
    }
}

void BuiltinSynthesiser::noteOff(int midiChannel, int midiNoteNumber, float velocity, bool allowTailOff) {
    for (auto* voice : voices) {
        if (voice != nullptr && voice->getCurrentlyPlayingNote() == midiNoteNumber
            && voice->isPlayingChannel(midiChannel)) {
            // 已经松键的尾音由首次 NoteOff 启动释放；重复 NoteOff 不得重新触发
            // ADSR 或 damper 瞬态。allowTailOff=false 的硬停仍必须执行。
            if (!voice->isKeyDown() && allowTailOff) {
                continue;
            }
            voice->setKeyDown(false);
            if (!voice->isSustainPedalDown() && !voice->isSostenutoPedalDown()) {
                stopVoice(voice, velocity, allowTailOff);
            }
        }
    }
}

void BuiltinSynthesiser::allNotesOff(int midiChannel, bool allowTailOff) {
    allNotesOffInternal(midiChannel, allowTailOff, false);
}

void BuiltinSynthesiser::allNotesOffInternal(int midiChannel, bool allowTailOff, bool preservePedalState) noexcept {
    if (!preservePedalState) {
        clearSustainState(midiChannel);
        if (midiChannel <= 0) {
            sostenutoPedalByChannel.fill(false);
        } else if (midiChannel <= 16) {
            sostenutoPedalByChannel[static_cast<std::size_t>(midiChannel)] = false;
        }
        wholeBodyBus.setSustainPedal(anySustainDown());
    }

    for (auto* voice : voices) {
        if (voice == nullptr || (midiChannel > 0 && !voice->isPlayingChannel(midiChannel))) {
            continue;
        }
        voice->setKeyDown(false);
        if (!preservePedalState) {
            voice->setSustainPedalDown(false);
            voice->setSostenutoPedalDown(false);
            voice->stopNote(1.0f, allowTailOff);
        } else if (!voice->isSustainPedalDown() && !voice->isSostenutoPedalDown()) {
            stopVoice(voice, 1.0f, allowTailOff);
        }
    }

    if (!allowTailOff) {
        auto otherVoiceActive = false;
        for (auto* voice : voices) {
            if (voice != nullptr && voice->isVoiceActive()
                && (midiChannel <= 0 || !voice->isPlayingChannel(midiChannel))) {
                otherVoiceActive = true;
                break;
            }
        }
        if (midiChannel <= 0 || (!otherVoiceActive && !anySustainDown())) {
            wholeBodyBus.reset();
            pedalAcoustics.reset();
        }
    }
}

void BuiltinSynthesiser::handlePitchWheel(int midiChannel, int wheelValue) {
    if (midiChannel >= 1 && midiChannel <= 16) {
        lastPitchWheelValues[midiChannel - 1] = wheelValue;
    }
    for (auto* voice : voices) {
        if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
            voice->pitchWheelMoved(wheelValue);
        }
    }
}

void BuiltinSynthesiser::handleController(int midiChannel, int controllerNumber, int controllerValue) {
    switch (controllerNumber) {
    case 64:
        applySustainPedal(midiChannel, controllerValue);
        return;
    case 66:
        handleSostenutoPedal(midiChannel, controllerValue >= 64);
        break;
    case 67: {
        const bool isDown = (controllerValue >= 64);
        const float amount = isDown ? juce::jlimit(0.0f, 1.0f, static_cast<float>(controllerValue) / 127.0f) : 0.0f;
        setSoftPedalInternal(midiChannel, isDown, amount);
        for (auto* voice : voices) {
            if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
                voice->controllerMoved(67, controllerValue);
            }
        }
        return;
    }
    case 120:
        setSoftPedalInternal(midiChannel, false, 0.0f);
        allNotesOffInternal(midiChannel, false, false);
        return;
    case 121: {
        handleSustainPedal(midiChannel, false);
        handleSostenutoPedal(midiChannel, false);
        if (midiChannel <= 0) {
            resetSoftPedalState();
        } else if (midiChannel <= 16) {
            softPedalByChannel[static_cast<std::size_t>(midiChannel)] = {};
        }
        for (auto* voice : voices) {
            if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
                voice->controllerMoved(67, 0);
            }
        }
        break;
    }
    case 123:
        allNotesOffInternal(midiChannel, true, true);
        return;
    default:
        break;
    }

    for (auto* voice : voices) {
        if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
            voice->controllerMoved(controllerNumber, controllerValue);
        }
    }
}

void BuiltinSynthesiser::controller(int midiChannel, int controllerNumber, int controllerValue) {
    handleController(midiChannel, controllerNumber, controllerValue);
}

void BuiltinSynthesiser::handleSoftPedal(int midiChannel, bool isDown) {
    const float amount = isDown ? 1.0f : 0.0f;
    setSoftPedalInternal(midiChannel, isDown, amount);
    const int ccVal = isDown ? 127 : 0;
    for (auto* voice : voices) {
        if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
            voice->controllerMoved(67, ccVal);
        }
    }
}

namespace {
[[nodiscard]] float sustainVelocity(int previousValue, int controllerValue) noexcept {
    const auto delta = static_cast<float>(std::abs(controllerValue - previousValue));
    return juce::jlimit(0.2f, 1.0f, delta / 127.0f);
}
} // namespace

void BuiltinSynthesiser::applySustainPedal(int midiChannel, int controllerValue) noexcept {
    if (midiChannel > 16) {
        return;
    }

    const auto isDown = controllerValue >= 64;
    if (midiChannel <= 0) {
        const auto wasDown = anySustainDown();
        auto maxDelta = 0.0f;
        for (int ch = 1; ch <= 16; ++ch) {
            const auto index = static_cast<std::size_t>(ch);
            const auto delta = static_cast<float>(std::abs(controllerValue - lastSustainControllerValues[index]));
            maxDelta = std::max(maxDelta, delta / 127.0f);
            sustainPedalByChannel[index] = isDown;
            lastSustainControllerValues[index] = controllerValue;
            updateVoiceSustainForChannel(ch, controllerValue);
        }
        if (pedalAcousticsEnabled) {
            wholeBodyBus.setSustainPedal(anySustainDown());
            if (anySustainDown() != wasDown) {
                const auto edgeVelocity = juce::jlimit(0.2f, 1.0f, maxDelta);
                pedalAcoustics.onSustainEdge(isDown, edgeVelocity);
                if (isDown) {
                    wholeBodyBus.triggerPedalShock(edgeVelocity * pedalAcoustics.getPedalNoiseLevel());
                }
            }
        }
        return;
    }

    const auto index = static_cast<std::size_t>(midiChannel);
    const auto wasDown = anySustainDown();
    const auto previousValue = lastSustainControllerValues[index];
    sustainPedalByChannel[index] = isDown;
    lastSustainControllerValues[index] = controllerValue;
    updateVoiceSustainForChannel(midiChannel, controllerValue);
    if (pedalAcousticsEnabled) {
        wholeBodyBus.setSustainPedal(anySustainDown());
        if (anySustainDown() != wasDown) {
            const auto edgeVelocity = sustainVelocity(previousValue, controllerValue);
            pedalAcoustics.onSustainEdge(isDown, edgeVelocity);
            if (isDown) {
                wholeBodyBus.triggerPedalShock(edgeVelocity * pedalAcoustics.getPedalNoiseLevel());
            }
        }
    }
}

void BuiltinSynthesiser::updateVoiceSustainForChannel(int midiChannel, int controllerValue) noexcept {
    const auto isDown = controllerValue >= 64;
    for (auto* voice : voices) {
        if (voice == nullptr || !voice->isPlayingChannel(midiChannel)) {
            continue;
        }
        if (isDown) {
            if (voice->isKeyDown() || voice->isSostenutoPedalDown()) {
                voice->setSustainPedalDown(true);
            }
        } else {
            voice->setSustainPedalDown(false);
        }
        voice->controllerMoved(64, controllerValue);
        if (!isDown && !voice->isKeyDown() && !voice->isSostenutoPedalDown()) {
            stopVoice(voice, 1.0f, true);
        }
    }
}

void BuiltinSynthesiser::handleSustainPedal(int midiChannel, bool isDown) {
    applySustainPedal(midiChannel, isDown ? 127 : 0);
}

bool BuiltinSynthesiser::anySustainDown() const noexcept {
    for (std::size_t ch = 1; ch <= 16; ++ch) {
        if (sustainPedalByChannel[ch]) {
            return true;
        }
    }
    return false;
}

void BuiltinSynthesiser::clearSustainState(int midiChannel) noexcept {
    if (midiChannel <= 0) {
        sustainPedalByChannel.fill(false);
        lastSustainControllerValues.fill(0);
        return;
    }
    if (midiChannel <= 16) {
        const auto index = static_cast<std::size_t>(midiChannel);
        sustainPedalByChannel[index] = false;
        lastSustainControllerValues[index] = 0;
    }
}

void BuiltinSynthesiser::handleSostenutoPedal(int midiChannel, bool isDown) {
    if (midiChannel <= 0) {
        for (std::size_t ch = 1; ch <= 16; ++ch) {
            handleSostenutoPedal(static_cast<int>(ch), isDown);
        }
        return;
    }

    if (midiChannel > 16) {
        return;
    }

    auto& wasDown = sostenutoPedalByChannel[static_cast<std::size_t>(midiChannel)];
    if (wasDown == isDown) {
        return;
    }
    wasDown = isDown;

    for (auto* voice : voices) {
        if (voice != nullptr && voice->isPlayingChannel(midiChannel)) {
            if (isDown) {
                if (voice->isKeyDown()) {
                    voice->setSostenutoPedalDown(true);
                }
            } else {
                if (voice->isSostenutoPedalDown()) {
                    voice->setSostenutoPedalDown(false);
                    if (!voice->isKeyDown() && !voice->isSustainPedalDown()) {
                        stopVoice(voice, 1.0f, true);
                    }
                }
            }
        }
    }
}

void BuiltinSynthesiser::handleAftertouch(int midiChannel, int midiNoteNumber, int aftertouchValue) {
    for (auto* voice : voices) {
        if (voice != nullptr && voice->getCurrentlyPlayingNote() == midiNoteNumber
            && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
            voice->aftertouchChanged(aftertouchValue);
        }
    }
}

void BuiltinSynthesiser::handleChannelPressure(int midiChannel, int channelPressureValue) {
    for (auto* voice : voices) {
        if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
            voice->channelPressureChanged(channelPressureValue);
        }
    }
}

void BuiltinSynthesiser::handleProgramChange([[maybe_unused]] int midiChannel, [[maybe_unused]] int programNumber) {
}

void BuiltinSynthesiser::markVoiceStartOrder(juce::SynthesiserVoice* voice) noexcept {
    if (voice == nullptr) {
        return;
    }
    const auto index = voices.indexOf(voice);
    if (index >= 0 && static_cast<std::size_t>(index) < voiceStartOrder.size()) {
        voiceStartOrder[static_cast<std::size_t>(index)] = ++voiceStartSequence;
    }
}

juce::SynthesiserVoice* BuiltinSynthesiser::findFreeVoice(juce::SynthesiserSound* soundToPlay, int midiChannel,
                                                          int midiNoteNumber, bool stealIfNoneAvailable) const {
    const auto limit = std::clamp(activeVoiceLimit.load(std::memory_order_relaxed), 0, getNumVoices());
    for (auto index = 0; index < limit; ++index) {
        auto* voice = voices[index];
        if (voice != nullptr && !voice->isVoiceActive() && voice->canPlaySound(soundToPlay)) {
            return voice;
        }
    }

    if (stealIfNoneAvailable) {
        return findVoiceToSteal(soundToPlay, midiChannel, midiNoteNumber);
    }

    return nullptr;
}

juce::SynthesiserVoice* BuiltinSynthesiser::findVoiceToSteal(juce::SynthesiserSound* soundToPlay, int /*midiChannel*/,
                                                             int midiNoteNumber) const {
    if (voices.isEmpty()) {
        return nullptr;
    }

    juce::SynthesiserVoice* low = nullptr;
    juce::SynthesiserVoice* top = nullptr;

    constexpr std::size_t kMaxCandidateVoices = 128;
    struct CandidateVoice {
        juce::SynthesiserVoice* voice = nullptr;
        std::uint64_t startOrder = 0;
    };
    std::array<CandidateVoice, kMaxCandidateVoices> usableVoices {};
    std::size_t usableCount = 0;
    const auto limit = std::clamp(activeVoiceLimit.load(std::memory_order_relaxed), 0, getNumVoices());

    for (auto index = 0; index < limit; ++index) {
        auto* voice = voices[index];
        if (voice != nullptr && voice->canPlaySound(soundToPlay)) {
            if (usableCount < kMaxCandidateVoices) {
                const auto order = static_cast<std::size_t>(index) < voiceStartOrder.size()
                    ? voiceStartOrder[static_cast<std::size_t>(index)]
                    : 0;
                usableVoices[usableCount++] = { voice, order };
            }

            if (!voice->isPlayingButReleased()) {
                const auto note = voice->getCurrentlyPlayingNote();
                if (low == nullptr || note < low->getCurrentlyPlayingNote()) {
                    low = voice;
                }
                if (top == nullptr || note > top->getCurrentlyPlayingNote()) {
                    top = voice;
                }
            }
        }
    }

    if (usableCount == 0) {
        return nullptr;
    }

    std::sort(usableVoices.begin(), usableVoices.begin() + static_cast<std::ptrdiff_t>(usableCount),
              [](const CandidateVoice& a, const CandidateVoice& b) noexcept { return a.startOrder < b.startOrder; });

    if (top == low) {
        top = nullptr;
    }

    for (std::size_t i = 0; i < usableCount; ++i) {
        auto* voice = usableVoices[i].voice;
        if (voice->getCurrentlyPlayingNote() == midiNoteNumber) {
            return voice;
        }
    }

    for (std::size_t i = 0; i < usableCount; ++i) {
        auto* voice = usableVoices[i].voice;
        if (voice != low && voice != top && voice->isPlayingButReleased()) {
            return voice;
        }
    }

    for (std::size_t i = 0; i < usableCount; ++i) {
        auto* voice = usableVoices[i].voice;
        if (voice != low && voice != top && !voice->isKeyDown()) {
            return voice;
        }
    }

    for (std::size_t i = 0; i < usableCount; ++i) {
        auto* voice = usableVoices[i].voice;
        if (voice != low && voice != top) {
            return voice;
        }
    }

    if (top != nullptr) {
        return top;
    }

    return low;
}

void BuiltinSynthesiser::setPedalAcousticsEnabled(bool enabled) noexcept {
    pedalAcousticsEnabled = enabled;
    if (!enabled) {
        // The whole-body bus keeps running; only the mechanical pedal owner is
        // flushed so a disabled switch cannot truncate piano tail energy.
        pedalAcoustics.reset();
    } else if (currentPlaybackSampleRate > 0.0) {
        pedalAcoustics.prepare(currentPlaybackSampleRate);
        wholeBodyBus.setSustainPedal(anySustainDown());
    }
}

void BuiltinSynthesiser::setPedalNoiseLevel(float level) noexcept {
    pedalAcoustics.setPedalNoiseLevel(level);
}

void BuiltinSynthesiser::setWholeBodyLidPosition(LidPosition position) noexcept {
    wholeBodyBus.setLidPosition(position);
}

void BuiltinSynthesiser::setWholeBodySoundPerspective(SoundPerspective perspective) noexcept {
    wholeBodyBus.setSoundPerspective(perspective);
}

void BuiltinSynthesiser::setSoftPedal(int midiChannel, bool isDown, float amount) noexcept {
    setSoftPedalInternal(midiChannel, isDown, amount);
    const auto ccVal = isDown ? juce::jlimit(64, 127, static_cast<int>(std::round(amount * 127.0f))) : 0;
    for (auto* voice : voices) {
        if (voice != nullptr && (midiChannel <= 0 || voice->isPlayingChannel(midiChannel))) {
            voice->controllerMoved(67, ccVal);
        }
    }
}

void BuiltinSynthesiser::resetSoftPedalState() noexcept {
    softPedalByChannel.fill({});
}

void BuiltinSynthesiser::setSoftPedalInternal(int midiChannel, bool isDown, float amount) noexcept {
    const auto clampedAmount = isDown ? juce::jlimit(0.0f, 1.0f, amount) : 0.0f;
    if (midiChannel <= 0) {
        for (std::size_t ch = 1; ch <= 16; ++ch) {
            softPedalByChannel[ch] = { isDown, clampedAmount };
        }
    } else if (midiChannel <= 16) {
        softPedalByChannel[static_cast<std::size_t>(midiChannel)] = { isDown, clampedAmount };
    }
}

void BuiltinSynthesiser::applySoftPedalToVoice(juce::SynthesiserVoice* voice, int midiChannel) noexcept {
    if (auto* pianoVoice = dynamic_cast<PianoSynthVoice*>(voice)) {
        const auto ch = (midiChannel >= 1 && midiChannel <= 16) ? static_cast<std::size_t>(midiChannel) : 1;
        const auto& state = softPedalByChannel[ch];
        pianoVoice->setSoftPedalDown(state.isDown, state.amount);
    }
}

template void BuiltinSynthesiser::processNextBlock<float>(juce::AudioBuffer<float>&, const juce::MidiBuffer&, int, int);
template void BuiltinSynthesiser::processNextBlock<double>(juce::AudioBuffer<double>&, const juce::MidiBuffer&, int,
                                                           int);

} // namespace devpiano::audio
