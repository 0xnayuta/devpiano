#include "Export/WavExportTask.h"

#include "Diagnostics/Log.h"
#include "Recording/PluginOfflineRenderer.h"
#include "UI/ViewHost.h"
#include "UI/jive/DesignTokens.h"
#include "UI/jive/JiveModalDialog.h"

namespace {

juce::String exportProgressStatus(const juce::String& fileName, int percent) {
    return TRANS("Exporting {0} ... {1}%").replace("{1}", juce::String(percent)).replace("{0}", fileName);
}

struct ProgressContentWrapper final : public juce::Component {
    ProgressContentWrapper(devpiano::ui::ViewHost vh, std::function<void()> onCancelFn)
        : viewHost(std::move(vh))
        , onCancel(std::move(onCancelFn)) {
        if (auto* comp = viewHost.getRootComponent()) {
            addAndMakeVisible(*comp);
        }
        viewHost.fitToContent(380);
        if (auto* comp = viewHost.getRootComponent()) {
            setSize(comp->getWidth(), comp->getHeight());
        }
        setWantsKeyboardFocus(true);
    }

    ~ProgressContentWrapper() override {
        if (!completed && onCancel) {
            onCancel();
        }
        viewHost.reset();
    }

    void markCompleted() noexcept {
        completed = true;
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(devpiano::jive::DesignTokens::get().mainBg());
    }

    void resized() override {
        viewHost.setBounds(getLocalBounds());
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key.isKeyCode(juce::KeyPress::escapeKey)) {
            if (onCancel) {
                onCancel();
            }
            return true;
        }
        return false;
    }
    devpiano::ui::ViewHost viewHost;
    std::function<void()> onCancel;
    bool completed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProgressContentWrapper)
};

} // namespace

// ============================================================================
// WavExportTask Implementation
// ============================================================================

WavExportTask::WavExportTask(devpiano::recording::RecordingTake take_, juce::File destinationFile_,
                             const devpiano::exporting::WavExportOptions& options_,
                             std::unique_ptr<juce::AudioPluginInstance> offlinePlugin_,
                             juce::Component* parentToCentreAround)
    : juce::Thread("WAV Export Thread")
    , take(std::move(take_))
    , destinationFile(std::move(destinationFile_))
    , options(options_)
    , offlinePlugin(std::move(offlinePlugin_))
    , parentComponent(parentToCentreAround) {
}

WavExportTask::~WavExportTask() {
    stopTimer();
    cancelRequested.store(true);
    signalThreadShouldExit();
    stopThread(-1);
    if (activeDialog != nullptr) {
        if (auto* wrapper = dynamic_cast<ProgressContentWrapper*>(activeDialog->getContentComponent())) {
            wrapper->markCompleted();
        }
        activeDialog->exitModalState(0);
        activeDialog = nullptr;
    }
    cleanupPreparedPlugin();
}

void WavExportTask::setProgress(double newProgress) {
    currentProgress.store(juce::jlimit(0.0, 1.0, newProgress));
}

void WavExportTask::setStatusMessage(const juce::String& newStatusMessage) {
    const juce::ScopedLock sl(messageLock);
    currentStatusMessage = newStatusMessage;
}

void WavExportTask::requestCancellation() noexcept {
    cancelRequested.store(true);
    signalThreadShouldExit();
}

bool WavExportTask::isRunning() const noexcept {
    return isThreadRunning() || asyncInFlight.load();
}

void WavExportTask::cleanupPreparedPlugin() noexcept {
    if (offlinePlugin != nullptr && !pluginResourcesReleased.exchange(true)) {
        try {
            offlinePlugin->releaseResources();
        } catch (...) {
            DP_LOG_WARN("[Export] Exception while releasing offline plugin resources");
        }
    }
}

void WavExportTask::startAsync(CompletionCallback onComplete) {
    JUCE_ASSERT_MESSAGE_THREAD

    completionCallback = std::move(onComplete);

    success.store(false);
    cancelRequested.store(false);
    pluginResourcesReleased.store(false);
    asyncInFlight.store(true);
    currentProgress.store(0.0);
    {
        const juce::ScopedLock sl(messageLock);
        currentStatusMessage = exportProgressStatus(destinationFile.getFileName(), 0);
        errorMessage.clear();
    }

    // Build JIVE progress dialog layout
    auto layout = devpiano::ui::jive::JiveModalDialog::makeProgressLayout(
        exportProgressStatus(destinationFile.getFileName(), 0));
    devpiano::ui::ViewHost viewHost;
    viewHost.loadLayout(layout, true);

    if (auto* cancelBtn = viewHost.find<juce::Button>("dialog-cancel-btn")) {
        cancelBtn->onClick = [this] { requestCancellation(); };
    }

    // Start background audio rendering thread
    const bool threadStarted = startThread(juce::Thread::Priority::normal);
    if (!threadStarted) {
        failExport(TRANS("Export failed unexpectedly."));
        startTimer(1);
        return;
    }

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = TRANS("Export WAV");
    opts.dialogBackgroundColour = devpiano::jive::DesignTokens::get().mainBg();
    opts.componentToCentreAround = parentComponent;
    opts.resizable = false;
    opts.escapeKeyTriggersCloseButton = false; // Cancellation handled gracefully via cancelRequested flag

    auto contentWrapper
        = std::make_unique<ProgressContentWrapper>(std::move(viewHost), [this] { requestCancellation(); });

    if (parentComponent != nullptr) {
        contentWrapper->setLookAndFeel(&parentComponent->getLookAndFeel());
    }
    opts.content.setOwned(contentWrapper.release());

    auto* dialog = devpiano::ui::jive::JiveModalDialog::launchWindow(opts);
    activeDialog = dialog;

    startTimerHz(30);
}

bool WavExportTask::runSync() {
    success.store(false);
    cancelRequested.store(false);
    pluginResourcesReleased.store(false);
    currentProgress.store(0.0);
    {
        const juce::ScopedLock sl(messageLock);
        currentStatusMessage = exportProgressStatus(destinationFile.getFileName(), 0);
        errorMessage.clear();
    }

    if (!startThread(juce::Thread::Priority::normal)) {
        failExport(TRANS("Export failed unexpectedly."));
        cleanupPreparedPlugin();
        return false;
    }

    waitForThreadToExit(-1);
    cleanupPreparedPlugin();
    return success.load() && !cancelRequested.load();
}

void WavExportTask::timerCallback() {
    if (isThreadRunning()) {
        if (cancelRequested.load()) {
            if (activeDialog != nullptr) {
                if (auto* wrapper = dynamic_cast<ProgressContentWrapper*>(activeDialog->getContentComponent())) {
                    if (wrapper->viewHost.isValid()) {
                        if (auto* cancelBtn = wrapper->viewHost.find<juce::Button>("dialog-cancel-btn")) {
                            cancelBtn->setEnabled(false);
                        }
                        wrapper->viewHost.setText("progress-status-message", TRANS("Cancelling export..."));
                    }
                }
            }
        } else if (activeDialog != nullptr) {
            if (auto* wrapper = dynamic_cast<ProgressContentWrapper*>(activeDialog->getContentComponent())) {
                if (wrapper->viewHost.isValid()) {
                    juce::String msg;
                    {
                        const juce::ScopedLock sl(messageLock);
                        msg = currentStatusMessage;
                    }
                    wrapper->viewHost.setText("progress-status-message", msg);
                    wrapper->viewHost.setProperty("dialog-progress-bar", "value", currentProgress.load());
                }
            }
        }
        return;
    }

    stopTimer();

    if (activeDialog != nullptr) {
        if (auto* wrapper = dynamic_cast<ProgressContentWrapper*>(activeDialog->getContentComponent())) {
            wrapper->markCompleted();
        }
        activeDialog->exitModalState(0);
        activeDialog = nullptr;
    }

    cleanupPreparedPlugin();
    asyncInFlight.store(false);

    if (completionCallback) {
        auto cb = std::move(completionCallback);
        cb(success.load() && !cancelRequested.load(), getErrorMessage());
        return;
    }
}

void WavExportTask::failExport(const juce::String& errorMsg, bool isCancellation) {
    success.store(false);
    {
        const juce::ScopedLock sl(messageLock);
        errorMessage = isCancellation ? TRANS("Export cancelled.") : errorMsg;
    }
}

void WavExportTask::run() {
    using namespace devpiano::exporting;

    setProgress(0.0);
    setStatusMessage(exportProgressStatus(destinationFile.getFileName(), 0));

    auto isCancelled = [this]() noexcept { return threadShouldExit() || cancelRequested.load(); };

    auto progressCallback = [this, &isCancelled](double p) -> bool {
        setProgress(p);
        const auto percent = static_cast<int>(p * 100.0);
        if (percent % 10 == 0 || p >= 1.0) {
            setStatusMessage(exportProgressStatus(destinationFile.getFileName(), percent));
        }
        return !isCancelled();
    };

    try {
        if (isCancelled()) {
            failExport({}, true);
        } else {
            const bool renderOk = renderTakeThroughInstrumentEndpoint(take, destinationFile, options,
                                                                      offlinePlugin.get(), progressCallback);

            if (renderOk) {
                success.store(true);
            } else {
                const bool dualLayerPluginRequired
                    = (options.layers.enabled && options.layers.pluginEnabled)
                    || std::ranges::any_of(take.presets, [](const auto& p) {
                           return p.acoustic.layers.enabled && p.acoustic.layers.pluginEnabled;
                       });
                juce::String defaultErr;
                if (dualLayerPluginRequired && offlinePlugin == nullptr) {
                    defaultErr = TRANS("Export failed: dual layer requires a hosted plugin instance.");
                } else if (offlinePlugin != nullptr) {
                    defaultErr = TRANS("Export failed during plugin rendering.");
                } else {
                    defaultErr = TRANS("Export failed during built-in synth rendering.");
                }
                failExport(defaultErr, isCancelled());
            }
        }
    } catch (const std::exception& e) {
        DP_LOG_ERROR("[Export] WAV export threw: " + juce::String(e.what()));
        failExport(TRANS("Export failed unexpectedly."));
    } catch (...) {
        DP_LOG_ERROR("[Export] WAV export threw an unknown exception");
        failExport(TRANS("Export failed unexpectedly."));
    }

    if (success.load()) {
        setProgress(1.0);
        setStatusMessage(TRANS("Export complete."));
        DP_LOG_INFO("[Export] WAV exported: " + destinationFile.getFullPathName());
    } else {
        const juce::ScopedLock sl(messageLock);
        DP_LOG_WARN("[Export] WAV export " + errorMessage);
    }
}
