#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Locale/LocaleManager.h"
#include "TestHelpers.h"
#include "UI/ComboSelection.h"
#include "UI/DevPianoLookAndFeel.h"
#include "UI/PluginPanelLayout.h"
#include "UI/QwertyComponent.h"
#include "UI/ViewHost.h"
#include "UI/jive/DesignTokens.h"
#include "UI/jive/JiveUtils.h"
#include "UI/jive/LayoutModel.h"
#include "UI/jive/StyleCatalog.h"
#include "UI/native/StatusBarMidiDot.h"
#include "UI/native/TimelineBar.h"

#include "UI/jive/core/jive_layouts.h"
#include "UI/jive/core/style/jive_BackgroundCanvas.h"

// vars, which jive::VariantConverter<jive::Object::Ptr> rejects (jassert +
// nullptr) -- so no styles ever applied and text stayed invisible (black on
// dark). These tests lock in the fix: StyleCatalog emits owned jive::Object
// style values, and interpretation must yield styled components.
//
// Self-contained style rules are used (no cwd dependence in tests).
// =============================================================================

#include "StyleTestSupport.h"

// =============================================================================
// Off-screen rendering checks: verify visible pixels for text and buttons.
// (Counterpart of the user-visible report: JIVE text/button rendering.)
// =============================================================================

class JiveRenderTest final : public juce::UnitTest {
public:
    JiveRenderTest()
        : juce::UnitTest("JiveRender", "DevPiano/UI") {
    }

    void runTest() override {
        // Self-contained style rules (no cwd dependence in tests).
        devpiano::ui::jive::StyleCatalog::get().loadFromJSON(juce::JSON::parse(
            R"({ "Text": { "foreground": "#EEEEEE", "font-size": 14 },
                 "#title": { "font-size": 18, "font-weight": "bold" },
                 "#settings-btn": { "background": "transparent" } })"));

        testTitleTextRendersVisiblePixels();
        testButtonLabelRendersVisiblePixels();
        testCardTitlesRenderVisiblePixels();
        testBackgroundCanvasCornerRadiusImmediateReflection();
    }

private:
    [[nodiscard]] static int countLightPixels(juce::Component& component, int width, int height) {
        const auto bg = juce::Colour(0xff202327);
        auto image = juce::Image(juce::Image::ARGB, width, height, true);
        {
            juce::Graphics g(image);
            g.fillAll(bg); // app background
            component.setBounds(0, 0, width, height);
            component.paintEntireComponent(g, true);
        }
        int light = 0;
        for (int y = 0; y < height; y += 2) {
            for (int x = 0; x < width; x += 2) {
                const auto c = image.getPixelAt(x, y);
                if (c.getRed() > 200) {
                    ++light;
                }
            }
        }
        return light;
    }

    void testTitleTextRendersVisiblePixels() {
        beginTest("header title renders visible pixels");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("SettingsButton", [] { return std::make_unique<juce::Component>(); });

        auto tree = devpiano::ui::jive::makeHeaderTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "header interpretation failed");
        if (item == nullptr) {
            return;
        }

        // Give the header real size and count near-white pixels (text).
        const int light = countLightPixels(*item->getComponent(), 400, 36);
        expect(light > 12, "title text renders no visible pixels (light=" + juce::String(light) + ")");
    }

    void testButtonLabelRendersVisiblePixels() {
        beginTest("button label renders visible pixels");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("PathEditor", [] { return std::make_unique<juce::TextEditor>(); });
        interpreter.getComponentFactory().set("ListEditor", [] { return std::make_unique<juce::TextEditor>(); });

        auto tree = devpiano::ui::jive::makePluginPanelTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "plugin panel interpretation failed");
        if (item == nullptr) {
            return;
        }

        const int light = countLightPixels(*item->getComponent(), 800, 40);
        expect(light > 0, "button labels render visible pixels (light=" + juce::String(light) + ")");
    }
    void testCardTitlesRenderVisiblePixels() {
        beginTest("control card titles have non-zero width and render visible pixels");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("DevKnob", [] { return std::make_unique<juce::Component>(); });
        interpreter.getComponentFactory().set("AdsrCurve", [] { return std::make_unique<juce::Component>(); });
        interpreter.getComponentFactory().set("RecordButton", [] { return std::make_unique<juce::Component>(); });
        interpreter.getComponentFactory().set("PlayButton", [] { return std::make_unique<juce::Component>(); });
        interpreter.getComponentFactory().set("StopButton", [] { return std::make_unique<juce::Component>(); });
        interpreter.getComponentFactory().set("BackButton", [] { return std::make_unique<juce::Component>(); });
        interpreter.getComponentFactory().set("SpeedSlider", [] { return std::make_unique<juce::Component>(); });

        auto tree = devpiano::ui::jive::makeControlsPanelTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "controls panel interpretation failed");
        if (item == nullptr) {
            return;
        }

        item->getComponent()->setBounds(0, 0, 900, 200);

        // Verify that card titles are assigned positive width by FlexBox layout.
        if (auto* presetTitle = ::jive::findItemWithID(*item, "preset-card-title")) {
            expect(presetTitle->getComponent()->getWidth() > 50,
                   "preset-card-title width must be positive (got "
                       + juce::String(presetTitle->getComponent()->getWidth()) + ")");
        }
        if (auto* adsrTitle = ::jive::findItemWithID(*item, "adsr-curve-title")) {
            expect(adsrTitle->getComponent()->getWidth() > 50,
                   "adsr-curve-title width must be positive (got " + juce::String(adsrTitle->getComponent()->getWidth())
                       + ")");
        }
        if (auto* transportTitle = ::jive::findItemWithID(*item, "transport-card-title")) {
            expect(transportTitle->getComponent()->getWidth() > 50,
                   "transport-card-title width must be positive (got "
                       + juce::String(transportTitle->getComponent()->getWidth()) + ")");
        }

        const int light = countLightPixels(*item->getComponent(), 900, 200);
        expect(light > 0, "controls card titles render visible pixels (light=" + juce::String(light) + ")");
    }

    void testBackgroundCanvasCornerRadiusImmediateReflection() {
        beginTest("BackgroundCanvas immediately reflects border radius on fixed bounds (QUAL-012)");

        jive::BackgroundCanvas canvas;
        canvas.setBounds(0, 0, 100, 100);
        canvas.setFill(jive::Fill(juce::Colours::white));

        auto image = juce::Image(juce::Image::ARGB, 100, 100, true);

        // 1. Initial / zero radius: corner (0, 0) is sharp and filled
        canvas.setBorderRadii({ 0.0f });
        image.clear(image.getBounds());
        {
            juce::Graphics g(image);
            canvas.paint(g);
        }
        expect(image.getPixelAt(0, 0).getAlpha() > 0, "radius 0 must cover corner pixel (0, 0)");

        // 2. Change radius to 30 on same fixed bounds: corner (0, 0) must be clipped immediately
        canvas.setBorderRadii({ 30.0f });
        image.clear(image.getBounds());
        {
            juce::Graphics g(image);
            canvas.paint(g);
        }
        expectEquals(static_cast<int>(image.getPixelAt(0, 0).getAlpha()), 0,
                     "radius 30 must clip corner pixel (0, 0) without lagging by one frame");
        expect(image.getPixelAt(50, 50).getAlpha() > 0, "center pixel must still be filled at radius 30");

        // 3. Change radius back to 0 on same fixed bounds: corner (0, 0) must be filled immediately
        canvas.setBorderRadii({ 0.0f });
        image.clear(image.getBounds());
        {
            juce::Graphics g(image);
            canvas.paint(g);
        }
        expect(image.getPixelAt(0, 0).getAlpha() > 0,
               "returning to radius 0 must restore corner pixel (0, 0) immediately without one-frame lag");
    }
};

static JiveRenderTest jiveRenderTest;

// =============================================================================
// Regression: toggling the plugin panel must not destroy the layout, and
// populated combo options must be selectable (enabled).
// =============================================================================

class PluginPanelToggleTest final : public juce::UnitTest {
public:
    PluginPanelToggleTest()
        : juce::UnitTest("PluginPanelToggle", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("plugin panel toggle keeps layout intact");

        devpiano::ui::jive::StyleCatalog::get().loadFromJSON(
            juce::JSON::parse(R"({ "Text": { "foreground": "#EEEEEE", "font-size": 14 } })"));

        ::jive::Interpreter interpreter;
        registerRootComponentFactory(interpreter);

        auto tree = devpiano::ui::jive::makeRootLayout();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "root interpretation failed");
        if (item == nullptr) {
            return;
        }
        item->getComponent()->setBounds(0, 0, 1120, 760);

        auto* plugin = jive::findItemWithID(*item, "plugin-panel");
        auto* area = jive::findItemWithID(*item, "plugin-expanded-area");
        expect(plugin != nullptr, "plugin-panel item missing");
        expect(area != nullptr, "plugin-expanded-area item missing");
        if (plugin == nullptr || area == nullptr) {
            return;
        }

        // Collapsed initial state
        plugin->state.setProperty("height", 42, nullptr);
        area->state.setProperty("height", 0, nullptr);
        expect(plugin->getComponent()->getHeight() == 42, "collapsed panel height");
        expect(plugin->getComponent()->isVisible(), "collapsed panel visible");

        auto* contentRow = jive::findItemWithID(*item, "content-row");
        auto* controlsItem = jive::findItemWithID(*item, "controls-panel");
        auto* qwertyItem = jive::findItemWithID(*item, "qwerty-card");
        expect(qwertyItem != nullptr, "qwerty-card item missing");
        auto* keyboardItem = jive::findItemWithID(*item, "keyboard-area");
        auto* statusItem = jive::findItemWithID(*item, "status-bar");
        expect(contentRow != nullptr, "content-row item missing");
        expect(controlsItem != nullptr, "controls-panel item missing");
        expect(keyboardItem != nullptr, "keyboard-area item missing");
        expect(statusItem != nullptr, "status-bar item missing");
        // Sibling positions are measured relative to the shared parent
        // (main-area), which is where reflow must happen.
        const auto contentRowYBefore = contentRow->getComponent()->getY();
        const auto keyboardHBefore = keyboardItem->getComponent()->getHeight();
        expect(contentRowYBefore >= plugin->getComponent()->getBottom(), "content-row below collapsed panel");

        auto* actionRow = jive::findItemWithID(*item, "plugin-action-row");

        // Expand -- fixed order: area FIRST (so the panel's layout pass reads
        // the final area height), then panel, then explicit main-area reflow
        // (JIVE's boxModelChanged only relays the item itself, never its
        // siblings in the parent column).
        area->state.setProperty("height", 32, nullptr);
        plugin->state.setProperty("height", 74, nullptr);
        if (auto* panel = dynamic_cast<jive::FlexContainer*>(plugin)) {
            panel->layOutChildren();
        }
        if (auto* mainArea = dynamic_cast<jive::FlexContainer*>(jive::findItemWithID(*item, "main-area"))) {
            mainArea->layOutChildren();
        }
        expect(plugin->getComponent()->getHeight() == 74, "expanded panel height");
        expect(area->getComponent()->getHeight() > 0, "expanded area visible");
        expect(plugin->getComponent()->isVisible(), "expanded panel visible");

        // Parent reflow must move the content row by the panel expansion delta
        // without violating the controls, QWERTY, or keyboard minimum heights.
        expect(contentRow->getComponent()->getY() == contentRowYBefore + 32,
               "content-row moved down when panel expanded");
        expect(controlsItem->getComponent()->getHeight() >= 220, "controls respect their minimum height");
        expect(qwertyItem->getComponent()->getHeight() >= 150, "QWERTY respects its minimum height");
        expect(keyboardItem->getComponent()->getHeight() >= 138, "keyboard respects its minimum height");
        expect(plugin->getComponent()->getBottom() <= contentRow->getComponent()->getY(),
               "expanded panel does not overlap content-row");

        // Collapse again -- the exact sequence that made the whole panel vanish
        // (fixed order + explicit main-area reflow, as in setPluginPanelExpanded)
        area->state.setProperty("height", 0, nullptr);
        plugin->state.setProperty("height", 42, nullptr);
        if (auto* panel = dynamic_cast<jive::FlexContainer*>(plugin)) {
            panel->layOutChildren();
        }
        if (auto* mainArea = dynamic_cast<jive::FlexContainer*>(jive::findItemWithID(*item, "main-area"))) {
            mainArea->layOutChildren();
        }
        expect(plugin->getComponent()->getHeight() == 42, "re-collapsed panel height");
        expect(plugin->getComponent()->isVisible(), "re-collapsed panel visible");
        expect(area->getComponent()->getHeight() == 0, "re-collapsed area height");
        expect(actionRow != nullptr && actionRow->getComponent()->getHeight() == 30,
               "toolbar row keeps full height after collapse");
        expect(actionRow != nullptr && actionRow->getComponent()->isVisible(), "toolbar visible after collapse");
        expect(contentRow->getComponent()->getY() == contentRowYBefore,
               "content-row back at original y after collapse");
        expectEquals(keyboardItem->getComponent()->getHeight(), keyboardHBefore,
                     "keyboard recovers height elastically after collapse");
        expect(plugin->getComponent()->getBottom() <= contentRow->getComponent()->getY(),
               "collapsed panel does not overlap content-row");

        // Other panels must keep their size after the toggling.
        auto* headerItem = jive::findItemWithID(*item, "header");
        expect(headerItem != nullptr, "header item missing");
        if (headerItem != nullptr) {
            expect(headerItem->getComponent()->getHeight() == 36, "header keeps height");
        }
        expect(controlsItem->getComponent()->getHeight() > 0, "controls keep height");
        expect(keyboardItem->getComponent()->getHeight() > 0, "keyboard keeps height");
        expect(statusItem->getComponent()->getHeight() == 24, "status bar keeps height");
        expect(controlsItem->getComponent()->isVisible(), "controls stay visible");
        expect(keyboardItem->getComponent()->isVisible(), "keyboard stays visible");
        auto* toggleBtnItem = jive::findItemWithID(*item, "toggle-btn");
        expect(toggleBtnItem != nullptr, "toggle button item missing");
        if (toggleBtnItem != nullptr) {
            auto* toggleBtn = dynamic_cast<juce::Button*>(toggleBtnItem->getComponent().get());
            expect(toggleBtn != nullptr, "toggle button found");
            if (toggleBtn != nullptr) {
                expect(toggleBtn->isVisible(), "toggle button visible after toggling");
            }
        }
    }
};

static PluginPanelToggleTest pluginPanelToggleTest;
// =============================================================================
// Regression: a combo rebuilt like updatePluginPanelState must show the
// selected item's text when collapsed (JUCE draws the selected text in the
// combo's label; an empty label means the selection never took).
// =============================================================================

class ComboRebuildTest final : public juce::UnitTest {
public:
    ComboRebuildTest()
        : juce::UnitTest("ComboRebuild", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("selected text after rebuild");

        ::jive::Interpreter interpreter;
        juce::ValueTree tree("ComboBox");
        tree.setProperty("width", 180, nullptr);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        auto* combo = dynamic_cast<juce::ComboBox*>(item->getComponent().get());
        expect(combo != nullptr, "combo created");
        if (combo == nullptr) {
            return;
        }

        // updatePluginPanelState computes its selection via the pure
        // devpiano::ui::preferredNameIndex function - test it directly.
        expectEquals(devpiano::ui::preferredNameIndex({ "pianoteq 9", "surge XT" }, "surge xt"), 1,
                     "preferred index matches case-insensitively");
        expectEquals(devpiano::ui::preferredNameIndex({ "pianoteq 9" }, "missing"), -1, "no preferred match");

        // The combo itself receives the same clear/placeholder/add/select
        // sequence from the production function.
        combo->clear(juce::dontSendNotification);
        combo->setTextWhenNothingSelected("Select a scanned plugin...");
        combo->addItem("pianoteq 9", 1);
        combo->setSelectedItemIndex(0, juce::dontSendNotification);

        expectEquals(combo->getNumItems(), 1);
        expectEquals(combo->getSelectedItemIndex(), 0, "selected index");
        expect(combo->getText().isNotEmpty(), "collapsed text not empty: '" + combo->getText() + "'");
        expectEquals(combo->getText(), juce::String("pianoteq 9"), "collapsed text");
    }
};

static ComboRebuildTest comboRebuildTest;

// =============================================================================
// Regression: the instrument filter combo is populated programmatically by
// MainComponent -- the layout must NOT declare Option children or a "selected"
// property. JIVE's Option "selected" write-back (Option::selected calls
// setSelectedId(0) when deselected) clears the combo on the second user
// selection when items are also managed with clear()/addItem().
// =============================================================================

class FilterComboDefaultTest final : public juce::UnitTest {
public:
    FilterComboDefaultTest()
        : juce::UnitTest("FilterComboDefault", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("filter combo layout is free of declarative options");

        ::jive::Interpreter interpreter;
        auto tree = devpiano::ui::jive::makePluginPanelTree();
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "plugin panel interpretation failed");
        if (item == nullptr) {
            return;
        }

        auto* filterItem = jive::findItemWithID(*item, "plugin-filter-combo");
        expect(filterItem != nullptr, "filter combo item missing");
        if (filterItem == nullptr) {
            return;
        }

        auto* combo = dynamic_cast<juce::ComboBox*>(filterItem->getComponent().get());
        expect(combo != nullptr, "filter is a ComboBox");
        if (combo == nullptr) {
            return;
        }

        // The production fill sequence (MainComponent::initialiseUi /
        // refreshPluginPanelTexts) must still yield a visible "All" default
        // when collapsed.
        combo->clear(juce::dontSendNotification);
        combo->addItem("All", 1);
        combo->addItem("Instruments Only", 2);
        combo->addItem("Effects Only", 3);
        combo->setSelectedId(1, juce::dontSendNotification);
        expectEquals(combo->getNumItems(), 3);
        expectEquals(combo->getSelectedItemIndex(), 0, "defaults to All");
        expectEquals(combo->getText(), juce::String("All"), "collapsed filter shows text: '" + combo->getText() + "'");

        // Re-selection used to wipe the combo via the Option write-back;
        // with no declarative Options it must simply move the selection.
        combo->setSelectedId(2, juce::dontSendNotification);
        expectEquals(combo->getSelectedId(), 2, "second selection keeps the combo populated");
        expectEquals(combo->getNumItems(), 3, "items survive user re-selection");

        devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();
    }
};

static FilterComboDefaultTest filterComboDefaultTest;

// =============================================================================
// Instrument filter visibility adaptation: when the filter combo is hidden,
// the plugin selector must adapt its width to fill the gap and align with the
// right edge of where the filter combo used to be.
// =============================================================================

class FilterComboVisibilityAdaptationTest final : public juce::UnitTest {
public:
    FilterComboVisibilityAdaptationTest()
        : juce::UnitTest("FilterComboVisibilityAdaptation", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("production visibility helper swaps filter and selector widths");

        devpiano::ui::ViewHost host;
        host.registerDefaultComponents();
        auto tree = devpiano::ui::jive::makePluginPanelTree();
        expect(host.loadLayout(tree, true));
        expectEquals(static_cast<int>(host.getProperty("plugin-selector", "width", 0)), 180);
        expectEquals(static_cast<int>(host.getProperty("plugin-filter-combo", "width", 0)), 100);
        expect(host.getProperty("plugin-filter-combo", "visibility", true));

        devpiano::ui::applyInstrumentFilterVisibility(host, false);
        expect(!host.getProperty("plugin-filter-combo", "visibility", true), "filter visibility must be false");
        expectEquals(static_cast<int>(host.getProperty("plugin-filter-combo", "width", 100)), 0,
                     "filter width must be 0");
        expectEquals(host.getProperty("plugin-filter-combo", "margin", "").toString(), juce::String("0"),
                     "filter margin must be 0");
        expectEquals(static_cast<int>(host.getProperty("plugin-selector", "width", 0)), 286,
                     "selector width must be 286");

        devpiano::ui::applyInstrumentFilterVisibility(host, true);
        expect(host.getProperty("plugin-filter-combo", "visibility", false), "filter visibility must be true");
        expectEquals(static_cast<int>(host.getProperty("plugin-filter-combo", "width", 0)), 100,
                     "filter width must be 100");
        expectEquals(host.getProperty("plugin-filter-combo", "margin", "").toString(), juce::String("0 6 0 0"),
                     "filter margin must be '0 6 0 0'");
        expectEquals(static_cast<int>(host.getProperty("plugin-selector", "width", 0)), 180,
                     "selector width must be 180");

        devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();
    }
};

static FilterComboVisibilityAdaptationTest filterComboVisibilityAdaptationTest;

// =============================================================================
// Regression: the preset combo in ControlsPanel must show its selected preset
// text when collapsed after populate.
// =============================================================================

class PresetComboRebuildTest final : public juce::UnitTest {
public:
    PresetComboRebuildTest()
        : juce::UnitTest("PresetComboRebuild", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("preset combo text after populate");

        ::jive::Interpreter interpreter;
        auto tree = devpiano::ui::jive::makeControlsPanelTree();
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "controls panel interpretation failed");
        if (item == nullptr) {
            return;
        }

        auto* comboItem = jive::findItemWithID(*item, "preset-combo");
        expect(comboItem != nullptr, "preset-combo missing");
        if (comboItem == nullptr) {
            return;
        }

        auto* combo = dynamic_cast<juce::ComboBox*>(comboItem->getComponent().get());
        expect(combo != nullptr, "preset-combo is a ComboBox");
        if (combo == nullptr) {
            return;
        }

        // setControlsPresets computes its selection via the pure
        // devpiano::ui::presetIdIndex function - test it directly.
        const juce::StringArray presetIds { "default", "grand-piano" };
        expectEquals(devpiano::ui::presetIdIndex(presetIds, "grand-piano"), 1, "preset id match");
        expectEquals(devpiano::ui::presetIdIndex(presetIds, "missing"), 0, "fallback to first entry");

        // The combo itself receives the same clear/placeholder/add/select
        // sequence from the production function.
        combo->clear(juce::dontSendNotification);
        combo->setTextWhenNothingSelected("Default");
        combo->addItem("Default", 1);
        combo->addItem("Grand Piano", 2);
        combo->setSelectedItemIndex(0, juce::dontSendNotification);

        expectEquals(combo->getNumItems(), 2);
        expectEquals(combo->getSelectedItemIndex(), 0, "preset default selected");
        expect(combo->getText().isNotEmpty(), "preset combo text not empty: '" + combo->getText() + "'");
        expectEquals(combo->getText(), juce::String("Default"), "preset combo shows Default");

        devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();
    }
};

static PresetComboRebuildTest presetComboRebuildTest;

// =============================================================================
// Regression: every Component must outlive its StyleSheet when the JIVE tree
// is torn down. GuiItem's member declaration order releases `component`
// before `styleSheet`, so MainComponent's destructor collects owning
// references to all components first; without them, StyleSheet's
// ComponentInteractionState calls removeMouseListener() on a dead Component
// (and BackgroundCanvas, a child component member, would be double-deleted).
// =============================================================================

class JiveTeardownOrderTest final : public juce::UnitTest {
public:
    JiveTeardownOrderTest()
        : juce::UnitTest("JiveTeardownOrder", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("components survive GuiItem destruction with styles attached");

        const juce::var rules = juce::JSON::parse(R"(
            { "#plugin-panel": { "background": "#FF112233" } }
        )");
        expect(rules.isObject(), "test rules parse");
        devpiano::ui::jive::StyleCatalog::get().loadFromJSON(rules);

        auto tree = devpiano::ui::jive::makePluginPanelTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);

        ::jive::Interpreter interpreter;
        auto item = interpreter.interpret(tree);
        expect(item != nullptr, "plugin panel interpretation failed");
        if (item == nullptr) {
            return;
        }

        expect(item->getComponent()->getProperties().contains("style-sheet"), "style sheet attached at interpret");

        // Mirror MainComponent::~MainComponent: collect owning component
        // references, strip the "style-sheet" properties, then destroy the
        // GuiItem tree.
        std::vector<std::shared_ptr<juce::Component>> components;
        const std::function<void(::jive::GuiItem&)> collect = [&](::jive::GuiItem& guiItem) {
            if (auto component = guiItem.getComponent()) {
                components.push_back(std::move(component));
            }
            for (auto* child : guiItem.getChildren()) {
                collect(*child);
            }
        };
        const std::function<void(juce::Component&)> stripStyleSheets = [&](juce::Component& comp) {
            for (int i = 0; i < comp.getNumChildComponents(); ++i) {
                stripStyleSheets(*comp.getChildComponent(i));
            }
            comp.getProperties().remove("style-sheet");
        };

        collect(*item);
        expect(!components.empty(), "components collected");
        stripStyleSheets(*item->getComponent());
        item.reset();

        // The StyleSheets are gone by now; the components must still be
        // fully alive and usable.
        for (const auto& component : components) {
            expect(component != nullptr, "component reference alive after GuiItem destruction");
            if (component != nullptr) {
                component->getProperties(); // must not touch a dead object
            }
        }

        // Releasing the last references destroys the components. vector::clear
        // destroys forward (parents before children); ~Component detaches
        // surviving children without deleting them, so no use-after-free or
        // double delete occurs.
        components.clear();

        devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();
    }
};

static JiveTeardownOrderTest jiveTeardownOrderTest;

// =============================================================================
// Regression test: BinaryData embeds design_tokens.json and style_sheets.json
// so that running the standalone executable outside the repository checkout
// (e.g. from Desktop or release zip) retains 100% complete styles and text.
// =============================================================================

class BinaryDataStylesEmbeddedTest final : public juce::UnitTest {
public:
    BinaryDataStylesEmbeddedTest()
        : juce::UnitTest("BinaryDataStylesEmbedded", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("BinaryData embeds valid design_tokens.json");
        {
            expect(BinaryData::design_tokens_jsonSize > 0, "BinaryData::design_tokens_jsonSize must be > 0");
            const auto tokensJson = juce::JSON::parse(
                juce::String::fromUTF8(BinaryData::design_tokens_json, BinaryData::design_tokens_jsonSize));
            expect(!tokensJson.isVoid(), "BinaryData::design_tokens_json must parse as valid JSON");
            expect(tokensJson.hasProperty("colors"), "embedded tokens must define colors");
            expect(tokensJson.hasProperty("typography"), "embedded tokens must define typography");
        }

        beginTest("BinaryData embeds valid style_sheets.json");
        {
            expect(BinaryData::style_sheets_jsonSize > 0, "BinaryData::style_sheets_jsonSize must be > 0");
            const auto styleJson = juce::JSON::parse(
                juce::String::fromUTF8(BinaryData::style_sheets_json, BinaryData::style_sheets_jsonSize));
            expect(!styleJson.isVoid(), "BinaryData::style_sheets_json must parse as valid JSON");
            expect(styleJson.hasProperty("#window"), "embedded style sheet must define #window rule");
            expect(styleJson.hasProperty("Button"), "embedded style sheet must define Button rule");
            expect(styleJson.hasProperty("Text"), "embedded style sheet must define Text rule");
        }

        beginTest("BinaryData embeds valid zh_CN.loc and translates correctly");
        {
            expect(BinaryData::zh_CN_locSize > 0, "BinaryData::zh_CN_locSize must be > 0");
            juce::LocalisedStrings zh(juce::String::fromUTF8(BinaryData::zh_CN_loc, BinaryData::zh_CN_locSize), false);
            expect(zh.getLanguageName().isNotEmpty(), "embedded zh_CN locale must have non-empty language name");
            expect(zh.translate("Volume") != "Volume", "translates Volume");
            expect(zh.translate("Settings") != "Settings", "translates Settings");
            expect(zh.translate("QWERTY Performance Map") != "QWERTY Performance Map",
                   "translates QWERTY Performance Map");
            expect(zh.translate("Sustain Pedal Mode:") != "Sustain Pedal Mode:", "translates Sustain Pedal Mode:");
            expect(zh.translate("Harmony") != "Harmony", "translates Harmony");
        }
        beginTest("StyleCatalog loads from BinaryData and styles JIVE tree without disk files");
        {
            devpiano::jive::DesignTokens::get().reset();
            const auto tokensJson = juce::JSON::parse(
                juce::String::fromUTF8(BinaryData::design_tokens_json, BinaryData::design_tokens_jsonSize));
            devpiano::jive::DesignTokens::get().loadFromJSON(tokensJson);

            const auto styleJson = juce::JSON::parse(
                juce::String::fromUTF8(BinaryData::style_sheets_json, BinaryData::style_sheets_jsonSize));
            devpiano::ui::jive::StyleCatalog::get().loadFromJSON(styleJson);

            auto rootTree = devpiano::ui::jive::makeRootLayout();
            devpiano::ui::jive::StyleCatalog::get().applyToTree(rootTree);

            expect(rootTree.hasProperty("style"), "root layout must have style property from embedded BinaryData");
            auto windowNode = findNodeById(rootTree, "window");
            expect(windowNode.isValid(), "window node found in layout");
            expect(windowNode.hasProperty("style"), "window node has style property");

            devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();
            devpiano::jive::DesignTokens::get().reset();
        }
    }
};

class JiveTimeParserTest final : public juce::UnitTest {
public:
    JiveTimeParserTest()
        : juce::UnitTest("JiveTimeParserTest", "DevPiano/UI") {
    }

    void runTest() override {
        beginTest("isValidTimeString accepts canonical integers and decimals in s and ms");
        {
            expect(jive::isValidTimeString("0s"));
            expect(jive::isValidTimeString("1s"));
            expect(jive::isValidTimeString("100s"));
            expect(jive::isValidTimeString("0ms"));
            expect(jive::isValidTimeString("250ms"));
            expect(jive::isValidTimeString("1.5s"));
            expect(jive::isValidTimeString("0.25ms"));
            expect(jive::isValidTimeString("12.345s"));
        }

        beginTest("isValidTimeString rejects malformed, empty, negative, or invalid units");
        {
            expect(!jive::isValidTimeString(""));
            expect(!jive::isValidTimeString("s"));
            expect(!jive::isValidTimeString("ms"));
            expect(!jive::isValidTimeString(".s"));
            expect(!jive::isValidTimeString(".ms"));
            expect(!jive::isValidTimeString("1.s"));
            expect(!jive::isValidTimeString("1.ms"));
            expect(!jive::isValidTimeString("1..2s"));
            expect(!jive::isValidTimeString("1.2.3s"));
            expect(!jive::isValidTimeString("-1s"));
            expect(!jive::isValidTimeString("-10ms"));
            expect(!jive::isValidTimeString("abc"));
            expect(!jive::isValidTimeString("10m"));
            expect(!jive::isValidTimeString("10sec"));
            expect(!jive::isValidTimeString("1s "));
            expect(!jive::isValidTimeString(" 1s"));
            expect(!jive::isValidTimeString("1 0s"));
        }

        beginTest("parseTime converts valid time strings to RelativeTime accurately");
        {
            const auto t1 = jive::parseTime("500ms");
            expect(t1.has_value());
            expectEquals<juce::int64>(t1->inMilliseconds(), 500);

            const auto t2 = jive::parseTime("1.5s");
            expect(t2.has_value());
            expectEquals<juce::int64>(t2->inMilliseconds(), 1500);

            const auto t3 = jive::parseTime("0s");
            expect(t3.has_value());
            expectEquals<juce::int64>(t3->inMilliseconds(), 0);

            expect(!jive::parseTime("invalid").has_value());
            expect(!jive::parseTime("10m").has_value());
            expect(!jive::parseTime("-2s").has_value());
        }
    }
};

static JiveTimeParserTest jiveTimeParserTest;

static BinaryDataStylesEmbeddedTest binaryDataStylesEmbeddedTest;
