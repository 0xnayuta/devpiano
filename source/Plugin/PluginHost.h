#pragma once

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
// Thread-safety contract:
//   Read-only accessors (getInstance, hasLoadedPlugin, isPrepared, etc.) may
//   be called from the real-time audio callback thread.  All mutation methods
//   (loadPlugin*, prepareToPlay, releaseResources, unloadPlugin, scan*, etc.)
//   MUST be called exclusively from the JUCE message thread, guarded by
//   runPluginActionWithAudioDeviceRebuild (shut down audio → operate →
//   restart audio).  Debug builds enforce this with jassert.
//
//   There is no internal mutex: the audio-device rebuild pause is the sole
//   synchronisation point between writers (message thread) and readers
//   (audio thread).  Any mutation path that does not go through this guard
//   creates an immediate data race.
//
//   Exception: AudioEngine::prepareToPlay may call PluginHost::prepareToPlay
//   from the JUCE audio-device start callback. At that point the previous
//   device has been stopped and the new callback has not started, so no plugin
//   processing overlaps the mutation. Other mutation paths must still use the
//   device-rebuild guard.

class PluginHost {
public:
    using PluginInstanceFactory = std::function<std::unique_ptr<juce::AudioPluginInstance>(
        const juce::PluginDescription&, double, int, juce::String&)>;

    PluginHost();
    ~PluginHost();

    juce::AudioPluginFormatManager& getFormatManager() noexcept {
        return formatManager;
    }
    juce::String getAvailableFormatsDescription() const;
    bool supportsVst3() const;

    juce::FileSearchPath getDefaultVst3SearchPath() const;
    int scanVst3Plugins(const juce::FileSearchPath& searchPath, bool recursive);

    bool beginVst3ScanSession(const juce::FileSearchPath& searchPath, bool recursive);
    bool advanceVst3ScanStep();
    void cancelVst3ScanSession();

    juce::StringArray getKnownPluginNames() const;
    juce::Array<juce::PluginDescription> getKnownPluginDescriptions() const;
    juce::String getLastScanSummary() const;
    int getLastScanPluginCount() const noexcept {
        return lastScanPluginCount;
    }
    int getLastScanFailedCount() const noexcept {
        return lastScanFailedCount;
    }
    bool isCurrentlyScanning() const noexcept {
        return isScanning;
    }

    juce::Array<juce::PluginDescription> addVst3FileToKnownList(const juce::File& vst3File);
    juce::String getScanningPluginName() const noexcept {
        return scanningPluginName;
    }
    using ScanIncrementalCallback = std::function<void(const PluginHost&)>;
    void setScanIncrementalCallback(ScanIncrementalCallback callback) noexcept {
        scanIncrementalCallback = std::move(callback);
    }
    // Files recorded in the dead-man's pedal list, i.e. plugins that crashed a
    // previous scan and are therefore scanned last.
    [[nodiscard]] juce::StringArray getBlacklistedPluginFiles() const;
    // Overrides the dead-man's pedal file location.  Production keeps the
    // default per-user application-data path; tests point this at a temporary
    // directory so crash-recovery behaviour is exercised without touching it.
    void setDeadMansPedalFile(juce::File file);
    std::unique_ptr<juce::XmlElement> createKnownPluginListXml() const;
    bool restoreKnownPluginListFromXml(const juce::XmlElement& xml);
    void markPluginScanSkipped(juce::String reason);

    bool loadPluginByIdentifier(const juce::String& identifier, double initialSampleRate = 48000.0,
                                int initialBufferSize = 128);
    bool loadPluginByDescription(const juce::PluginDescription& description, double initialSampleRate = 48000.0,
                                 int initialBufferSize = 128);
    // Test hook: lets lifecycle tests provide a deterministic plugin instance
    // without a real VST3 binary. Production leaves this empty.
    void setPluginInstanceFactoryForTesting(PluginInstanceFactory factory);
    bool prepareToPlay(double sampleRate, int blockSize);
    void releaseResources();
    void unloadPlugin();

    [[nodiscard]] bool hasLoadedPlugin() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] juce::AudioPluginInstance* getInstance() const noexcept;
    [[nodiscard]] juce::String getCurrentPluginName() const;
    [[nodiscard]] juce::String getCurrentPluginIdentifier() const;
    [[nodiscard]] juce::String getLastLoadError() const;
    [[nodiscard]] double getPreparedSampleRate() const noexcept;
    [[nodiscard]] int getPreparedBlockSize() const noexcept;
    [[nodiscard]] static bool configureDefaultBuses(juce::AudioPluginInstance& instance);
    [[nodiscard]] const juce::PluginDescription* getLoadedPluginDescription() const noexcept;

private:
    juce::AudioPluginFormat* getVst3Format() const;
    juce::File getDeadMansPedalFile() const;

    juce::AudioPluginFormatManager formatManager;
    PluginInstanceFactory pluginInstanceFactory;
    juce::KnownPluginList knownPluginList;
    juce::String lastScanSummary { "VST3 scan not run yet." };
    int lastScanPluginCount = 0;
    int lastScanFailedCount = 0;
    juce::StringArray lastScanFailedFiles;
    juce::String lastLoadError { "No plugin load attempted yet." };
    std::unique_ptr<juce::AudioPluginInstance> pluginInstance;
    std::unique_ptr<juce::PluginDescription> loadedPluginDescription;
    double preparedSampleRate = 48000.0;
    int preparedBlockSize = 128;
    bool prepared = false;
    std::atomic<bool> isScanning { false };
    juce::String scanningPluginName;
    juce::FileSearchPath activeScanPath;
    bool activeScanRecursive = false;
    std::unique_ptr<juce::PluginDirectoryScanner> activeScanner;
    ScanIncrementalCallback scanIncrementalCallback;
    bool scanPersistedSinceLastBegin = false;
    juce::File deadMansPedalFileOverride;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginHost)
};
