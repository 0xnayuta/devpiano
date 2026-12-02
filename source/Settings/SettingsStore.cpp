#include "SettingsStore.h"
#include "Audio/HammerVoicingSerialization.h"
#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Settings/SettingsSerialization.h"

#include "Diagnostics/Log.h"

#include <cmath>

namespace {
const char* kSectionApp = "DevPiano";
const char* kKeyAudioXml = "audioDeviceXml";
const char* kKeySampleRate = "sampleRate";
const char* kKeyBufferSize = "bufferSize";
const char* kKeyPianoVoiceCount = "pianoVoiceCount";
const char* kKeyGain = "masterGain";
const char* kKeyA = "adsrAttack";
const char* kKeyD = "adsrDecay";
const char* kKeyS = "adsrSustain";
const char* kKeyR = "adsrRelease";
const char* kKeyBuiltinTone = "builtinTone";
const char* kKeyPluginSearchPath = "pluginSearchPath";
const char* kKeyLastPluginIdentifier = "lastPluginIdentifier";
const char* kKeyKnownPluginListXml = "knownPluginListXml";
const char* kKeyLastActivePresetId = "lastActivePresetId";
const char* kKeyLastMidiImportPath = "lastMidiImportPath";
const char* kKeyLastMidiExportPath = "lastMidiExportPath";
const char* kKeyRecentFiles = "recentFiles";
const char* kKeyMainWindowWidth = "mainWindowWidth";
const char* kKeyMainWindowHeight = "mainWindowHeight";
const char* kKeyColourMode = "keyboardColourMode";
const char* kKeyNoteDisplay = "keyboardNoteDisplay";
const char* kKeyFadeSpeed = "keyboardFadeSpeed";
const char* kKeyShowInstrumentFilter = "showInstrumentFilter";
const char* kKeyChannelMatrix = "channelMatrix";
const char* kKeyLanguageCode = "languageCode";
const char* kKeyCustomLabels = "customKeyLabels";
const char* kKeyCustomColours = "customKeyColours";
const char* kKeyKeySignature = "keySignature";
const char* kKeyMidiTranspose = "midiTranspose";
const char* kKeyKeyboardScrollX = "keyboardScrollX";
const char* kKeyPluginPanelExpanded = "pluginPanelExpanded";
const char* kKeyQwertyVisualizerExpanded = "qwertyVisualizerExpanded";
const char* kKeySustainPolicy = "sustainPolicy";
const char* kKeyMetronomeEnabled = "metronomeEnabled";
const char* kKeyMetronomeBpm = "metronomeBpm";
const char* kKeyMetronomeTimeSignature = "metronomeTimeSignature";
const char* kKeyMetronomeVolume = "metronomeVolume";
const char* kKeyMetronomeCountIn = "metronomeCountIn";
const char* kKeyCadenceDynamicsEnabled = "cadenceDynamicsEnabled";
const char* kKeyVelocityHumanizeAmount = "velocityHumanizeAmount";
const char* kKeyBaseVelocityBias = "baseVelocityBias";
const char* kKeyLayersEnabled = "layersEnabled";
const char* kKeyLayersPianoEnabled = "layersPianoEnabled";
const char* kKeyLayersPluginEnabled = "layersPluginEnabled";
const char* kKeyLayersPianoGain = "layersPianoGain";
const char* kKeyLayersPluginGain = "layersPluginGain";
const char* kKeyPartitionMode = "keyboardPartitionMode";

constexpr double kMinStoredSampleRate = 8000.0;
constexpr double kMaxStoredSampleRate = 384000.0;
constexpr int kMinStoredBufferSize = 16;
constexpr int kMaxStoredBufferSize = 8192;

[[nodiscard]] SettingsModel::PerformanceSettingsView makeDefaultPerformanceSettings() noexcept {
    return {};
}

using PianoAcousticId = devpiano::audio::PianoAcousticId;

[[nodiscard]] juce::String acousticSettingsKey(PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return { descriptor.settingsKey.data(), descriptor.settingsKey.size() };
}

[[nodiscard]] double readAcousticDouble(juce::PropertiesFile& file, PianoAcousticId id, double fallback) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return devpiano::audio::clampPianoAcousticValue(descriptor, file.getDoubleValue(acousticSettingsKey(id), fallback));
}

[[nodiscard]] int readAcousticEnum(juce::PropertiesFile& file, PianoAcousticId id, int fallback) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    return juce::jlimit(static_cast<int>(descriptor.minValue), static_cast<int>(descriptor.maxValue),
                        file.getIntValue(acousticSettingsKey(id), fallback));
}

[[nodiscard]] bool readAcousticBool(juce::PropertiesFile& file, PianoAcousticId id, bool fallback) {
    return file.getBoolValue(acousticSettingsKey(id), fallback);
}

void writeAcousticDouble(juce::PropertiesFile& file, PianoAcousticId id, double value) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    file.setValue(acousticSettingsKey(id), devpiano::audio::clampPianoAcousticValue(descriptor, value));
}

void writeAcousticEnum(juce::PropertiesFile& file, PianoAcousticId id, int value) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    file.setValue(acousticSettingsKey(id),
                  juce::jlimit(static_cast<int>(descriptor.minValue), static_cast<int>(descriptor.maxValue), value));
}

void writeAcousticBool(juce::PropertiesFile& file, PianoAcousticId id, bool value) {
    file.setValue(acousticSettingsKey(id), value);
}

void readPerformanceSettings(juce::PropertiesFile& file, SettingsModel& model) {
    auto hammerVoicing = devpiano::audio::kCalibratedHammerVoicing;
    if (const auto encoded = file.getValue(acousticSettingsKey(PianoAcousticId::hammerVoicing)); encoded.isNotEmpty()) {
        juce::var parsed;
        if (juce::JSON::parse(encoded, parsed).wasOk()) {
            auto candidate = hammerVoicing;
            if (devpiano::audio::hammerVoicingFromVar(parsed, candidate)) {
                hammerVoicing = candidate;
            }
        }
    }
    auto performance
        = SettingsModel::
            PerformanceSettingsView { .masterGain = static_cast<float>(file.getDoubleValue(kKeyGain, model.masterGain)),
                                      .adsrAttack = static_cast<float>(file.getDoubleValue(kKeyA, model.adsrAttack)),
                                      .adsrDecay = static_cast<float>(file.getDoubleValue(kKeyD, model.adsrDecay)),
                                      .adsrSustain = static_cast<float>(file.getDoubleValue(kKeyS, model.adsrSustain)),
                                      .adsrRelease = static_cast<float>(file.getDoubleValue(kKeyR, model.adsrRelease)),
                                      .builtinTone = static_cast<SettingsModel::BuiltinTone>(
                                          file.getIntValue(kKeyBuiltinTone, static_cast<int>(model.builtinTone))),
                                      .pianoBrightness = static_cast<float>(
                                          readAcousticDouble(file, PianoAcousticId::brightness, model.pianoBrightness)),
                                      .pianoHammerHardness = static_cast<float>(readAcousticDouble(
                                          file, PianoAcousticId::hammerHardness, model.pianoHammerHardness)),
                                      .hammerVoicing = hammerVoicing,
                                      .pianoResonance = static_cast<float>(
                                          readAcousticDouble(file, PianoAcousticId::resonance, model.pianoResonance)),
                                      .lidPosition = static_cast<SettingsModel::LidPosition>(readAcousticEnum(
                                          file, PianoAcousticId::lidPosition, static_cast<int>(model.lidPosition))),
                                      .touchVelocityCurve = static_cast<devpiano::input::TouchVelocityCurve>(
                                          readAcousticEnum(file, PianoAcousticId::touchVelocityCurve,
                                                           static_cast<int>(model.touchVelocityCurve))),
                                      .unaCorda = readAcousticBool(file, PianoAcousticId::unaCorda, model.unaCorda),
                                      .temperament = static_cast<devpiano::audio::Temperament>(readAcousticEnum(
                                          file, PianoAcousticId::temperament, static_cast<int>(model.temperament))),
                                      .referencePitchA4 = readAcousticDouble(file, PianoAcousticId::referencePitchA4,
                                                                             model.referencePitchA4),
                                      .soundPerspective
                                      = static_cast<devpiano::audio::SoundPerspective>(readAcousticEnum(
                                          file, PianoAcousticId::soundPerspective,
                                          static_cast<int>(model.soundPerspective))),
                                      .reverbSpace = static_cast<devpiano::audio::ReverbSpace>(readAcousticEnum(
                                          file, PianoAcousticId::reverbSpace, static_cast<int>(model.reverbSpace))),
                                      .reverbWet = static_cast<float>(
                                          readAcousticDouble(file, PianoAcousticId::reverbWet, model.reverbWet)),
                                      .pedalNoiseLevel = static_cast<float>(
                                          readAcousticDouble(file, PianoAcousticId::pedalNoiseLevel,
                                                             model.pedalNoiseLevel)),
                                      .feltAgeingAmount
                                      = static_cast<float>(readAcousticDouble(file, PianoAcousticId::feltAgeingAmount,
                                                                              model.feltAgeingAmount)),
                                      .stretchTuningEnabled = readAcousticBool(
                                          file, PianoAcousticId::stretchTuningEnabled, model.stretchTuningEnabled),
                                      .duplexResonance = static_cast<float>(
                                          readAcousticDouble(file, PianoAcousticId::duplexResonance,
                                                             model.duplexResonance)),
                                      .layers = devpiano::audio::InstrumentLayers {
                                          .enabled = file.getBoolValue(kKeyLayersEnabled, model.layers.enabled),
                                          .pianoEnabled
                                          = file.getBoolValue(kKeyLayersPianoEnabled, model.layers.pianoEnabled),
                                          .pluginEnabled
                                          = file.getBoolValue(kKeyLayersPluginEnabled, model.layers.pluginEnabled),
                                          .pianoGain = juce::jlimit(0.0f, 1.0f,
                                                                    static_cast<float>(file.getDoubleValue(
                                                                        kKeyLayersPianoGain, model.layers.pianoGain))),
                                          .pluginGain
                                          = juce::jlimit(0.0f, 1.0f,
                                                         static_cast<float>(file.getDoubleValue(
                                                             kKeyLayersPluginGain, model.layers.pluginGain))),
                                      } };

    const auto looksLikeCorruptedZeroState = performance.masterGain == 0.0f && performance.adsrAttack == 0.0f
        && performance.adsrDecay == 0.0f && performance.adsrSustain == 0.0f && performance.adsrRelease == 0.0f;
    if (looksLikeCorruptedZeroState) {
        performance = makeDefaultPerformanceSettings();
    }

    performance.masterGain = juce::jlimit(0.0f, 1.0f, performance.masterGain);
    performance.adsrAttack = juce::jlimit(0.001f, 2.0f, performance.adsrAttack);
    performance.adsrDecay = juce::jlimit(0.001f, 2.0f, performance.adsrDecay);
    performance.adsrSustain = juce::jlimit(0.0f, 1.0f, performance.adsrSustain);
    performance.adsrRelease = juce::jlimit(0.001f, 3.0f, performance.adsrRelease);
    // 旧序列化数据缺失字段时回退默认（DOC-006 模式）；越界值钳制。
    const auto rawTone = static_cast<int>(performance.builtinTone);
    performance.builtinTone = (rawTone == static_cast<int>(SettingsModel::BuiltinTone::piano))
        ? SettingsModel::BuiltinTone::piano
        : SettingsModel::BuiltinTone::sine;

    model.applyPerformanceSettingsView(performance);
}
}

SettingsStore::SettingsStore(juce::PropertiesFile::Options options)
    : storedOptions(std::move(options)) {
}

SettingsStore::SettingsStore(juce::File file)
    : customFile(std::move(file)) {
}

SettingsDebounceTimer::SettingsDebounceTimer(SettingsStore& s)
    : store(s) {
}

void SettingsDebounceTimer::setPayload(const SettingsModel& m) {
    pendingPayload = m;
}

void SettingsDebounceTimer::start(int ms) {
    startTimer(ms);
}

void SettingsDebounceTimer::cancel() {
    stopTimer();
    pendingPayload.reset();
}

void SettingsDebounceTimer::timerCallback() {
    stopTimer();
    if (!pendingPayload.has_value()) {
        return;
    }

    auto payload = std::move(*pendingPayload);
    pendingPayload.reset();

    store.save(payload);
}

SettingsWindowSizeDebounceTimer::SettingsWindowSizeDebounceTimer(SettingsStore& s)
    : store(s) {
}

void SettingsWindowSizeDebounceTimer::setSize(int width, int height) {
    pendingSize = std::pair { width, height };
}

void SettingsWindowSizeDebounceTimer::start(int ms) {
    startTimer(ms);
}

void SettingsWindowSizeDebounceTimer::cancel() {
    stopTimer();
    pendingSize.reset();
}

void SettingsWindowSizeDebounceTimer::timerCallback() {
    stopTimer();
    if (!pendingSize.has_value()) {
        return;
    }

    const auto [width, height] = *pendingSize;
    pendingSize.reset();
    store.writeWindowSizeNow(width, height);
}

void SettingsStore::writeWindowSizeNow(int width, int height) {
    auto& f = file();
    f.setValue(kKeyMainWindowWidth, width);
    f.setValue(kKeyMainWindowHeight, height);
    f.saveIfNeeded();
}
void SettingsStore::ensureProps() {
    if (customPropsFile != nullptr || appProps != nullptr) {
        return;
    }

    if (customFile != juce::File {}) {
        juce::PropertiesFile::Options opts = storedOptions;
        opts.storageFormat = juce::PropertiesFile::storeAsXML;
        customPropsFile = std::make_unique<juce::PropertiesFile>(customFile, opts);
        return;
    }

    auto opts = storedOptions;
    if (opts.applicationName.isEmpty()) {
        // Production location: user application-data directory.
        opts.applicationName = kSectionApp;
        opts.filenameSuffix = ".settings";
        opts.osxLibrarySubFolder = "Application Support";
        opts.commonToAllUsers = false;
        opts.storageFormat = juce::PropertiesFile::storeAsXML;
    }
    appProps = std::make_unique<juce::ApplicationProperties>();
    appProps->setStorageParameters(opts);
}

juce::PropertiesFile& SettingsStore::file() {
    ensureProps();
    if (customPropsFile != nullptr) {
        return *customPropsFile;
    }
    if (appProps != nullptr) {
        if (auto* userSettings = appProps->getUserSettings()) {
            return *userSettings;
        }
    }
    jassertfalse;
    DP_LOG_ERROR("[Settings] SettingsStore fell back to static empty PropertiesFile");
    static auto fallbackFile = std::make_unique<juce::PropertiesFile>(juce::PropertiesFile::Options {});
    return *fallbackFile;
}
void SettingsStore::readNow(SettingsModel& m) {
    auto& f = file();

    // audio device xml
    {
        std::unique_ptr<juce::XmlElement> xml = f.getXmlValue(kKeyAudioXml);
        if (xml) {
            m.audioDeviceState = std::move(xml);
        }
    }

    const auto storedSampleRate = f.getDoubleValue(kKeySampleRate, m.sampleRate);
    if (std::isfinite(storedSampleRate) && storedSampleRate >= kMinStoredSampleRate
        && storedSampleRate <= kMaxStoredSampleRate) {
        m.sampleRate = storedSampleRate;
    }
    const auto storedBufferSize = f.getIntValue(kKeyBufferSize, m.bufferSize);
    if (storedBufferSize >= kMinStoredBufferSize && storedBufferSize <= kMaxStoredBufferSize) {
        m.bufferSize = storedBufferSize;
    }
    m.pianoVoiceCount = devpiano::audio::clampPianoVoiceCount(f.getIntValue(kKeyPianoVoiceCount, m.pianoVoiceCount));

    readPerformanceSettings(f, m);

    m.pluginSearchPath = f.getValue(kKeyPluginSearchPath, m.pluginSearchPath);
    m.lastPluginIdentifier = f.getValue(kKeyLastPluginIdentifier, m.lastPluginIdentifier);
    m.knownPluginListState = f.getXmlValue(kKeyKnownPluginListXml);
    m.lastActivePresetId = f.getValue(kKeyLastActivePresetId, m.lastActivePresetId);
    // MIDI import/export paths
    m.lastMidiImportPath = f.getValue(kKeyLastMidiImportPath, m.lastMidiImportPath);
    m.lastMidiExportPath = f.getValue(kKeyLastMidiExportPath, m.lastMidiExportPath);

    // Recently-opened files list
    m.recentFilesSerialized = f.getValue(kKeyRecentFiles, m.recentFilesSerialized);

    // Main content size
    m.mainWindowWidth = f.getIntValue(kKeyMainWindowWidth, m.mainWindowWidth);
    m.mainWindowHeight = f.getIntValue(kKeyMainWindowHeight, m.mainWindowHeight);
    m.keyboardScrollOffsetX = f.getIntValue(kKeyKeyboardScrollX, -1);

    {
        int cm = f.getIntValue(kKeyColourMode, static_cast<int>(m.keyboardDisplay.colourMode));
        if (cm < 0 || cm > static_cast<int>(devpiano::ui::KeyColourMode::harmony)) {
            cm = static_cast<int>(devpiano::ui::KeyColourMode::classic);
        }
        m.keyboardDisplay.colourMode = static_cast<devpiano::ui::KeyColourMode>(cm);
    }
    {
        int nd = f.getIntValue(kKeyNoteDisplay, static_cast<int>(m.keyboardDisplay.noteDisplay));
        if (nd < 0 || nd > static_cast<int>(devpiano::ui::NoteDisplayMode::noteName)) {
            nd = static_cast<int>(devpiano::ui::NoteDisplayMode::doReMi);
        }
        m.keyboardDisplay.noteDisplay = static_cast<devpiano::ui::NoteDisplayMode>(nd);
    }
    m.keyboardDisplay.fadeSpeed = devpiano::ui::KeyboardSettings::clampFadeSpeed(
        static_cast<float>(f.getDoubleValue(kKeyFadeSpeed, static_cast<double>(m.keyboardDisplay.fadeSpeed))));
    // Channel matrix as ValueTree XML.
    if (auto cmXml = f.getXmlValue(kKeyChannelMatrix)) {
        juce::ValueTree t = juce::ValueTree::fromXml(*cmXml);

        m.channelMatrix = devpiano::settings::valueTreeToChannelMatrix(t);
    }

    m.keySignature = juce::jlimit(-7, 7, f.getIntValue(kKeyKeySignature, 0));
    m.midiTranspose = f.getBoolValue(kKeyMidiTranspose, false);
    m.partitionMode = static_cast<devpiano::core::KeyboardPartitionMode>(
        juce::jlimit(0, 2, f.getIntValue(kKeyPartitionMode, static_cast<int>(m.partitionMode))));

    m.regionA.channel
        = static_cast<std::uint8_t>(juce::jlimit(0, 16, f.getIntValue("regionAChannel", m.regionA.channel)));
    m.regionA.transposeOffset
        = static_cast<std::int8_t>(juce::jlimit(-12, 12, f.getIntValue("regionATranspose", m.regionA.transposeOffset)));
    m.regionA.octaveShift
        = static_cast<std::int8_t>(juce::jlimit(-3, 3, f.getIntValue("regionAOctave", m.regionA.octaveShift)));
    m.regionB.channel
        = static_cast<std::uint8_t>(juce::jlimit(0, 16, f.getIntValue("regionBChannel", m.regionB.channel)));
    m.regionB.transposeOffset
        = static_cast<std::int8_t>(juce::jlimit(-12, 12, f.getIntValue("regionBTranspose", m.regionB.transposeOffset)));
    m.regionB.octaveShift
        = static_cast<std::int8_t>(juce::jlimit(-3, 3, f.getIntValue("regionBOctave", m.regionB.octaveShift)));

    m.keyboardDisplay.showInstrumentFilter
        = f.getBoolValue(kKeyShowInstrumentFilter, m.keyboardDisplay.showInstrumentFilter);
    m.pluginPanelExpanded = f.getBoolValue(kKeyPluginPanelExpanded, m.pluginPanelExpanded);
    m.qwertyVisualizerExpanded = f.getBoolValue(kKeyQwertyVisualizerExpanded, m.qwertyVisualizerExpanded);
    m.sustainPolicy = static_cast<devpiano::core::SustainPolicy>(
        juce::jlimit(0, 1, f.getIntValue(kKeySustainPolicy, static_cast<int>(m.sustainPolicy))));
    m.metronomeEnabled = f.getBoolValue(kKeyMetronomeEnabled, m.metronomeEnabled);
    m.metronomeBpm
        = juce::jlimit(devpiano::core::TapTempoCalculator::kMinBpm, devpiano::core::TapTempoCalculator::kMaxBpm,
                       f.getDoubleValue(kKeyMetronomeBpm, m.metronomeBpm));
    m.metronomeTimeSignature = static_cast<devpiano::core::TimeSignature>(
        juce::jlimit(0, 3, f.getIntValue(kKeyMetronomeTimeSignature, static_cast<int>(m.metronomeTimeSignature))));
    m.metronomeVolume = static_cast<float>(
        juce::jlimit(0.0, 1.0, f.getDoubleValue(kKeyMetronomeVolume, static_cast<double>(m.metronomeVolume))));
    m.metronomeCountIn = static_cast<devpiano::core::CountInBars>(
        juce::jlimit(0, 2, f.getIntValue(kKeyMetronomeCountIn, static_cast<int>(m.metronomeCountIn))));
    m.cadenceDynamicsEnabled = f.getBoolValue(kKeyCadenceDynamicsEnabled, m.cadenceDynamicsEnabled);
    m.velocityHumanizeAmount = static_cast<float>(juce::jlimit(
        0.0, 0.15, f.getDoubleValue(kKeyVelocityHumanizeAmount, static_cast<double>(m.velocityHumanizeAmount))));
    m.baseVelocityBias = static_cast<float>(
        juce::jlimit(-0.30, 0.20, f.getDoubleValue(kKeyBaseVelocityBias, static_cast<double>(m.baseVelocityBias))));
    m.languageCode = f.getValue(kKeyLanguageCode, m.languageCode);
    // custom key labels as ValueTree XML (sparse: only non-empty labels stored)
    if (auto labelsXml = f.getXmlValue(kKeyCustomLabels)) {
        juce::ValueTree t = juce::ValueTree::fromXml(*labelsXml);
        m.keyboardDisplay.customKeyLabels.fill({});
        for (int i = 0; i < t.getNumChildren(); ++i) {
            auto c = t.getChild(i);
            auto note = c.getProperty("note");
            // ValueTree::fromXml 将 XML 属性还原为 String 类型（isInt() 恒 false），
            // 需同时接受 String 与 int 两种形态（内存直构 vs XML round-trip）。
            if (note.isInt() || note.isString()) {
                auto n = static_cast<int>(note);
                if (n >= 0 && n < 128) {
                    m.keyboardDisplay.customKeyLabels[static_cast<std::size_t>(n)] = c.getProperty("text").toString();
                }
            }
        }
    }

    // custom key colours as ValueTree XML (sparse: only non-transparent colours stored)
    if (auto coloursXml = f.getXmlValue(kKeyCustomColours)) {
        juce::ValueTree t = juce::ValueTree::fromXml(*coloursXml);
        m.keyboardDisplay.customKeyColours.fill(juce::Colour(0x00000000));
        for (int i = 0; i < t.getNumChildren(); ++i) {
            auto c = t.getChild(i);
            auto note = c.getProperty("note");
            // 同 labels：XML round-trip 后属性为 String 类型。
            if (note.isInt() || note.isString()) {
                auto n = static_cast<int>(note);
                if (n >= 0 && n < 128) {
                    m.keyboardDisplay.customKeyColours[static_cast<std::size_t>(n)]
                        = juce::Colour::fromString(c.getProperty("argb").toString());
                }
            }
        }
    }
}

bool SettingsStore::writeNow(const SettingsModel& m) {
    auto& f = file();

    if (m.audioDeviceState) {
        f.setValue(kKeyAudioXml, m.audioDeviceState->toString());
    }

    f.setValue(kKeySampleRate, m.sampleRate);
    f.setValue(kKeyBufferSize, m.bufferSize);
    f.setValue(kKeyPianoVoiceCount, m.pianoVoiceCount);

    f.setValue(kKeyGain, m.masterGain);
    f.setValue(kKeyA, m.adsrAttack);
    f.setValue(kKeyD, m.adsrDecay);

    f.setValue(kKeyS, m.adsrSustain);
    f.setValue(kKeyR, m.adsrRelease);
    f.setValue(kKeyBuiltinTone, static_cast<int>(m.builtinTone));
    writeAcousticDouble(f, PianoAcousticId::brightness, m.pianoBrightness);
    writeAcousticDouble(f, PianoAcousticId::hammerHardness, m.pianoHammerHardness);
    f.setValue(acousticSettingsKey(PianoAcousticId::hammerVoicing),
               juce::JSON::toString(devpiano::audio::hammerVoicingToVar(m.hammerVoicing), false));
    writeAcousticDouble(f, PianoAcousticId::resonance, m.pianoResonance);
    writeAcousticEnum(f, PianoAcousticId::lidPosition, static_cast<int>(m.lidPosition));
    writeAcousticEnum(f, PianoAcousticId::touchVelocityCurve, static_cast<int>(m.touchVelocityCurve));
    writeAcousticBool(f, PianoAcousticId::unaCorda, m.unaCorda);
    writeAcousticEnum(f, PianoAcousticId::temperament, static_cast<int>(m.temperament));
    writeAcousticDouble(f, PianoAcousticId::referencePitchA4, m.referencePitchA4);
    writeAcousticEnum(f, PianoAcousticId::soundPerspective, static_cast<int>(m.soundPerspective));
    writeAcousticEnum(f, PianoAcousticId::reverbSpace, static_cast<int>(m.reverbSpace));
    writeAcousticDouble(f, PianoAcousticId::reverbWet, m.reverbWet);
    writeAcousticDouble(f, PianoAcousticId::pedalNoiseLevel, m.pedalNoiseLevel);
    writeAcousticDouble(f, PianoAcousticId::feltAgeingAmount, m.feltAgeingAmount);
    writeAcousticBool(f, PianoAcousticId::stretchTuningEnabled, m.stretchTuningEnabled);
    writeAcousticDouble(f, PianoAcousticId::duplexResonance, m.duplexResonance);
    f.setValue(kKeyLayersEnabled, m.layers.enabled);
    f.setValue(kKeyLayersPianoEnabled, m.layers.pianoEnabled);
    f.setValue(kKeyLayersPluginEnabled, m.layers.pluginEnabled);
    f.setValue(kKeyLayersPianoGain, m.layers.pianoGain);
    f.setValue(kKeyLayersPluginGain, m.layers.pluginGain);
    f.setValue(kKeyPartitionMode, static_cast<int>(m.partitionMode));
    f.setValue("regionAChannel", static_cast<int>(m.regionA.channel));
    f.setValue("regionATranspose", static_cast<int>(m.regionA.transposeOffset));
    f.setValue("regionAOctave", static_cast<int>(m.regionA.octaveShift));
    f.setValue("regionBChannel", static_cast<int>(m.regionB.channel));
    f.setValue("regionBTranspose", static_cast<int>(m.regionB.transposeOffset));
    f.setValue("regionBOctave", static_cast<int>(m.regionB.octaveShift));
    f.setValue(kKeyPluginSearchPath, m.pluginSearchPath);
    f.setValue(kKeyLastPluginIdentifier, m.lastPluginIdentifier);
    if (m.knownPluginListState) {
        f.setValue(kKeyKnownPluginListXml, m.knownPluginListState->toString());
    }

    // MIDI import/export paths
    f.setValue(kKeyLastMidiImportPath, m.lastMidiImportPath);
    f.setValue(kKeyLastMidiExportPath, m.lastMidiExportPath);

    f.setValue(kKeyLastActivePresetId, m.lastActivePresetId);
    f.setValue(kKeyRecentFiles, m.recentFilesSerialized);

    // Main content size
    f.setValue(kKeyMainWindowWidth, m.mainWindowWidth);
    f.setValue(kKeyMainWindowHeight, m.mainWindowHeight);
    f.setValue(kKeyKeyboardScrollX, m.keyboardScrollOffsetX);

    // Keyboard display settings
    f.setValue(kKeyColourMode, static_cast<int>(m.keyboardDisplay.colourMode));
    f.setValue(kKeyNoteDisplay, static_cast<int>(m.keyboardDisplay.noteDisplay));
    f.setValue(kKeyFadeSpeed, m.keyboardDisplay.fadeSpeed);

    // Channel matrix as ValueTree XML.
    {
        auto t = devpiano::settings::channelMatrixToValueTree(m.channelMatrix);
        if (auto xml = t.createXml()) {
            f.setValue(kKeyChannelMatrix, xml->toString());
        }
    }

    f.setValue(kKeyKeySignature, m.keySignature);
    f.setValue(kKeyMidiTranspose, m.midiTranspose);

    // custom key labels as ValueTree XML (sparse: only non-empty labels stored)
    {
        juce::ValueTree t("customKeyLabels");
        for (int n = 0; n < 128; ++n) {
            const auto& lbl = m.keyboardDisplay.customKeyLabels[static_cast<std::size_t>(n)];
            if (lbl.isNotEmpty()) {
                auto c = juce::ValueTree("label");
                c.setProperty("note", n, nullptr);
                c.setProperty("text", lbl, nullptr);
                t.appendChild(c, nullptr);
            }
        }
        if (t.getNumChildren() > 0) {
            if (auto xml = t.createXml()) {
                f.setValue(kKeyCustomLabels, xml->toString());
            }
        } else {
            f.removeValue(kKeyCustomLabels);
        }
    }

    // custom key colours as ValueTree XML (sparse: only non-transparent stored)
    {
        juce::ValueTree t("customKeyColours");
        for (int n = 0; n < 128; ++n) {
            const auto& col = m.keyboardDisplay.customKeyColours[static_cast<std::size_t>(n)];
            if (!col.isTransparent()) {
                auto c = juce::ValueTree("colour");
                c.setProperty("note", n, nullptr);
                c.setProperty("argb", col.toString(), nullptr);
                t.appendChild(c, nullptr);
            }
        }
        if (t.getNumChildren() > 0) {
            if (auto xml = t.createXml()) {
                f.setValue(kKeyCustomColours, xml->toString());
            }
        } else {
            f.removeValue(kKeyCustomColours);
        }
    }
    f.setValue(kKeyLanguageCode, m.languageCode);
    f.setValue(kKeyShowInstrumentFilter, m.keyboardDisplay.showInstrumentFilter);
    f.setValue(kKeyPluginPanelExpanded, m.pluginPanelExpanded);
    f.setValue(kKeyQwertyVisualizerExpanded, m.qwertyVisualizerExpanded);
    f.setValue(kKeySustainPolicy, static_cast<int>(m.sustainPolicy));
    f.setValue(kKeyMetronomeEnabled, m.metronomeEnabled);
    f.setValue(kKeyMetronomeBpm, m.metronomeBpm);
    f.setValue(kKeyMetronomeTimeSignature, static_cast<int>(m.metronomeTimeSignature));
    f.setValue(kKeyMetronomeVolume, static_cast<double>(m.metronomeVolume));
    f.setValue(kKeyMetronomeCountIn, static_cast<int>(m.metronomeCountIn));
    f.setValue(kKeyCadenceDynamicsEnabled, m.cadenceDynamicsEnabled);
    f.setValue(kKeyVelocityHumanizeAmount, static_cast<double>(m.velocityHumanizeAmount));
    f.setValue(kKeyBaseVelocityBias, static_cast<double>(m.baseVelocityBias));

    const auto saved = f.saveIfNeeded();
    if (!saved) {
        DP_LOG_ERROR("[Settings] failed to persist settings to: " + f.getFile().getFullPathName());
    }
    return saved;
}

void SettingsStore::load(SettingsModel& model) {
    readNow(model);
}

bool SettingsStore::save(const SettingsModel& model) {
    const bool saved = writeNow(model);
    if (saved && saverTimer != nullptr) {
        saverTimer->cancel();
    }
    return saved;
}

void SettingsStore::scheduleSave(const SettingsModel& model, int msDelay) {
    if (!saverTimer) {
        saverTimer = std::make_unique<SettingsDebounceTimer>(*this);
    }

    saverTimer->setPayload(model);
    saverTimer->start(msDelay);
}

void SettingsStore::scheduleWindowSizeSave(int width, int height, int msDelay) {
    if (!windowSizeTimer) {
        windowSizeTimer = std::make_unique<SettingsWindowSizeDebounceTimer>(*this);
    }

    windowSizeTimer->setSize(width, height);
    windowSizeTimer->start(msDelay);
}
