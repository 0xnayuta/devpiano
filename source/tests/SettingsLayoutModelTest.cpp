#include <JuceHeader.h>

#include "Audio/PianoAcousticParameterDescriptors.h"
#include "Settings/SettingsComponent.h"
#include "Settings/SettingsModel.h"
#include "Settings/jive/SettingsLayoutModel.h"
#include "TestHelpers.h"
#include "UI/jive/DesignTokens.h"
#include "UI/jive/JiveBuilderHelpers.h"
#include "UI/jive/JiveUtils.h"
#include "UI/jive/StyleCatalog.h"

namespace {
using namespace devpiano::ui::jive;

juce::Component* findComponentInTree(juce::Component& root, const juce::String& id) {
    if (root.getComponentID() == id) {
        return &root;
    }
    for (int i = 0; i < root.getNumChildComponents(); ++i) {
        if (auto* found = findComponentInTree(*root.getChildComponent(i), id)) {
            return found;
        }
    }
    return nullptr;
}
} // namespace

class SettingsLayoutModelTest final : public juce::UnitTest {
public:
    SettingsLayoutModelTest()
        : juce::UnitTest("SettingsLayoutModel", "DevPiano/UI") {
    }

    void runTest() override {
        devpiano::ui::jive::StyleCatalog::get().reset();
        devpiano::jive::DesignTokens::get().reset();

        testInterpretationAndComponentLookup();
        devpiano::test::drainMessages(2);
        testSettingsLayoutAutoHeightGrowsWithContent();
        devpiano::test::drainMessages(2);
        testSettingsComponentRefreshTextsPreservesScroll();
        devpiano::test::drainMessages(2);
        testSettingsRightColumnStableAcrossRefreshTexts();
        devpiano::test::drainMessages(2);
        testSettingsComponentMouseWheelIsolation();
        devpiano::test::drainMessages(2);
        testAcousticPercentSliderRoundTripsThroughModel();
        devpiano::test::drainMessages(2);
    }

private:
    void testInterpretationAndComponentLookup() {
        beginTest("Interpretation and dynamic component lookup from SettingsLayoutModel");

        auto tree = devpiano::ui::jive::makeSettingsLayoutTree();

        ::jive::Interpreter interpreter;
        auto& factory = interpreter.getComponentFactory();

        factory.set("ListEditor", [] {
            auto ed = std::make_unique<juce::TextEditor>();
            ed->setMultiLine(true);
            return ed;
        });

        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree rootItem = interpreter.interpret(tree);
        expect(rootItem != nullptr);

        if (rootItem != nullptr) {
            // Verify component lookup for all major controls
            auto* devTypeCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "audio-device-type-combo"));
            expect(devTypeCombo != nullptr);
            auto* outputCombo
                = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "audio-output-device-combo"));
            expect(outputCombo != nullptr);

            auto* channelsCombo
                = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "audio-active-channels-combo"));
            expect(channelsCombo != nullptr);

            auto* testBtn = dynamic_cast<juce::Button*>(findComponentById(*rootItem, "audio-test-button"));
            expect(testBtn != nullptr);
            auto* sampleRateCombo
                = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "audio-sample-rate-combo"));
            expect(sampleRateCombo != nullptr);

            auto* bufferSizeCombo
                = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "audio-buffer-size-combo"));
            expect(bufferSizeCombo != nullptr);
            auto* voiceCountCombo
                = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "piano-voice-count-combo"));
            expect(voiceCountCombo != nullptr);

            auto* asioBtn = dynamic_cast<juce::Button*>(findComponentById(*rootItem, "asio-control-panel-button"));
            expect(asioBtn != nullptr);
            auto* ksCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "key-signature-combo"));
            expect(ksCombo != nullptr);

            auto* midiTranspose
                = dynamic_cast<juce::ToggleButton*>(findComponentById(*rootItem, "midi-transpose-toggle"));
            expect(midiTranspose != nullptr);

            for (int ch = 0; ch < 16; ++ch) {
                auto* cb
                    = dynamic_cast<juce::ToggleButton*>(findComponentById(*rootItem, "follow-key-" + juce::String(ch)));
                expect(cb != nullptr);
                if (cb != nullptr) {
                    expectEquals(cb->getButtonText(), "Ch" + juce::String(ch + 1));
                }
            }

            auto* colourCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "colour-mode-combo"));
            expect(colourCombo != nullptr);

            auto* noteCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "note-display-combo"));
            expect(noteCombo != nullptr);

            auto* fadeSlider = dynamic_cast<juce::Slider*>(findComponentById(*rootItem, "fade-speed-slider"));
            expect(fadeSlider != nullptr);

            auto* filterCb
                = dynamic_cast<juce::ToggleButton*>(findComponentById(*rootItem, "instrument-filter-toggle"));
            expect(filterCb != nullptr);

            auto* langCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "language-combo"));
            expect(langCombo != nullptr);
            auto* sustainCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "sustain-policy-combo"));
            expect(sustainCombo != nullptr);
            auto* lidCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "lid-position-combo"));
            expect(lidCombo != nullptr);
            auto* curveCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "touch-curve-combo"));
            expect(curveCombo != nullptr);
            auto* reverbCombo = dynamic_cast<juce::ComboBox*>(findComponentById(*rootItem, "reverb-space-combo"));
            expect(reverbCombo != nullptr);

            auto* pedalSlider = dynamic_cast<juce::Slider*>(findComponentById(*rootItem, "pedal-noise-slider"));
            expect(pedalSlider != nullptr);
            auto* feltSlider = dynamic_cast<juce::Slider*>(findComponentById(*rootItem, "felt-ageing-slider"));
            expect(feltSlider != nullptr);
            auto* diagEd = dynamic_cast<juce::TextEditor*>(findComponentById(*rootItem, "diagnostics-editor"));
            expect(diagEd != nullptr);
            if (diagEd != nullptr) {
                expect(diagEd->isMultiLine());
            }
            auto* openLogBtn = dynamic_cast<juce::Button*>(findComponentById(*rootItem, "open-log-dir-button"));
            expect(openLogBtn != nullptr);

            auto* saveBtn = dynamic_cast<juce::Button*>(findComponentById(*rootItem, "save-button"));
            expect(saveBtn != nullptr);
            auto* hintLabel = findComponentById(*rootItem, "group-override-hint-label");
            expect(hintLabel != nullptr);
        }
    }

    void testSettingsLayoutAutoHeightGrowsWithContent() {
        beginTest("Settings layout auto height grows with added rows");

        const auto measure = [this](juce::ValueTree tree) -> std::pair<int, int> {
            devpiano::ui::ViewHost host;
            host.registerDefaultComponents();
            // tree 只在此处消费一次，直接移入避免按值参数的额外拷贝。
            expect(host.loadLayout(std::move(tree), true));
            host.fitToContent(680);

            auto* root = host.getRootComponent();
            auto* saveRow = host.find<juce::Component>("save-action-row");
            expect(root != nullptr);
            expect(saveRow != nullptr);
            return { root != nullptr ? root->getHeight() : 0, saveRow != nullptr ? saveRow->getHeight() : 0 };
        };

        auto baselineTree = devpiano::ui::jive::makeSettingsLayoutTree();
        auto expandedTree = devpiano::ui::jive::makeSettingsLayoutTree();
        auto audioContent = findNodeById(expandedTree, "audio-device-content");
        expect(audioContent.isValid());
        if (audioContent.isValid()) {
            auto probeCombo = node("ComboBox", "auto-height-probe-combo");
            probeCombo.setProperty("width", 300, nullptr);
            probeCombo.setProperty("height", 24, nullptr);
            audioContent.appendChild(settingRow("Probe:", probeCombo, "auto-height-probe-label"), nullptr);
        }

        const auto baseline = measure(std::move(baselineTree));
        const auto expanded = measure(std::move(expandedTree));
        expect(baseline.second >= 36, "baseline save row must not collapse");
        expect(expanded.second >= 36, "expanded save row must not collapse");
        expect(expanded.first > baseline.first, "adding a setting row must increase the measured content height");
    }

    void testSettingsComponentRefreshTextsPreservesScroll() {
        beginTest("SettingsComponent refreshTexts preserves Viewport scroll position");

        juce::AudioDeviceManager dm;
        SettingsModel model;
        auto comp = std::make_unique<SettingsComponent>(dm, nullptr, &model);
        comp->setSize(680, 500);

        devpiano::test::drainMessages(2);
        juce::Viewport* vp = nullptr;
        for (int i = 0; i < comp->getNumChildComponents(); ++i) {
            if (auto* candidate = dynamic_cast<juce::Viewport*>(comp->getChildComponent(i))) {
                vp = candidate;
                break;
            }
        }
        expect(vp != nullptr, "SettingsComponent must contain a Viewport");
        if (vp == nullptr) {
            return;
        }

        auto* contentRoot = vp->getViewedComponent();
        expect(contentRoot != nullptr, "Viewport must own the settings layout root");
        if (contentRoot != nullptr) {
            expect(contentRoot->getHeight() > 0, "settings content must auto-fit its natural height");
            auto* saveRow = findComponentInTree(*contentRoot, "save-action-row");
            auto* saveButton = findComponentInTree(*contentRoot, "save-button");
            expect(saveRow != nullptr);
            expect(saveButton != nullptr);
            if (saveRow != nullptr && saveButton != nullptr) {
                expect(saveRow->getHeight() >= 36, "save action row must not collapse");
                expect(saveButton->getBottom() <= saveRow->getHeight(), "save button must stay inside its row");
            }
        }

        // Scroll the viewport down by 180 pixels
        vp->setViewPosition(0, 180);
        expectEquals(vp->getViewPositionY(), 180, "viewport initial scrolled Y position");

        // Trigger refreshTexts (simulate language switch)
        devpiano::test::drainMessages(2);
        comp->refreshTexts();
        devpiano::test::drainMessages(2);
        expectEquals(vp->getViewPositionY(), 180, "viewport scroll position must be preserved after refreshTexts");
        comp.reset();
        devpiano::test::drainMessages(2);
    }

    void testSettingsRightColumnStableAcrossRefreshTexts() {
        beginTest("SettingsComponent right column stays aligned after refreshTexts");

        juce::AudioDeviceManager dm;
        SettingsModel model;
        auto comp = std::make_unique<SettingsComponent>(dm, nullptr, &model);
        comp->setSize(680, 720);
        devpiano::test::drainMessages(2);

        juce::Viewport* vp = nullptr;
        for (int i = 0; i < comp->getNumChildComponents(); ++i) {
            if (auto* candidate = dynamic_cast<juce::Viewport*>(comp->getChildComponent(i))) {
                vp = candidate;
                break;
            }
        }
        expect(vp != nullptr, "SettingsComponent must contain a Viewport");
        if (vp == nullptr) {
            return;
        }

        const auto partitionComboX = [&]() -> int {
            auto* contentRoot = vp->getViewedComponent();
            if (contentRoot == nullptr) {
                return -1;
            }
            if (auto* combo = findComponentInTree(*contentRoot, "partition-mode-combo")) {
                return combo->getX();
            }
            return -1;
        };

        const auto initialX = partitionComboX();
        expect(initialX > 0, "partition combo must be laid out");

        comp->refreshTexts();
        devpiano::test::drainMessages(2);

        const auto refreshedX = partitionComboX();
        expect(refreshedX > 0, "partition combo must be laid out after refreshTexts");
        expectEquals(refreshedX, initialX, "right column must not shift when the layout is rebuilt");

        comp.reset();
        devpiano::test::drainMessages(2);
    }

    void testSettingsComponentMouseWheelIsolation() {
        beginTest("SettingsComponent mouse wheel isolation on controls vs background");

        juce::AudioDeviceManager dm;
        SettingsModel model;
        auto comp = std::make_unique<SettingsComponent>(dm, nullptr, &model);
        comp->setSize(680, 500);
        devpiano::test::drainMessages(2);

        juce::Viewport* vp = nullptr;
        for (int i = 0; i < comp->getNumChildComponents(); ++i) {
            if (auto* candidate = dynamic_cast<juce::Viewport*>(comp->getChildComponent(i))) {
                vp = candidate;
                break;
            }
        }
        expect(vp != nullptr, "SettingsComponent must contain a Viewport");
        if (vp == nullptr) {
            return;
        }

        vp->setViewPosition(0, 0);
        expectEquals(vp->getViewPositionY(), 0);

        auto makeEvent = [](juce::Component* target) {
            auto source = juce::Desktop::getInstance().getMainMouseSource();
            return juce::MouseEvent(source, {}, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, target, target,
                                    juce::Time::getCurrentTime(), {}, juce::Time::getCurrentTime(), 0, false);
        };

        juce::MouseWheelDetails wheelDetails;
        wheelDetails.deltaY = -1.0f; // Scroll down attempt

        // 1. Simulating mouse wheel event originating from a Slider (e.g. fadeSpeedSlider)
        auto dummySlider = std::make_unique<juce::Slider>();
        comp->mouseWheelMove(makeEvent(dummySlider.get()), wheelDetails);
        expectEquals(vp->getViewPositionY(), 0, "wheel event on slider must NOT scroll the Viewport");

        // 2. Simulating mouse wheel event originating from a ComboBox
        auto dummyCombo = std::make_unique<juce::ComboBox>();
        comp->mouseWheelMove(makeEvent(dummyCombo.get()), wheelDetails);
        expectEquals(vp->getViewPositionY(), 0, "wheel event on combobox must NOT scroll the Viewport");

        // 3. Simulating mouse wheel event originating from background (comp itself)
        comp->mouseWheelMove(makeEvent(comp.get()), wheelDetails);
        expect(vp->getViewPositionY() > 0, "wheel event on background MUST scroll the Viewport");
        comp.reset();
        devpiano::test::drainMessages(2);
    }

    void testAcousticPercentSliderRoundTripsThroughModel() {
        beginTest("percent acoustic slider round-trips model -> display -> model");

        juce::AudioDeviceManager dm;
        SettingsModel model;
        model.reverbWet = 0.37f;
        auto comp = std::make_unique<SettingsComponent>(dm, nullptr, &model);
        comp->setSize(680, 500);
        devpiano::test::drainMessages(2);

        juce::Viewport* vp = nullptr;
        for (int i = 0; i < comp->getNumChildComponents(); ++i) {
            if (auto* candidate = dynamic_cast<juce::Viewport*>(comp->getChildComponent(i))) {
                vp = candidate;
                break;
            }
        }
        expect(vp != nullptr, "SettingsComponent must contain a Viewport");
        if (vp == nullptr || vp->getViewedComponent() == nullptr) {
            return;
        }

        const auto& descriptor = devpiano::audio::pianoAcousticDescriptor(devpiano::audio::PianoAcousticId::reverbWet);
        auto* slider = dynamic_cast<juce::Slider*>(findComponentInTree(
            *vp->getViewedComponent(),
            juce::String(descriptor.settingsUiControlId.data(), descriptor.settingsUiControlId.size())));
        expect(slider != nullptr, "reverb wet slider must exist under its descriptor control id");
        if (slider == nullptr) {
            comp.reset();
            return;
        }

        // 显示域是 0..100，步长 1；模型域保持 0..1。
        expectWithinAbsoluteError(slider->getMinimum(), 0.0, 1e-9);
        expectWithinAbsoluteError(slider->getMaximum(), 100.0, 1e-9);
        expectWithinAbsoluteError(slider->getInterval(), 1.0, 1e-9);
        expectWithinAbsoluteError(slider->getValue(), 37.0, 1e-6);

        // 拖动到 42% 必须只改模型域值，且派生模型值仍落在 [0,1]。
        slider->setValue(42.0, juce::sendNotificationSync);
        devpiano::test::drainMessages(2);
        expectWithinAbsoluteError(model.reverbWet, 0.42f, 1e-6f);

        // 半步值：0.005 在 float 精度下是精确 0.5，应显示 1% 而不是空滑块。
        // refreshTexts 会重建整棵控件树，因此重新查找滑块。
        model.reverbWet = 0.005f;
        comp->refreshTexts();
        devpiano::test::drainMessages(2);
        auto* refreshedViewport = dynamic_cast<juce::Viewport*>(comp->getChildComponent(0));
        expect(refreshedViewport != nullptr && refreshedViewport->getViewedComponent() != nullptr);
        if (refreshedViewport == nullptr || refreshedViewport->getViewedComponent() == nullptr) {
            comp.reset();
            return;
        }
        auto* refreshedSlider = dynamic_cast<juce::Slider*>(findComponentInTree(
            *refreshedViewport->getViewedComponent(),
            juce::String(descriptor.settingsUiControlId.data(), descriptor.settingsUiControlId.size())));
        expect(refreshedSlider != nullptr, "reverb wet slider must survive a rebuild");
        if (refreshedSlider != nullptr) {
            expectWithinAbsoluteError(refreshedSlider->getValue(), 1.0, 1e-6);
        }

        comp.reset();
        devpiano::test::drainMessages(2);
    }
};

static SettingsLayoutModelTest settingsLayoutModelTest;
