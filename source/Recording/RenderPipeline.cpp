#include "Recording/RenderPipeline.h"

#include "Audio/OrderedMidi.h"
#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Audio/PianoSynthVoice.h"
#include "Audio/SineSynthVoice.h"
#include "Audio/TemperamentEngine.h"
#include "Recording/RecordingEngine.h"
#include "Recording/TimelineValidation.h"

#include <algorithm>
#include <cmath>

namespace devpiano::recording {
namespace {

[[nodiscard]] double clampAcousticValue(devpiano::audio::PianoAcousticId id, double value) {
    return devpiano::audio::clampPianoAcousticValue(devpiano::audio::pianoAcousticDescriptor(id), value);
}

} // namespace

bool isAcousticSnapshotValid(const devpiano::audio::AcousticSnapshot& acoustic) noexcept {
    return std::isfinite(acoustic.masterGain) && std::isfinite(acoustic.referencePitchA4)
        && acoustic.referencePitchA4 > 0.0 && std::isfinite(acoustic.adsr.attack) && std::isfinite(acoustic.adsr.decay)
        && std::isfinite(acoustic.adsr.sustain) && std::isfinite(acoustic.adsr.release)
        && std::isfinite(acoustic.brightness) && std::isfinite(acoustic.hammerHardness)
        && devpiano::audio::isValidHammerVoicing(acoustic.hammerVoicing) && std::isfinite(acoustic.resonance)
        && std::isfinite(acoustic.reverbWet) && std::isfinite(acoustic.pedalNoiseLevel)
        && std::isfinite(acoustic.feltAgeingAmount) && std::isfinite(acoustic.duplexResonance)
        && std::isfinite(acoustic.layers.pianoGain) && std::isfinite(acoustic.layers.pluginGain);
}

bool hasUsableRenderOptions(const devpiano::exporting::WavExportOptions& options) noexcept {
    return isSupportedTimelineSampleRate(options.sampleRate) && options.numChannels > 0 && options.blockSize > 0
        && options.bitsPerSample > 0 && std::isfinite(options.layers.pianoGain)
        && std::isfinite(options.layers.pluginGain) && devpiano::audio::isValidHammerVoicing(options.hammerVoicing)
        && std::isfinite(options.tailSeconds) && options.tailSeconds >= devpiano::exporting::kMinWavTailSeconds
        && options.tailSeconds <= devpiano::exporting::kMaxWavTailSeconds;
}

std::optional<RenderTimeline> prepareRenderTimeline(const RecordingTake& take, double targetSampleRate,
                                                    double tailSeconds) {
    if (!isSupportedTimelineSampleRate(take.sampleRate) || !isSupportedTimelineSampleRate(targetSampleRate)
        || take.lengthSamples < 0 || !std::isfinite(tailSeconds) || tailSeconds < 0.0) {
        return std::nullopt;
    }

    for (const auto& preset : take.presets) {
        if (!isAcousticSnapshotValid(preset.acoustic)) {
            return std::nullopt;
        }
    }

    const auto ratio = targetSampleRate / take.sampleRate;
    const auto scaledLength = checkedScaleSamples(take.lengthSamples, ratio);
    const auto tailSamples = checkedSampleCount(std::ceil(tailSeconds * targetSampleRate));
    if (!scaledLength.has_value() || !tailSamples.has_value()) {
        return std::nullopt;
    }

    auto lastTimestamp = std::int64_t { -1 };
    for (const auto& event : take.events) {
        if (event.timestampSamples < 0 || event.timestampSamples > take.lengthSamples) {
            return std::nullopt;
        }
        if (event.type == PerformanceEventType::presetChange) {
            if (event.presetId >= take.presets.size()) {
                return std::nullopt;
            }
        }
        lastTimestamp = std::max(lastTimestamp, event.timestampSamples);
    }
    auto takeLength = *scaledLength;
    if (lastTimestamp >= 0) {
        const auto scaled = checkedScaleSamples(lastTimestamp, ratio);
        const auto eventEnd = scaled.has_value() ? checkedAddSamples(*scaled, 1) : std::nullopt;
        if (!eventEnd.has_value()) {
            return std::nullopt;
        }
        takeLength = std::max(takeLength, *eventEnd);
    }

    const auto totalSamples = checkedAddSamples(takeLength, *tailSamples);
    if (!totalSamples.has_value()) {
        return std::nullopt;
    }

    RenderTimeline timeline;
    timeline.takeLengthSamples = takeLength;
    timeline.totalSamples = std::max<std::int64_t>(1, *totalSamples);
    timeline.presets = take.presets;
    timeline.events.reserve(take.events.size());
    for (const auto& event : take.events) {
        RenderEvent renderEvent;
        renderEvent.type = event.type;
        renderEvent.presetId = event.presetId;
        renderEvent.timestampSamples
            = checkedScaleSamples(event.timestampSamples, ratio).value_or(event.timestampSamples);
        if (event.type == PerformanceEventType::midi) {
            renderEvent.message = event.message;
            renderEvent.message.setTimeStamp(0.0);
        }
        timeline.events.push_back(std::move(renderEvent));
    }
    std::ranges::stable_sort(timeline.events, [](const auto& lhs, const auto& rhs) {
        if (lhs.timestampSamples != rhs.timestampSamples) {
            return lhs.timestampSamples < rhs.timestampSamples;
        }
        if (lhs.type != rhs.type) {
            return lhs.type == PerformanceEventType::presetChange;
        }
        return false;
    });
    return timeline;
}

void addPanicMidi(juce::MidiBuffer& midiBuffer, int sampleOffset) noexcept {
    for (auto channel = 1; channel <= 16; ++channel) {
        midiBuffer.addEvent(juce::MidiMessage::controllerEvent(channel, 64, 0), sampleOffset);
        midiBuffer.addEvent(juce::MidiMessage::controllerEvent(channel, 66, 0), sampleOffset);
        midiBuffer.addEvent(juce::MidiMessage::controllerEvent(channel, 67, 0), sampleOffset);
        midiBuffer.addEvent(juce::MidiMessage::controllerEvent(channel, 120, 0), sampleOffset);
        midiBuffer.addEvent(juce::MidiMessage::allNotesOff(channel), sampleOffset);
    }
}

void appendNormalTakeEndMidi(juce::MidiBuffer& midiBuffer, int sampleOffset,
                             devpiano::audio::PlaybackIdentityTracker& tracker) noexcept {
    tracker.appendActiveNoteOffs(midiBuffer, sampleOffset);
    for (auto channel = 1; channel <= 16; ++channel) {
        devpiano::audio::appendOrderedMidi(midiBuffer, juce::MidiMessage::controllerEvent(channel, 64, 0),
                                           sampleOffset);
        devpiano::audio::appendOrderedMidi(midiBuffer, juce::MidiMessage::controllerEvent(channel, 66, 0),
                                           sampleOffset);
        devpiano::audio::appendOrderedMidi(midiBuffer, juce::MidiMessage::controllerEvent(channel, 67, 0),
                                           sampleOffset);
    }
}

void applyAcousticSnapshotToBuiltin(devpiano::audio::BuiltinSynthesiser& pianoSynth,
                                    devpiano::audio::BuiltinSynthesiser& sineSynth,
                                    devpiano::audio::BuiltinSynthesiser*& activeSynth,
                                    devpiano::audio::RoomReverbEngine& roomReverb, float& currentMasterGain,
                                    const devpiano::audio::AcousticSnapshot& snapshot, bool applyPedalState) {
    auto* targetSynth = (!snapshot.layers.enabled && snapshot.builtinTone == devpiano::core::BuiltinTone::sine)
        ? &sineSynth
        : &pianoSynth;
    if (activeSynth != targetSynth) {
        if (activeSynth != nullptr) {
            activeSynth->allNotesOff(0, false);
        }
        if (targetSynth != nullptr) {
            targetSynth->allNotesOff(0, false);
        }
        activeSynth = targetSynth;
    }

    const auto clampedBrightness
        = static_cast<float>(clampAcousticValue(devpiano::audio::PianoAcousticId::brightness, snapshot.brightness));
    const auto clampedHardness = static_cast<float>(
        clampAcousticValue(devpiano::audio::PianoAcousticId::hammerHardness, snapshot.hammerHardness));
    const auto clampedResonance
        = static_cast<float>(clampAcousticValue(devpiano::audio::PianoAcousticId::resonance, snapshot.resonance));
    const auto duplex = static_cast<float>(
        clampAcousticValue(devpiano::audio::PianoAcousticId::duplexResonance, snapshot.duplexResonance));
    const auto lidPos = static_cast<PianoSynthVoice::LidPosition>(
        static_cast<int>(clampAcousticValue(devpiano::audio::PianoAcousticId::lidPosition, snapshot.lidPosition)));
    const auto refPitch
        = clampAcousticValue(devpiano::audio::PianoAcousticId::referencePitchA4, snapshot.referencePitchA4);
    const auto pedalNoise = static_cast<float>(
        clampAcousticValue(devpiano::audio::PianoAcousticId::pedalNoiseLevel, snapshot.pedalNoiseLevel));
    const auto feltAgeing = static_cast<float>(
        clampAcousticValue(devpiano::audio::PianoAcousticId::feltAgeingAmount, snapshot.feltAgeingAmount));

    for (int i = 0; i < pianoSynth.getNumVoices(); ++i) {
        if (auto* voice = dynamic_cast<PianoSynthVoice*>(pianoSynth.getVoice(i))) {
            voice->setPianoParameters(clampedBrightness, clampedHardness, clampedResonance);
            (void)voice->setHammerVoicing(snapshot.hammerVoicing);
            voice->setPianoTuning(snapshot.stretchTuningEnabled, duplex);
            voice->setTemperament(snapshot.temperament);
            voice->setReferencePitchA4(refPitch);
            voice->setFeltAgeingAmount(feltAgeing);
            voice->setAdsrParameters(snapshot.adsr);
        }
    }
    pianoSynth.setPedalNoiseLevel(pedalNoise);
    pianoSynth.setWholeBodyLidPosition(lidPos);
    pianoSynth.setWholeBodySoundPerspective(snapshot.soundPerspective);
    pianoSynth.setWholeBodyTuning(snapshot.temperament, refPitch, snapshot.stretchTuningEnabled);
    if (applyPedalState) {
        pianoSynth.setSoftPedal(0, snapshot.unaCorda, snapshot.unaCorda ? 1.0f : 0.0f);
    }

    for (int i = 0; i < sineSynth.getNumVoices(); ++i) {
        if (auto* sineVoice = dynamic_cast<SineSynthVoice*>(sineSynth.getVoice(i))) {
            sineVoice->setTemperament(snapshot.temperament);
            sineVoice->setReferencePitchA4(refPitch);
            sineVoice->setAdsrParameters(snapshot.adsr);
        }
    }

    roomReverb.setSpace(snapshot.reverbSpace);
    roomReverb.setWetLevel(snapshot.reverbWet);

    currentMasterGain = juce::jlimit(0.0f, 1.0f, snapshot.masterGain);
}

void applyAcousticSnapshotToReverbAndGain(devpiano::audio::RoomReverbEngine& roomReverb, float& currentMasterGain,
                                          const devpiano::audio::AcousticSnapshot& snapshot) {
    roomReverb.setSpace(snapshot.reverbSpace);
    roomReverb.setWetLevel(snapshot.reverbWet);
    currentMasterGain = juce::jlimit(0.0f, 1.0f, snapshot.masterGain);
}

void initialiseOfflinePianoSynth(devpiano::audio::BuiltinSynthesiser& pianoSynth,
                                 const devpiano::exporting::WavExportOptions& options, int voiceCount) {
    const auto activeVoiceLimit = devpiano::audio::clampPianoVoiceCount(voiceCount);
    pianoSynth.clearSounds();
    pianoSynth.clearVoices();
    pianoSynth.addSound(new PianoSynthSound());
    pianoSynth.setPedalAcousticsEnabled(true);
    for (auto index = 0; index < devpiano::audio::kPianoVoicePoolSize; ++index) {
        auto* voice = new PianoSynthVoice();
        voice->setVoiceIndex(index);
        voice->setAdsrParameters(options.adsr);
        voice->setPianoParameters(static_cast<float>(clampAcousticValue(devpiano::audio::PianoAcousticId::brightness,
                                                                        options.pianoBrightness)),
                                  static_cast<float>(clampAcousticValue(
                                      devpiano::audio::PianoAcousticId::hammerHardness, options.pianoHammerHardness)),
                                  static_cast<float>(clampAcousticValue(devpiano::audio::PianoAcousticId::resonance,
                                                                        options.pianoResonance)));
        (void)voice->setHammerVoicing(options.hammerVoicing);
        voice->setPianoTuning(options.stretchTuningEnabled,
                              static_cast<float>(clampAcousticValue(devpiano::audio::PianoAcousticId::duplexResonance,
                                                                    options.duplexResonance)));
        voice->setTemperament(options.temperament);
        voice->setReferencePitchA4(
            clampAcousticValue(devpiano::audio::PianoAcousticId::referencePitchA4, options.referencePitchA4));
        voice->setFeltAgeingAmount(static_cast<float>(
            clampAcousticValue(devpiano::audio::PianoAcousticId::feltAgeingAmount, options.feltAgeingAmount)));
        pianoSynth.addVoice(voice);
    }
    pianoSynth.setActiveVoiceLimit(activeVoiceLimit);
    pianoSynth.setCurrentPlaybackSampleRate(options.sampleRate);
    pianoSynth.setPedalNoiseLevel(static_cast<float>(
        clampAcousticValue(devpiano::audio::PianoAcousticId::pedalNoiseLevel, options.pedalNoiseLevel)));
    pianoSynth.setWholeBodyTuning(
        options.temperament,
        clampAcousticValue(devpiano::audio::PianoAcousticId::referencePitchA4, options.referencePitchA4),
        options.stretchTuningEnabled);
    pianoSynth.setWholeBodyLidPosition(static_cast<devpiano::audio::LidPosition>(
        static_cast<int>(clampAcousticValue(devpiano::audio::PianoAcousticId::lidPosition,
                                            static_cast<double>(static_cast<std::uint8_t>(options.lidPosition))))));
    pianoSynth.setWholeBodySoundPerspective(options.soundPerspective);
}

void initialiseOfflineSynths(devpiano::audio::BuiltinSynthesiser& pianoSynth,
                             devpiano::audio::BuiltinSynthesiser& sineSynth,
                             const devpiano::exporting::WavExportOptions& options, int pianoVoiceCount,
                             int sineVoiceCount) {
    initialiseOfflinePianoSynth(pianoSynth, options, pianoVoiceCount);

    sineSynth.clearSounds();
    sineSynth.clearVoices();
    sineSynth.addSound(new SineSynthSound());
    for (auto index = 0; index < sineVoiceCount; ++index) {
        auto* voice = new SineSynthVoice();
        voice->setAdsrParameters(options.adsr);
        voice->setTemperament(options.temperament);
        voice->setReferencePitchA4(options.referencePitchA4);
        sineSynth.addVoice(voice);
    }
    sineSynth.setCurrentPlaybackSampleRate(options.sampleRate);
}

} // namespace devpiano::recording
