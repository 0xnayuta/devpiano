#pragma once

#include "SettingsModel.h"
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <optional>
#include <utility>
class SettingsStore;

// Debounced save helper backing SettingsStore::scheduleSave.
//
// Extracted from the .cpp-local implementation so unit tests can drive
// timerCallback() directly (juce::Timer::timerCallback is public) and verify
// the merge semantics without a running message loop.
class SettingsDebounceTimer final : public juce::Timer {
public:
    explicit SettingsDebounceTimer(SettingsStore& store);

    void setPayload(const SettingsModel& model);
    void start(int ms);
    void cancel();

    void timerCallback() override;

private:
    SettingsStore& store;
    std::optional<SettingsModel> pendingPayload;
};

class SettingsWindowSizeDebounceTimer final : public juce::Timer {
public:
    explicit SettingsWindowSizeDebounceTimer(SettingsStore& store);

    void setSize(int width, int height);
    void start(int ms);
    void cancel();

    void timerCallback() override;

private:
    SettingsStore& store;
    std::optional<std::pair<int, int>> pendingSize;
};

class SettingsStore {
public:
    friend class SettingsWindowSizeDebounceTimer;
    // `options` overrides the storage location; leave empty to use the
    // production location (user application-data directory).  Tests inject a
    // temporary-directory options set to avoid touching real user settings.
    explicit SettingsStore(juce::PropertiesFile::Options options = {});

    // Explicit file constructor (for isolated storage and test harnesses).
    // Directly binds to customFile without relying on ApplicationProperties folder defaults.
    explicit SettingsStore(juce::File customFile);

    void load(SettingsModel& model);
    // Persists synchronously. Returns true if write succeeded.
    bool save(const SettingsModel& model);

    // Debounced save helper (call on UI thread)
    void scheduleSave(const SettingsModel& model, int msDelay = 300);

    // Debounced window-size write. Unlike scheduleSave, this does not snapshot
    // the whole SettingsModel or serialize device/plugin XML on every resize.
    void scheduleWindowSizeSave(int width, int height, int msDelay = 300);

private:
    juce::PropertiesFile::Options storedOptions;
    juce::File customFile;
    std::unique_ptr<juce::ApplicationProperties> appProps;
    std::unique_ptr<juce::PropertiesFile> customPropsFile;
    std::unique_ptr<SettingsDebounceTimer> saverTimer; // created lazily
    std::unique_ptr<class SettingsWindowSizeDebounceTimer> windowSizeTimer; // created lazily

    void ensureProps();
    juce::PropertiesFile& file();
    void writeWindowSizeNow(int width, int height);

    bool writeNow(const SettingsModel& model);
    void readNow(SettingsModel& model);
};
