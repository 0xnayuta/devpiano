#pragma once

#include <juce_core/juce_core.h>
#include <optional>
#include <string>

#include "Recording/RecordingEngine.h"

namespace devpiano::recording {

// --- .devpiano JSON format constants ---

namespace performance_file {
constexpr int currentVersion = 4;
constexpr const char* formatIdentifier = "devpiano-performance";

// Top-level keys
constexpr const char* keyVersion = "version";
constexpr const char* keyFormat = "format";
constexpr const char* keySampleRate = "sampleRate";
constexpr const char* keyLengthSamples = "lengthSamples";
constexpr const char* keyMetadata = "metadata";
constexpr const char* keyEvents = "events";
constexpr const char* keyPresets = "presets";
// Metadata keys
constexpr const char* keyCreatedAt = "createdAt";
constexpr const char* keyTitle = "title";
constexpr const char* keyNotes = "notes";

// Event keys
constexpr const char* keyTimestampSamples = "timestampSamples";
constexpr const char* keyEventType = "type";
constexpr const char* keySource = "source";
constexpr const char* keyMidiData = "midiData";
constexpr const char* keyPresetId = "presetId";

// Source enum strings
constexpr const char* sourceComputerKeyboard = "computerKeyboard";
constexpr const char* sourceRealtimeMidiBuffer = "realtimeMidiBuffer";
constexpr const char* sourcePlayback = "playback";

// Event type strings
constexpr const char* eventTypeMidi = "midi";
constexpr const char* eventTypePresetChange = "presetChange";
} // namespace performance_file

// --- Metadata for .devpiano files ---

struct PerformanceFileMetadata {
    juce::String createdAt; // ISO 8601
    juce::String title;
    juce::String notes;
};

struct LoadedPerformanceFile {
    RecordingTake take;
    PerformanceFileMetadata metadata;
};

// --- Save / Load API ---

// Serialise a RecordingTake to a .devpiano JSON file.
// Returns true on success.
bool savePerformanceFile(const RecordingTake& take, const juce::File& destinationFile,
                         const PerformanceFileMetadata& metadata = {});

// Deserialise a .devpiano JSON file into a RecordingTake.
// Returns std::nullopt on failure (parse error, wrong format, missing fields).
std::optional<RecordingTake> loadPerformanceFile(const juce::File& sourceFile);

// Read and parse a .devpiano file once, returning both the take and metadata.
// This is the consumer path for opening a performance file: the take and
// metadata come from the same parse, so an intervening file replacement cannot
// produce a mixed pair.
std::optional<LoadedPerformanceFile> loadPerformanceFileWithMetadata(const juce::File& sourceFile);

// Load only the metadata block from a .devpiano file without parsing events.
// Returns std::nullopt if the file cannot be read or has an invalid format.
std::optional<PerformanceFileMetadata> loadPerformanceFileMetadata(const juce::File& sourceFile);

// --- Low-level serialisation (for testing / reuse) ---

// Serialise a RecordingTake to a JSON string.
juce::String serialiseTakeToJson(const RecordingTake& take, const PerformanceFileMetadata& metadata = {});

// Deserialise a JSON string into a RecordingTake.
// Returns std::nullopt on failure.
std::optional<RecordingTake> deserialiseTakeFromJson(const juce::String& json);

} // namespace devpiano::recording
