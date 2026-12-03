#include "Layout/PerformancePreset.h"

#include "../Audio/HammerVoicingSerialization.h"
#include "../Audio/PerspectiveProcessor.h"
#include "../Audio/PianoAcousticParameterDescriptors.h"
#include "../Audio/RoomReverbEngine.h"
#include "Diagnostics/Log.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_set>
namespace {

constexpr auto kPresetFileExtension = ".devpiano.preset";
constexpr auto kMaxPresetFileSizeBytes = 1024 * 1024; // 1 MB (SEC-003)

using PianoAcousticId = devpiano::audio::PianoAcousticId;

[[nodiscard]] bool isNumericVar(const juce::var& v) noexcept {
    return v.isInt() || v.isInt64() || v.isDouble();
}

// Preset JSON is untrusted. Convert only finite numbers before narrowing; NaN,
// Inf and non-numeric values keep the caller's safe default. This prevents
// undefined static_cast<int> behaviour for payloads such as 1e400.
[[nodiscard]] double readFiniteNumber(const juce::var& v, double fallback) noexcept {
    if (!isNumericVar(v)) {
        return fallback;
    }
    const auto value = static_cast<double>(v);
    return std::isfinite(value) ? value : fallback;
}

[[nodiscard]] int readClampedInt(const juce::var& v, int minimum, int maximum, int fallback) noexcept {
    const auto value = readFiniteNumber(v, static_cast<double>(fallback));
    return static_cast<int>(std::clamp(value, static_cast<double>(minimum), static_cast<double>(maximum)));
}

[[nodiscard]] float readClampedFloat(const juce::var& v, float minimum, float maximum, float fallback) noexcept {
    const auto value = readFiniteNumber(v, static_cast<double>(fallback));
    return static_cast<float>(std::clamp(value, static_cast<double>(minimum), static_cast<double>(maximum)));
}

[[nodiscard]] bool readBool(const juce::var& v, bool fallback) noexcept {
    if (v.isBool()) {
        return static_cast<bool>(v);
    }
    if (isNumericVar(v)) {
        return readFiniteNumber(v, fallback ? 1.0 : 0.0) != 0.0;
    }
    return fallback;
}

[[nodiscard]] juce::Identifier acousticPresetKey(PianoAcousticId id) {
    const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(id);
    const juce::Identifier key(juce::String(descriptor.presetKey.data(), descriptor.presetKey.size()));
    return key;
}

[[nodiscard]] double clampAcousticPresetValue(PianoAcousticId id, double value) {
    return devpiano::audio::clampPianoAcousticValue(devpiano::audio::pianoAcousticDescriptor(id), value);
}
// ---- File naming helpers ----

[[nodiscard]] juce::String stripPresetExtension(const juce::String& fileName) {
    if (fileName.endsWithIgnoreCase(kPresetFileExtension)) {
        return fileName.dropLastCharacters(juce::String(kPresetFileExtension).length());
    }
    return juce::File::createLegalFileName(fileName).upToLastOccurrenceOf(".", false, false);
}

// ---- KeyAction / KeyBinding serialisation (ported from old LayoutPreset.cpp) ----

[[nodiscard]] juce::var keyActionToVar(const devpiano::core::KeyAction& action) {
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("type", action.type == devpiano::core::KeyActionType::note ? "note" : "unknown");
    obj->setProperty("trigger", "keyDown");
    obj->setProperty("midiNote", action.midiNote);
    obj->setProperty("midiChannel", action.midiChannel);
    obj->setProperty("velocity", action.velocity);
    return obj.get();
}

[[nodiscard]] std::optional<devpiano::core::KeyAction> varToKeyAction(const juce::var& v) {
    if (!v.isObject()) {
        return std::nullopt;
    }
    auto* obj = v.getDynamicObject();
    if (obj == nullptr) {
        return std::nullopt;
    }

    const auto typeStr = obj->getProperty("type").toString();
    if (typeStr != "note") {
        DP_LOG_WARN("[Preset] unknown KeyAction type '" + typeStr + "', falling back to \"note\"");
    }

    if (obj->hasProperty("trigger")) {
        const auto triggerStr = obj->getProperty("trigger").toString();
        if (triggerStr != "keyDown") {
            DP_LOG_ERROR("[Preset] admission rejected: unsupported trigger '" + triggerStr
                         + "'; only press-to-sound ('keyDown') is supported");
            return std::nullopt;
        }
    }

    devpiano::core::KeyAction action;
    action.type = devpiano::core::KeyActionType::note;
    action.trigger = devpiano::core::KeyTrigger::keyDown;
    action.midiNote = readClampedInt(obj->getProperty("midiNote"), 0, 127, action.midiNote);
    action.midiChannel = readClampedInt(obj->getProperty("midiChannel"), 1, 16, action.midiChannel);
    action.velocity = readClampedFloat(obj->getProperty("velocity"), 0.0f, 1.0f, action.velocity);
    return action;
}

[[nodiscard]] juce::var keyBindingToVar(const devpiano::core::KeyBinding& binding) {
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("keyCode", binding.keyCode);
    obj->setProperty("displayText", binding.displayText);
    obj->setProperty("action", keyActionToVar(binding.action));
    return obj.get();
}

[[nodiscard]] std::optional<devpiano::core::KeyBinding> varToKeyBinding(const juce::var& v) {
    if (!v.isObject()) {
        return std::nullopt;
    }
    auto* obj = v.getDynamicObject();
    if (obj == nullptr) {
        return std::nullopt;
    }

    auto actionOpt = varToKeyAction(obj->getProperty("action"));
    if (!actionOpt.has_value()) {
        return std::nullopt;
    }

    devpiano::core::KeyBinding binding;
    const auto rawKeyCode = readClampedInt(obj->getProperty("keyCode"), 0, std::numeric_limits<int>::max(), 0);
    binding.keyCode = devpiano::core::normalisePhysicalKeyCode(rawKeyCode);
    if (binding.keyCode == 0) {
        DP_LOG_ERROR("[Preset] admission rejected: invalid or unsupported physical key code");
        return std::nullopt;
    }
    binding.displayText = obj->getProperty("displayText").toString();
    binding.action = *actionOpt;
    return binding;
}

// ---- KeyGroup serialisation (Phase 34-B groups + activeGroupIndex) ----

[[nodiscard]] juce::var keyGroupToVar(const devpiano::core::KeyGroup& group) {
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("transposeOffset", static_cast<int>(group.transposeOffset));
    obj->setProperty("octaveShift", static_cast<int>(group.octaveShift));
    obj->setProperty("channel", static_cast<int>(group.channel));
    obj->setProperty("name", group.name);
    return obj.get();
}

[[nodiscard]] devpiano::core::KeyGroup varToKeyGroup(const juce::var& v) {
    devpiano::core::KeyGroup group;
    if (v.isObject()) {
        auto* obj = v.getDynamicObject();
        if (obj != nullptr) {
            group.transposeOffset = static_cast<std::int8_t>(
                readClampedInt(obj->getProperty("transposeOffset"), -12, 12, group.transposeOffset));
            group.octaveShift
                = static_cast<std::int8_t>(readClampedInt(obj->getProperty("octaveShift"), -3, 3, group.octaveShift));
            group.channel
                = static_cast<std::uint8_t>(readClampedInt(obj->getProperty("channel"), 0, 16, group.channel));
            group.name = obj->getProperty("name").toString();
        }
    }
    return group;
}

// ---- ChannelMatrix serialisation (JSON, not ValueTree) ----

[[nodiscard]] juce::var channelToVar(const devpiano::midi::PerChannelConfig& c) {
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("outputChannel", static_cast<int>(c.outputChannel));
    obj->setProperty("transpose", static_cast<int>(c.transpose));
    obj->setProperty("octaveShift", static_cast<int>(c.octaveShift));
    obj->setProperty("velocity", static_cast<int>(c.velocity));
    obj->setProperty("program", static_cast<int>(c.program));
    obj->setProperty("bankMSB", static_cast<int>(c.bankMSB));
    obj->setProperty("sustainCC", static_cast<int>(c.sustainCC));
    obj->setProperty("followKey", static_cast<bool>(c.followKey));
    return obj.get();
}
[[nodiscard]] devpiano::midi::PerChannelConfig varToChannel(const juce::var& v, int channelIndex) {
    devpiano::midi::PerChannelConfig c;
    c.outputChannel = static_cast<std::uint8_t>(channelIndex);
    c.followKey = channelIndex != 9;
    if (v.isObject()) {
        auto* obj = v.getDynamicObject();
        if (obj != nullptr) {
            c.outputChannel
                = static_cast<std::uint8_t>(readClampedInt(obj->getProperty("outputChannel"), 0, 15, channelIndex));
            c.transpose = static_cast<std::int8_t>(readClampedInt(obj->getProperty("transpose"),
                                                                  devpiano::midi::kMinChannelTranspose,
                                                                  devpiano::midi::kMaxChannelTranspose, 0));
            c.octaveShift = static_cast<std::int8_t>(readClampedInt(obj->getProperty("octaveShift"), -1, 1, 0));
            c.velocity = static_cast<std::uint8_t>(readClampedInt(obj->getProperty("velocity"), 0, 127, 64));
            c.program = static_cast<std::uint8_t>(readClampedInt(obj->getProperty("program"), 0, 127, 0));
            c.bankMSB = static_cast<std::uint8_t>(readClampedInt(obj->getProperty("bankMSB"), 0, 127, 0));
            c.sustainCC = static_cast<std::uint8_t>(readClampedInt(obj->getProperty("sustainCC"), 0, 127, 64));
            c.followKey = readBool(obj->getProperty("followKey"), channelIndex != 9);
        }
    }
    return c;
}

[[nodiscard]] juce::var channelMatrixToVar(const devpiano::midi::ChannelMatrix& cm) {
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("active", cm.active);

    juce::Array<juce::var> channels;
    for (const auto& ch : cm.channels) {
        channels.add(channelToVar(ch));
    }
    obj->setProperty("channels", juce::var(channels));

    return obj.get();
}

[[nodiscard]] devpiano::midi::ChannelMatrix varToChannelMatrix(const juce::var& v) {
    devpiano::midi::ChannelMatrix cm;
    if (!v.isObject()) {
        return cm;
    }

    auto* obj = v.getDynamicObject();
    if (obj == nullptr) {
        return cm;
    }

    cm.active = readBool(obj->getProperty("active"), true);

    auto channelsVar = obj->getProperty("channels");
    if (channelsVar.isArray()) {
        auto* arr = channelsVar.getArray();
        auto count = std::min(arr->size(), 16);
        for (int i = 0; i < count; ++i) {
            cm.channels[static_cast<std::size_t>(i)] = varToChannel((*arr)[i], i);
        }
    }

    return cm;
}

// ---- Colour helpers ----

// juce::Colour::toString() formats as 8-char hex (AARRGGBB), but skips leading zeros.
// Use explicit formatting so "00000000" is always valid.
[[nodiscard]] juce::String colourToArgbHex(juce::Colour c) {
    return juce::String::formatted("%02x%02x%02x%02x", c.getAlpha(), c.getRed(), c.getGreen(), c.getBlue());
}

[[nodiscard]] juce::Colour argbHexToColour(const juce::String& hex) {
    if (hex.length() != 8) {
        return juce::Colour(0x00000000);
    }
    auto a = static_cast<uint8_t>(hex.substring(0, 2).getHexValue32());
    auto r = static_cast<uint8_t>(hex.substring(2, 4).getHexValue32());
    auto g = static_cast<uint8_t>(hex.substring(4, 6).getHexValue32());
    auto b = static_cast<uint8_t>(hex.substring(6, 8).getHexValue32());
    return { r, g, b, a };
}

} // anonymous namespace

namespace devpiano::layout {

// ---- File management ----

juce::File getPresetDirectory() {
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("DevPiano")
                   .getChildFile("Presets");
    if (!dir.exists() && !dir.createDirectory()) {
        DP_LOG_WARN("[Preset] failed to create preset directory: " + dir.getFullPathName());
    }
    return dir;
}

juce::String sanitisePresetFileName(const juce::String& name) {
    auto legal = juce::File::createLegalFileName(name).trim();
    if (legal.isEmpty()) {
        legal = "untitled";
    }
    return legal;
}

juce::String getPresetDisplayNameForFile(const juce::File& path) {
    auto displayName = stripPresetExtension(path.getFileName());
    return displayName.isNotEmpty() ? displayName : "Untitled Preset";
}

juce::File resolvePresetFile(const juce::String& name, const juce::File& dir) {
    return dir.getChildFile(sanitisePresetFileName(name) + kPresetFileExtension);
}

// ---- Load ----

juce::var performancePresetToVar(const PerformancePreset& preset) {
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", performancePresetFormatVersion);
    root->setProperty("uuid", preset.uuid);
    root->setProperty("name", preset.name);

    // --- layout ---
    {
        juce::DynamicObject::Ptr lo = new juce::DynamicObject();
        lo->setProperty("id", preset.layout.id);
        lo->setProperty("name", preset.layout.name);

        juce::Array<juce::var> bindings;
        for (const auto& binding : preset.layout.bindings) {
            bindings.add(keyBindingToVar(binding));
        }
        lo->setProperty("bindings", juce::var(bindings));

        // Phase 34-B: persist the four KeyGroups + active group index so that
        // a preset loaded back into the host reproduces the user's per-group
        // octave/transpose/channel overrides.
        juce::Array<juce::var> groups;
        for (const auto& group : preset.layout.groups) {
            groups.add(keyGroupToVar(group));
        }
        lo->setProperty("groups", juce::var(groups));
        lo->setProperty("activeGroupIndex", static_cast<int>(preset.layout.activeGroupIndex));
        lo->setProperty("regionA_channel", static_cast<int>(preset.layout.regionA.channel));
        lo->setProperty("regionA_transpose", static_cast<int>(preset.layout.regionA.transposeOffset));
        lo->setProperty("regionA_octave", static_cast<int>(preset.layout.regionA.octaveShift));
        lo->setProperty("regionB_channel", static_cast<int>(preset.layout.regionB.channel));
        lo->setProperty("regionB_transpose", static_cast<int>(preset.layout.regionB.transposeOffset));
        lo->setProperty("regionB_octave", static_cast<int>(preset.layout.regionB.octaveShift));

        root->setProperty("layout", juce::var(lo));
    }

    // --- channelMatrix ---
    root->setProperty("channelMatrix", channelMatrixToVar(preset.channelMatrix));

    // --- acoustics ---
    {
        juce::DynamicObject::Ptr aco = new juce::DynamicObject();
        aco->setProperty(acousticPresetKey(PianoAcousticId::brightness), preset.brightness);
        aco->setProperty(acousticPresetKey(PianoAcousticId::hammerHardness), preset.hammerHardness);
        aco->setProperty(acousticPresetKey(PianoAcousticId::hammerVoicing),
                         devpiano::audio::hammerVoicingToVar(preset.hammerVoicing));
        aco->setProperty(acousticPresetKey(PianoAcousticId::resonance), preset.resonance);
        aco->setProperty(acousticPresetKey(PianoAcousticId::lidPosition), static_cast<int>(preset.lidPosition));
        aco->setProperty(acousticPresetKey(PianoAcousticId::touchVelocityCurve),
                         static_cast<int>(preset.touchVelocityCurve));
        aco->setProperty(acousticPresetKey(PianoAcousticId::unaCorda), preset.unaCorda);
        const auto tempId = devpiano::audio::TemperamentEngine::getIdentifier(preset.temperament);
        aco->setProperty(acousticPresetKey(PianoAcousticId::temperament), juce::String(tempId.data(), tempId.size()));
        aco->setProperty(acousticPresetKey(PianoAcousticId::referencePitchA4), preset.referencePitchA4);
        const auto perspId = devpiano::audio::PerspectiveProcessor::toIdentifier(preset.soundPerspective);
        aco->setProperty(acousticPresetKey(PianoAcousticId::soundPerspective),
                         juce::String(perspId.data(), perspId.size()));
        const auto spaceId = devpiano::audio::RoomReverbEngine::toIdentifier(preset.reverbSpace);
        aco->setProperty(acousticPresetKey(PianoAcousticId::reverbSpace), juce::String(spaceId.data(), spaceId.size()));
        aco->setProperty(acousticPresetKey(PianoAcousticId::reverbWet), preset.reverbWet);
        aco->setProperty(acousticPresetKey(PianoAcousticId::pedalNoiseLevel), preset.pedalNoiseLevel);
        aco->setProperty(acousticPresetKey(PianoAcousticId::feltAgeingAmount), preset.feltAgeingAmount);
        aco->setProperty(acousticPresetKey(PianoAcousticId::stretchTuningEnabled), preset.stretchTuningEnabled);
        aco->setProperty(acousticPresetKey(PianoAcousticId::duplexResonance), preset.duplexResonance);
        root->setProperty("acoustics", juce::var(aco));
    }
    // --- layers (Phase 38-5) ---
    {
        juce::DynamicObject::Ptr lay = new juce::DynamicObject();
        lay->setProperty("enabled", preset.layers.enabled);
        lay->setProperty("pianoEnabled", preset.layers.pianoEnabled);
        lay->setProperty("pluginEnabled", preset.layers.pluginEnabled);
        lay->setProperty("pianoGain", preset.layers.pianoGain);
        lay->setProperty("pluginGain", preset.layers.pluginGain);
        root->setProperty("layers", juce::var(lay));
    }

    // --- keyboard ---
    {
        juce::DynamicObject::Ptr kbo = new juce::DynamicObject();
        kbo->setProperty("keySignature", preset.keySignature);
        kbo->setProperty("midiTranspose", preset.midiTranspose);
        kbo->setProperty("colourMode", static_cast<int>(preset.colourMode));
        kbo->setProperty("noteDisplay", static_cast<int>(preset.noteDisplay));
        kbo->setProperty("fadeSpeed", preset.fadeSpeed);

        // Custom key labels: write all 128 entries for simplicity
        {
            juce::Array<juce::var> labels;
            for (const auto& label : preset.customKeyLabels) {
                labels.add(juce::var(label));
            }
            kbo->setProperty("customKeyLabels", juce::var(labels));
        }

        // Sparse-ish customKeyColours: write "AARRGGBB" hex for all 128 entries
        {
            juce::Array<juce::var> colours;
            for (const auto& c : preset.customKeyColours) {
                colours.add(juce::var(colourToArgbHex(c)));
            }
            kbo->setProperty("customKeyColours", juce::var(colours));
        }

        root->setProperty("keyboard", juce::var(kbo));
    }

    return { root.get() };
}

std::optional<PerformancePreset> performancePresetFromVar(const juce::var& v) {
    if (!v.isObject()) {
        return std::nullopt;
    }

    auto* obj = v.getDynamicObject();
    if (obj == nullptr) {
        return std::nullopt;
    }

    const auto versionVar = obj->getProperty("version");
    if (!versionVar.isInt() && !versionVar.isInt64()) {
        return std::nullopt;
    }
    const auto version = static_cast<juce::int64>(versionVar);
    if (version != performancePresetFormatVersion) {
        return std::nullopt;
    }
    PerformancePreset preset = makeDefaultPreset();
    if (obj->hasProperty("name")) {
        preset.name = obj->getProperty("name").toString();
    }
    const auto uuid = obj->getProperty("uuid");
    if (uuid.isString() && uuid.toString().trim().isNotEmpty()) {
        preset.uuid = uuid.toString().trim();
    } else {
        DP_LOG_WARN("[Preset] admission rejected: missing or invalid permanent identity");
        return std::nullopt;
    }

    // --- layout ---
    auto layoutVar = obj->getProperty("layout");
    if (layoutVar.isObject()) {
        auto* lo = layoutVar.getDynamicObject();
        if (lo != nullptr) {
            preset.layout.id = lo->getProperty("id").toString();
            preset.layout.name = lo->getProperty("name").toString();

            auto bindingsVar = lo->getProperty("bindings");
            if (bindingsVar.isArray()) {
                preset.layout.bindings.clear();
                std::unordered_set<int> seenKeyCodes;
                for (const auto& bv : *bindingsVar.getArray()) {
                    auto bindingOpt = varToKeyBinding(bv);
                    if (!bindingOpt.has_value()) {
                        DP_LOG_ERROR("[Preset] admission rejected: contains unsupported or invalid key binding");
                        return std::nullopt;
                    }
                    if (!seenKeyCodes.insert(bindingOpt->keyCode).second) {
                        DP_LOG_ERROR("[Preset] admission rejected: duplicate physical key code");
                        return std::nullopt;
                    }
                    preset.layout.bindings.push_back(*bindingOpt);
                }
            }

            // Phase 34-B: round-trip the four KeyGroups so user-tuned octave /
            // transpose / channel overrides survive preset load/save.
            auto groupsVar = lo->getProperty("groups");
            if (groupsVar.isArray()) {
                const auto* arr = groupsVar.getArray();
                const auto count = juce::jmin(arr->size(), static_cast<int>(preset.layout.groups.size()));
                for (int i = 0; i < count; ++i) {
                    preset.layout.groups[static_cast<std::size_t>(i)] = varToKeyGroup((*arr)[i]);
                }
            }
            if (lo->hasProperty("activeGroupIndex")) {
                preset.layout.activeGroupIndex = static_cast<std::uint8_t>(readClampedInt(
                    lo->getProperty("activeGroupIndex"), 0, static_cast<int>(preset.layout.groups.size()) - 1, 0));
            }
            if (lo->hasProperty("regionA_channel")) {
                preset.layout.regionA.channel = static_cast<std::uint8_t>(
                    readClampedInt(lo->getProperty("regionA_channel"), 0, 16, preset.layout.regionA.channel));
            }
            if (lo->hasProperty("regionA_transpose")) {
                preset.layout.regionA.transposeOffset = static_cast<std::int8_t>(readClampedInt(
                    lo->getProperty("regionA_transpose"), -12, 12, preset.layout.regionA.transposeOffset));
            }
            if (lo->hasProperty("regionA_octave")) {
                preset.layout.regionA.octaveShift = static_cast<std::int8_t>(
                    readClampedInt(lo->getProperty("regionA_octave"), -3, 3, preset.layout.regionA.octaveShift));
            }
            if (lo->hasProperty("regionB_channel")) {
                preset.layout.regionB.channel = static_cast<std::uint8_t>(
                    readClampedInt(lo->getProperty("regionB_channel"), 0, 16, preset.layout.regionB.channel));
            }
            if (lo->hasProperty("regionB_transpose")) {
                preset.layout.regionB.transposeOffset = static_cast<std::int8_t>(readClampedInt(
                    lo->getProperty("regionB_transpose"), -12, 12, preset.layout.regionB.transposeOffset));
            }
            if (lo->hasProperty("regionB_octave")) {
                preset.layout.regionB.octaveShift = static_cast<std::int8_t>(
                    readClampedInt(lo->getProperty("regionB_octave"), -3, 3, preset.layout.regionB.octaveShift));
            }
        }
    }
    // Fallback: id/name from top-level if layout section absent
    if (preset.layout.id.isEmpty()) {
        preset.layout.id = "user.preset." + sanitisePresetFileName(preset.name);
    }
    if (preset.layout.name.isEmpty()) {
        preset.layout.name = preset.name;
    }

    // --- channelMatrix ---
    preset.channelMatrix = varToChannelMatrix(obj->getProperty("channelMatrix"));
    // --- acoustics ---
    auto acVar = obj->getProperty("acoustics");
    if (acVar.isObject()) {
        if (auto* aco = acVar.getDynamicObject()) {
            const auto applyFloat = [&](PianoAcousticId id, float& target) {
                const auto key = acousticPresetKey(id);
                if (!aco->hasProperty(key)) {
                    return;
                }
                const auto value = readFiniteNumber(aco->getProperty(key), std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(value)) {
                    return;
                }
                target = static_cast<float>(clampAcousticPresetValue(id, value));
            };
            const auto applyDouble = [&](PianoAcousticId id, double& target) {
                const auto key = acousticPresetKey(id);
                if (!aco->hasProperty(key)) {
                    return;
                }
                const auto value = readFiniteNumber(aco->getProperty(key), std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(value)) {
                    return;
                }
                target = clampAcousticPresetValue(id, value);
            };
            const auto applyBool = [&](PianoAcousticId id, bool& target) {
                const auto key = acousticPresetKey(id);
                if (aco->hasProperty(key)) {
                    target = readBool(aco->getProperty(key), target);
                }
            };
            const auto applyEnum = [&](PianoAcousticId id, auto& target) {
                const auto key = acousticPresetKey(id);
                if (!aco->hasProperty(key)) {
                    return;
                }
                // 先走有限 double 域，避免 1e400 等 var 直接转 int（UB）。
                const auto raw = readFiniteNumber(aco->getProperty(key), std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(raw)) {
                    return;
                }
                const auto clamped = clampAcousticPresetValue(id, raw);
                target = static_cast<std::remove_reference_t<decltype(target)>>(static_cast<int>(clamped));
            };

            applyFloat(PianoAcousticId::brightness, preset.brightness);
            applyFloat(PianoAcousticId::hammerHardness, preset.hammerHardness);
            if (aco->hasProperty(acousticPresetKey(PianoAcousticId::hammerVoicing))) {
                auto voicing = preset.hammerVoicing;
                if (!devpiano::audio::hammerVoicingFromVar(
                        aco->getProperty(acousticPresetKey(PianoAcousticId::hammerVoicing)), voicing)) {
                    DP_LOG_ERROR("[Preset] admission rejected: invalid hammer voicing");
                    return std::nullopt;
                }
                preset.hammerVoicing = voicing;
            }
            applyFloat(PianoAcousticId::resonance, preset.resonance);
            applyEnum(PianoAcousticId::lidPosition, preset.lidPosition);
            applyEnum(PianoAcousticId::touchVelocityCurve, preset.touchVelocityCurve);
            applyBool(PianoAcousticId::unaCorda, preset.unaCorda);
            const auto temperamentKey = acousticPresetKey(PianoAcousticId::temperament);
            if (aco->hasProperty(temperamentKey)) {
                preset.temperament = devpiano::audio::TemperamentEngine::fromIdentifier(
                    aco->getProperty(temperamentKey).toString().toStdString());
            }
            applyDouble(PianoAcousticId::referencePitchA4, preset.referencePitchA4);
            const auto perspectiveKey = acousticPresetKey(PianoAcousticId::soundPerspective);
            if (aco->hasProperty(perspectiveKey)) {
                preset.soundPerspective = devpiano::audio::PerspectiveProcessor::fromIdentifier(
                    aco->getProperty(perspectiveKey).toString().toStdString());
            }
            const auto reverbSpaceKey = acousticPresetKey(PianoAcousticId::reverbSpace);
            if (aco->hasProperty(reverbSpaceKey)) {
                preset.reverbSpace = devpiano::audio::RoomReverbEngine::fromIdentifier(
                    aco->getProperty(reverbSpaceKey).toString().toStdString());
            }
            applyFloat(PianoAcousticId::reverbWet, preset.reverbWet);
            applyFloat(PianoAcousticId::pedalNoiseLevel, preset.pedalNoiseLevel);
            applyFloat(PianoAcousticId::feltAgeingAmount, preset.feltAgeingAmount);
            applyBool(PianoAcousticId::stretchTuningEnabled, preset.stretchTuningEnabled);
            applyFloat(PianoAcousticId::duplexResonance, preset.duplexResonance);
        }
    }
    // --- layers (Phase 38-5) ---
    auto layersVar = obj->getProperty("layers");
    if (!layersVar.isObject() && acVar.isObject() && acVar.getDynamicObject() != nullptr
        && acVar.getDynamicObject()->hasProperty("layers")) {
        layersVar = acVar.getDynamicObject()->getProperty("layers");
    }
    if (layersVar.isObject()) {
        if (auto* lay = layersVar.getDynamicObject()) {
            if (lay->hasProperty("enabled")) {
                preset.layers.enabled = readBool(lay->getProperty("enabled"), preset.layers.enabled);
            }
            if (lay->hasProperty("pianoEnabled")) {
                preset.layers.pianoEnabled = readBool(lay->getProperty("pianoEnabled"), preset.layers.pianoEnabled);
            }
            if (lay->hasProperty("pluginEnabled")) {
                preset.layers.pluginEnabled = readBool(lay->getProperty("pluginEnabled"), preset.layers.pluginEnabled);
            }
            if (lay->hasProperty("pianoGain")) {
                preset.layers.pianoGain
                    = readClampedFloat(lay->getProperty("pianoGain"), 0.0f, 1.0f, preset.layers.pianoGain);
            }
            if (lay->hasProperty("pluginGain")) {
                preset.layers.pluginGain
                    = readClampedFloat(lay->getProperty("pluginGain"), 0.0f, 1.0f, preset.layers.pluginGain);
            }
        }
    }

    // --- keyboard ---
    auto kbVar = obj->getProperty("keyboard");
    if (kbVar.isObject()) {
        auto* kbo = kbVar.getDynamicObject();
        if (kbo != nullptr) {
            if (kbo->hasProperty("keySignature")) {
                preset.keySignature = readClampedInt(kbo->getProperty("keySignature"), -7, 7, preset.keySignature);
            }
            if (kbo->hasProperty("midiTranspose")) {
                preset.midiTranspose = readBool(kbo->getProperty("midiTranspose"), preset.midiTranspose);
            }
            if (kbo->hasProperty("colourMode")) {
                preset.colourMode = static_cast<devpiano::ui::KeyColourMode>(readClampedInt(
                    kbo->getProperty("colourMode"), 0, static_cast<int>(devpiano::ui::KeyColourMode::harmony),
                    static_cast<int>(preset.colourMode)));
            }
            if (kbo->hasProperty("noteDisplay")) {
                preset.noteDisplay = static_cast<devpiano::ui::NoteDisplayMode>(readClampedInt(
                    kbo->getProperty("noteDisplay"), 0, static_cast<int>(devpiano::ui::NoteDisplayMode::noteName),
                    static_cast<int>(preset.noteDisplay)));
            }
            if (kbo->hasProperty("fadeSpeed")) {
                const auto fade = readClampedFloat(kbo->getProperty("fadeSpeed"), 0.0f, 1.0f, preset.fadeSpeed);
                preset.fadeSpeed = devpiano::ui::KeyboardSettings::clampFadeSpeed(fade);
            }
            if (kbo->hasProperty("previewAlpha")) {
                preset.previewAlpha
                    = readClampedFloat(kbo->getProperty("previewAlpha"), 0.0f, 1.0f, preset.previewAlpha);
            }
            // customKeyLabels (sparse array)
            auto labelsVar = kbo->getProperty("customKeyLabels");
            if (labelsVar.isArray()) {
                auto* arr = labelsVar.getArray();
                auto count = std::min(arr->size(), 128);
                for (int i = 0; i < count; ++i) {
                    preset.customKeyLabels[static_cast<std::size_t>(i)] = (*arr)[i].toString();
                }
            }

            // customKeyColours (sparse array of "AARRGGBB" hex)
            auto coloursVar = kbo->getProperty("customKeyColours");
            if (coloursVar.isArray()) {
                auto* arr = coloursVar.getArray();
                auto count = std::min(arr->size(), 128);
                for (int i = 0; i < count; ++i) {
                    preset.customKeyColours[static_cast<std::size_t>(i)] = argbHexToColour((*arr)[i].toString());
                }
            }
        }
    }

    return preset;
}

std::optional<PerformancePreset> loadPreset(const juce::File& path) {
    if (!path.existsAsFile() || path.getSize() > kMaxPresetFileSizeBytes) {
        return std::nullopt;
    }

    auto raw = path.loadFileAsString();
    if (raw.isEmpty()) {
        return std::nullopt;
    }

    juce::var jsonResult;
    // ERR-007: JUCE JSON::parse returns Result
    const auto parseResult = juce::JSON::parse(raw, jsonResult);
    if (parseResult.failed()) {
        DP_LOG_WARN("[Preset] JSON parse failed: " + parseResult.getErrorMessage());
        return std::nullopt;
    }

    return performancePresetFromVar(jsonResult);
}

// ---- Save ----

namespace {
bool writePresetData(const PerformancePreset& preset, const juce::File& path) {
    const auto varObj = performancePresetToVar(preset);
    auto jsonString = juce::JSON::toString(varObj);
    if (jsonString.isEmpty()) {
        return false;
    }

    juce::FileOutputStream output(path);
    if (!output.openedOk() || !output.writeText(jsonString, false, false, nullptr)) {
        return false;
    }
    output.flush();
    return output.getStatus().wasOk();
}
}

bool savePreset(const PerformancePreset& preset, const juce::File& path) {
    if (path == juce::File()) {
        return false;
    }
    for (const auto& binding : preset.layout.bindings) {
        if (binding.action.trigger != devpiano::core::KeyTrigger::keyDown) {
            DP_LOG_ERROR(
                "[Preset] save rejected: preset contains unsupported key binding trigger; only 'keyDown' is supported");
            return false;
        }
    }
    auto targetFile = path;
    if (!targetFile.hasFileExtension(kPresetFileExtension)) {
        targetFile = targetFile.withFileExtension(kPresetFileExtension);
    }

    auto dir = targetFile.getParentDirectory();
    if (!dir.exists() && !dir.createDirectory()) {
        return false;
    }
    auto presetToSave = preset;
    if (presetToSave.uuid.trim().isEmpty()) {
        presetToSave.uuid = juce::Uuid().toDashedString();
    }

    juce::TemporaryFile tempFile(targetFile);
    if (!writePresetData(presetToSave, tempFile.getFile())) {
        return false;
    }
    return tempFile.overwriteTargetFileWithTemporary();
}

// ---- Rename ----

PresetRenameResult renamePreset(const juce::String& oldName, const juce::String& newName, bool allowOverwriteExisting,
                                const juce::File& dir) {
    const auto trimmedOld = oldName.trim();
    const auto trimmedNew = newName.trim();
    if (trimmedOld.isEmpty() || trimmedNew.isEmpty()) {
        return PresetRenameResult::invalidName;
    }

    const auto oldFile = resolvePresetFile(trimmedOld, dir);
    if (!oldFile.existsAsFile()) {
        return PresetRenameResult::sourceNotFound;
    }

    const auto presetOpt = loadPreset(oldFile);
    if (!presetOpt.has_value()) {
        return PresetRenameResult::sourceNotFound;
    }

    const auto newFile = resolvePresetFile(trimmedNew, dir);

    const bool isSamePath = oldFile == newFile;

    if (!isSamePath && newFile.existsAsFile() && !allowOverwriteExisting) {
        return PresetRenameResult::targetAlreadyExists;
    }

    auto updatedPreset = *presetOpt;
    updatedPreset.name = trimmedNew;
    updatedPreset.layout.name = trimmedNew;

    juce::TemporaryFile temporaryTarget(newFile);
    if (!writePresetData(updatedPreset, temporaryTarget.getFile())) {
        return PresetRenameResult::saveFailed;
    }

    if (isSamePath) {
        return temporaryTarget.overwriteTargetFileWithTemporary() ? PresetRenameResult::success
                                                                  : PresetRenameResult::saveFailed;
    }

    const auto stagedSource = dir.getNonexistentChildFile(
        oldFile.getFileName() + ".staging." + juce::Uuid().toDashedString(), ".tmp", false);
    if (!oldFile.moveFileTo(stagedSource)) {
        return PresetRenameResult::sourceMoveFailed;
    }

    if (!temporaryTarget.overwriteTargetFileWithTemporary()) {
        if (oldFile.exists() || !stagedSource.moveFileTo(oldFile)) {
            DP_LOG_ERROR("[Preset] rename rollback failed; original source retained at: "
                         + stagedSource.getFullPathName());
            return PresetRenameResult::sourceRestoreFailed;
        }
        return PresetRenameResult::saveFailed;
    }

    if (stagedSource != newFile && !stagedSource.deleteFile()) {
        DP_LOG_WARN("[Preset] rename committed; original source backup retained at: " + stagedSource.getFullPathName());
    }

    return PresetRenameResult::success;
}

void applyAcousticSettingsToPreset(PerformancePreset& preset, const SettingsModel::PerformanceSettingsView& settings) {
    preset.brightness = settings.pianoBrightness;
    preset.hammerHardness = settings.pianoHammerHardness;
    preset.hammerVoicing = settings.hammerVoicing;
    preset.resonance = settings.pianoResonance;
    preset.stretchTuningEnabled = settings.stretchTuningEnabled;
    preset.duplexResonance = settings.duplexResonance;
    preset.lidPosition = settings.lidPosition;
    preset.touchVelocityCurve = settings.touchVelocityCurve;
    preset.unaCorda = settings.unaCorda;
    preset.temperament = settings.temperament;
    preset.referencePitchA4 = settings.referencePitchA4;
    preset.soundPerspective = settings.soundPerspective;
    preset.reverbSpace = settings.reverbSpace;
    preset.reverbWet = settings.reverbWet;
    preset.pedalNoiseLevel = settings.pedalNoiseLevel;
    preset.feltAgeingAmount = settings.feltAgeingAmount;
    preset.layers = settings.layers;
}

SettingsModel::PerformanceSettingsView acousticSettingsFromPreset(const PerformancePreset& preset) {
    SettingsModel::PerformanceSettingsView settings;
    settings.pianoBrightness = preset.brightness;
    settings.pianoHammerHardness = preset.hammerHardness;
    settings.hammerVoicing = preset.hammerVoicing;
    settings.pianoResonance = preset.resonance;
    settings.stretchTuningEnabled = preset.stretchTuningEnabled;
    settings.duplexResonance = preset.duplexResonance;
    settings.lidPosition = preset.lidPosition;
    settings.touchVelocityCurve = preset.touchVelocityCurve;
    settings.unaCorda = preset.unaCorda;
    settings.temperament = preset.temperament;
    settings.referencePitchA4 = preset.referencePitchA4;
    settings.soundPerspective = preset.soundPerspective;
    settings.reverbSpace = preset.reverbSpace;
    settings.reverbWet = preset.reverbWet;
    settings.pedalNoiseLevel = preset.pedalNoiseLevel;
    settings.feltAgeingAmount = preset.feltAgeingAmount;
    settings.layers = preset.layers;
    return settings;
}

PerformancePreset presetWithAcousticWorkState(const PerformancePreset& preset,
                                              const SettingsModel::PerformanceSettingsView& workState) {
    auto result = preset;
    applyAcousticSettingsToPreset(result, workState);
    return result;
}

void applyAcousticSettingsToModel(const PerformancePreset& preset, SettingsModel& model) {
    const auto settings = acousticSettingsFromPreset(preset);
    // 提交路径是外部预设进入模型前的最后一道边界：文件加载已限幅，但内存
    // 预设（公开 applyPresetData、录制回放构造）也必须收敛到描述符范围，
    // 否则 Settings 与自行限幅的 AudioEngine 会持有不同数值。
    const auto clamped = [](PianoAcousticId id, double value) { return clampAcousticPresetValue(id, value); };
    model.pianoBrightness = static_cast<float>(clamped(PianoAcousticId::brightness, settings.pianoBrightness));
    model.pianoHammerHardness
        = static_cast<float>(clamped(PianoAcousticId::hammerHardness, settings.pianoHammerHardness));
    model.hammerVoicing = settings.hammerVoicing;
    model.pianoResonance = static_cast<float>(clamped(PianoAcousticId::resonance, settings.pianoResonance));
    model.stretchTuningEnabled = settings.stretchTuningEnabled;
    model.duplexResonance = static_cast<float>(clamped(PianoAcousticId::duplexResonance, settings.duplexResonance));
    model.lidPosition = static_cast<SettingsModel::LidPosition>(
        static_cast<int>(clamped(PianoAcousticId::lidPosition, static_cast<int>(settings.lidPosition))));
    model.touchVelocityCurve = static_cast<devpiano::input::TouchVelocityCurve>(
        static_cast<int>(clamped(PianoAcousticId::touchVelocityCurve, static_cast<int>(settings.touchVelocityCurve))));
    model.unaCorda = settings.unaCorda;
    model.temperament = static_cast<devpiano::audio::Temperament>(
        static_cast<int>(clamped(PianoAcousticId::temperament, static_cast<int>(settings.temperament))));
    model.referencePitchA4 = clamped(PianoAcousticId::referencePitchA4, settings.referencePitchA4);
    model.soundPerspective = static_cast<devpiano::audio::SoundPerspective>(
        static_cast<int>(clamped(PianoAcousticId::soundPerspective, static_cast<int>(settings.soundPerspective))));
    model.reverbSpace = static_cast<devpiano::audio::ReverbSpace>(
        static_cast<int>(clamped(PianoAcousticId::reverbSpace, static_cast<int>(settings.reverbSpace))));
    model.reverbWet = static_cast<float>(clamped(PianoAcousticId::reverbWet, settings.reverbWet));
    model.pedalNoiseLevel = static_cast<float>(clamped(PianoAcousticId::pedalNoiseLevel, settings.pedalNoiseLevel));
    model.feltAgeingAmount = static_cast<float>(clamped(PianoAcousticId::feltAgeingAmount, settings.feltAgeingAmount));
    model.layers = settings.layers;
}

// ---- Directory scanning ----

std::vector<PerformancePreset> scanPresetDirectory(const juce::File& dir) {
    if (!dir.exists()) {
        return {};
    }

    std::vector<PerformancePreset> results;
    std::unordered_set<std::string> seenUuids;

    // 目录枚举顺序依赖平台；先按完整路径排序，让重复 UUID 时幸存的
    // 文件固定为字典序最小者，行为可复现。
    std::vector<juce::File> presetFiles;
    for (const auto& entry : dir.findChildFiles(juce::File::TypesOfFileToFind::findFiles, false,
                                                "*" + juce::String(kPresetFileExtension))) {
        presetFiles.push_back(entry);
    }
    std::ranges::sort(presetFiles, [](const juce::File& a, const juce::File& b) {
        const auto compared = a.getFullPathName().compareIgnoreCase(b.getFullPathName());
        return compared != 0 ? compared < 0 : a.getFullPathName() < b.getFullPathName();
    });

    for (const auto& entry : presetFiles) {
        auto loaded = loadPreset(entry);
        if (loaded.has_value()) {
            const auto uuidStr = loaded->uuid.toStdString();
            if (!uuidStr.empty() && !seenUuids.insert(uuidStr).second) {
                DP_LOG_WARN("[Preset] Duplicate preset UUID rejected from cache: " + loaded->uuid
                            + " in file: " + entry.getFullPathName());
                continue;
            }
            results.push_back(*loaded);
        }
    }

    std::ranges::sort(results, [](const PerformancePreset& a, const PerformancePreset& b) {
        return a.name.compareIgnoreCase(b.name) < 0;
    });

    return results;
}
// ---- Built-in defaults ----

PerformancePreset makeDefaultPreset() {
    PerformancePreset preset;
    preset.uuid = "d226a702-8342-5184-87c7-9852be35aa65";
    preset.name = "Default";
    preset.layout = devpiano::core::makeDefaultKeyboardLayout();
    preset.layout.id = "default.preset.builtin";
    preset.layout.name = "Default";
    // channelMatrix stays default (all zeroes, inactive)
    // keyboard stays default (classic colour, doReMi display, etc.)
    return preset;
}

} // namespace devpiano::layout
