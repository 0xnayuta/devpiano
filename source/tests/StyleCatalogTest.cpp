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

class StyleCatalogTest final : public juce::UnitTest {
public:
    StyleCatalogTest()
        : juce::UnitTest("StyleCatalog", "DevPiano/UI") {
    }

    void runTest() override {
        // Independent baseline (TEST-013): resets the process-level singletons before tests
        // to guarantee a deterministic starting state regardless of execution order.
        devpiano::ui::jive::StyleCatalog::get().reset();
        devpiano::jive::DesignTokens::get().reset();

        testJsonStringParsesToJiveObject();
        testAppliedStylesReachInterpretedComponents();
        testDesignTokensHotReload();
        testStyleTokenResolutionInStyleSheet();
        testStyleCatalogHotReloadOnLiveTree();
        devpiano::test::drainMessages(2);
        testStatusBarTreeInterprets();
        testStatusBarMidiDotActivityAndDecay();
        testPluginPanelTreeInterprets();
        testKeyboardAreaTreeInterprets();
        testRootLayoutInterprets();
        devpiano::test::drainMessages(2);
        testWindowRuleFontSizeInheritsToText();
        testRealStyleSheetWindowFontSizeActsAsGlobalDefault();
        testRealStyleSheetDisabledPseudoStates();
        devpiano::test::drainMessages(2);
        testComboPlaceholderRendersAboveCanvas();
        devpiano::test::drainMessages(2);
        testTitlesFollowLanguageSwitch();
        devpiano::test::drainMessages(2);
        devpiano::ui::jive::StyleCatalog::get().releaseOwnedStyles();
    }

private:
    void testJsonStringParsesToJiveObject() {
        beginTest("style rules merge into owned jive::Object values");

        const juce::var json = juce::JSON::parse(
            R"({ "Text": { "foreground": "#EEEEEE", "font-size": 14 },
                 "#title": { "font-size": 18, "font-weight": "bold" },
                 "Button": { "background": "#2D3035",
                             "hover": { "background": "#35383D" } },
                 "#settings-btn": { "background": "#2D3035",
                                    "hover": { "background": "#35383D" } } })");
        auto& catalog = devpiano::ui::jive::StyleCatalog::get();
        catalog.loadFromJSON(json);

        auto tree = devpiano::ui::jive::makeHeaderTree();
        catalog.applyToTree(tree);

        // The title node must carry a style var holding a jive::Object --
        // plain juce::DynamicObject vars are rejected by JIVE's converter.
        const auto title = tree.getChildWithProperty("id", "title");
        expect(title.isValid(), "title node missing");
        expect(title.hasProperty("style"), "title has no style property");

        if (!title.hasProperty("style")) {
            return;
        }

        const auto styleVar = title["style"];
        expect(styleVar.getObject() != nullptr, "style must be a DynamicObject");
        if (styleVar.getObject() == nullptr) {
            return;
        }

        auto* object = dynamic_cast<::jive::Object*>(styleVar.getObject());
        expect(object != nullptr, "style must be a jive::Object (plain DynamicObject is rejected by JIVE)");
        if (object == nullptr) {
            return;
        }

        expectEquals(object->getProperty("foreground").toString(), juce::String("#EEEEEE"));
        expectEquals(object->getProperty("font-size").toString(), juce::String("18"));
        expectEquals(object->getProperty("font-weight").toString(), juce::String("bold"));

        // Pseudo-state rules must be nested objects with the JIVE names
        // (hover/active/focus...), not ":hover" / "pressed".
        const auto settings = tree.getChildWithProperty("id", "settings-btn");
        expect(settings.isValid(), "settings-btn node missing");
        if (!settings.isValid()) {
            return;
        }

        auto* btnStyle = dynamic_cast<::jive::Object*>(settings["style"].getObject());
        expect(btnStyle != nullptr, "settings-btn style must be a jive::Object");
        if (btnStyle == nullptr) {
            return;
        }

        expectEquals(btnStyle->getProperty("background").toString(), juce::String("#2D3035"));
        auto* hover = btnStyle->getProperty("hover").getDynamicObject();
        expect(hover != nullptr, "hover sub-rule missing");
        if (hover != nullptr) {
            expectEquals(hover->getProperty("background").toString(), juce::String("#35383D"));
        }
    }

    void testAppliedStylesReachInterpretedComponents() {
        beginTest("interpreted header renders with applied styles");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("SettingsButton", [] { return std::make_unique<juce::Component>(); });

        auto tree = devpiano::ui::jive::makeHeaderTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "interpretation failed");
        if (item == nullptr) {
            return;
        }

        auto* titleItem = ::jive::findItemWithID(*item, "title");
        expect(titleItem != nullptr, "title item not found");
        if (titleItem == nullptr) {
            return;
        }

        auto* text = dynamic_cast<jive::TextComponent*>(titleItem->getComponent().get());
        expect(text != nullptr, "title component is not a TextComponent");
        if (text == nullptr) {
            return;
        }

        // StyleSheet must have applied the #title rule -- the text colour
        // proves the style pipeline end to end.
        expect(text->getTextColour() == juce::Colour(0xFFEEEEEE), "title text colour must come from #title rule");
    }
    void testDesignTokensHotReload() {
        beginTest("DesignTokens reload propagates to DevPianoLookAndFeel");
        devpiano::test::ScopedDefaultLookAndFeelReset lafGuard;
        const juce::var json1
            = juce::JSON::parse(R"({ "colors": { "primary": "#FF00B4D8", "main-bg": "#FF1A1C1E" } })");
        auto& tokens = devpiano::jive::DesignTokens::get();
        tokens.loadFromJSON(json1);
        expectEquals(tokens.mainBg().toString(), juce::Colour::fromString("#FF1A1C1E").toString());

        {
            auto lnf = std::make_unique<DevPianoLookAndFeel>();
            expectEquals(lnf->findColour(juce::Slider::thumbColourId).toString(),
                         juce::Colour::fromString("#FF00B4D8").toString());
            expectEquals(lnf->findColour(juce::ResizableWindow::backgroundColourId).toString(),
                         juce::Colour::fromString("#FF1A1C1E").toString());

            // Hot reload with new colors
            const juce::var json2
                = juce::JSON::parse(R"({ "colors": { "primary": "#FFFF5500", "main-bg": "#FF002244" } })");
            tokens.loadFromJSON(json2);
            expectEquals(tokens.primary().toString(), juce::Colour::fromString("#FFFF5500").toString());
            expectEquals(tokens.mainBg().toString(), juce::Colour::fromString("#FF002244").toString());

            lnf->refreshColours();
            expectEquals(lnf->findColour(juce::Slider::thumbColourId).toString(),
                         juce::Colour::fromString("#FFFF5500").toString());
            expectEquals(lnf->findColour(juce::ResizableWindow::backgroundColourId).toString(),
                         juce::Colour::fromString("#FF002244").toString());
            juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
            lnf.reset();
        }
    }

    void testStyleTokenResolutionInStyleSheet() {
        beginTest("@token style values resolve through DesignTokens (DOC-007)");

        auto& tokens = devpiano::jive::DesignTokens::get();
        // Save current tokens root and restore after test to avoid cross-test pollution.
        const auto savedRoot = tokens.currentRootForTest();

        // Explicitly load tokens matching production path (MainComponent loads design_tokens.json first).
        tokens.loadFromJSON(juce::JSON::parse(
            R"({ "colors": { "main-bg": "#FF111316", "control-bg": "#FF22252C", "text-disabled": "#FF555B66" },
                 "typography": { "font-size-label": 14.0, "font-weight-title": "bold" } })"));

        auto& catalog = devpiano::ui::jive::StyleCatalog::get();
        catalog.loadFromJSON(juce::JSON::parse(R"({
            "#probe": {
                "background": "@main-bg",
                "foreground": "@text-disabled",
                "font-size": "@font-size-label",
                "font-weight": "@font-weight-title",
                "border": "#2E333D",
                "unknown": "@no-such-token"
            }
        })"));
        catalog.releaseOwnedStyles();

        juce::ValueTree tree("probe");
        tree.setProperty("id", "probe", nullptr);
        catalog.applyToTree(tree);
        catalog.releaseOwnedStyles();

        auto* style = dynamic_cast<::jive::Object*>(tree["style"].getObject());
        expect(style != nullptr, "probe must carry a style object");
        if (style == nullptr) {
            tokens.loadFromJSON(savedRoot);
            return;
        }
        expectEquals(style->getProperty("background").toString(), juce::String("#111316"),
                     "@main-bg must resolve to #111316");
        expectEquals(style->getProperty("foreground").toString(), juce::String("#555B66"),
                     "@text-disabled must resolve to #555B66");
        expectEquals(style->getProperty("font-size").toString(), juce::String("14"),
                     "@font-size-label must resolve to integer string 14");
        expectEquals(style->getProperty("font-weight").toString(), juce::String("bold"),
                     "@font-weight-title must pass through");
        expectEquals(style->getProperty("border").toString(), juce::String("#2E333D"),
                     "non-token literal values must stay untouched");
        expectEquals(style->getProperty("unknown").toString(), juce::String("@no-such-token"),
                     "unknown tokens must be kept verbatim, not dropped");

        // Order independent: when tokens are not loaded (empty root), getter built-in defaults still resolve.
        tokens.loadFromJSON(juce::JSON::parse(R"({})"));
        catalog.loadFromJSON(juce::JSON::parse(R"({ "#probe": { "background": "@main-bg" } })"));
        juce::ValueTree tree2("probe");
        tree2.setProperty("id", "probe", nullptr);
        catalog.applyToTree(tree2);
        catalog.releaseOwnedStyles();
        auto* style2 = dynamic_cast<::jive::Object*>(tree2["style"].getObject());
        expect(style2 != nullptr, "probe2 must carry a style object");
        if (style2 != nullptr) {
            expectEquals(style2->getProperty("background").toString(), juce::String("#111316"),
                         "getter fallback must resolve @main-bg without loaded JSON");
        }

        tokens.loadFromJSON(savedRoot);
    }

    void testStyleCatalogHotReloadOnLiveTree() {
        beginTest("style catalog reloads rules and updates live interpreted tree");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("SettingsButton", [] { return std::make_unique<juce::Component>(); });

        const juce::var json1 = juce::JSON::parse(
            R"({ "Text": { "foreground": "#112233" },
                 "#title": { "foreground": "#AABBCC" } })");
        auto& catalog = devpiano::ui::jive::StyleCatalog::get();
        catalog.loadFromJSON(json1);

        auto tree = devpiano::ui::jive::makeHeaderTree();
        catalog.applyToTree(tree);

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "interpretation failed");
        if (item == nullptr) {
            return;
        }

        auto* titleItem = ::jive::findItemWithID(*item, "title");
        expect(titleItem != nullptr, "title item not found");
        if (titleItem == nullptr) {
            return;
        }

        auto* text = dynamic_cast<jive::TextComponent*>(titleItem->getComponent().get());
        expect(text != nullptr, "title component is not a TextComponent");
        if (text == nullptr) {
            return;
        }

        expect(text->getTextColour() == juce::Colour(0xFFAABBCC), "initial Text foreground must apply");

        // Hot reload: new rules pushed to live tree
        const juce::var json2 = juce::JSON::parse(
            R"({ "Text": { "foreground": "#445566" },
                 "#title": { "foreground": "#FF00AA" } })");
        catalog.loadFromJSON(json2);
        catalog.refreshStyles(item->state);

        expect(text->getTextColour() == juce::Colour(0xFFFF00AA), "reloaded #title foreground must apply");

        // Hot reload: #title rule removed, falls back to Text type rule
        const juce::var json3 = juce::JSON::parse(R"({ "Text": { "foreground": "#123456" } })");
        catalog.loadFromJSON(json3);
        catalog.refreshStyles(item->state);

        expect(text->getTextColour() == juce::Colour(0xFF123456), "fallback Text foreground must apply");
    }

    void testStatusBarTreeInterprets() {
        beginTest("status bar tree interprets with labels and dot");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("StatusBarMidiDot", [] { return std::make_unique<StatusBarMidiDot>(); });

        auto tree = devpiano::ui::jive::makeStatusBarTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "status bar interpretation failed");
        if (item == nullptr) {
            return;
        }

        auto* dot = ::jive::findItemWithID(*item, "midi-dot");
        expect(dot != nullptr, "midi-dot item not found");
        if (dot != nullptr) {
            expect(dynamic_cast<StatusBarMidiDot*>(dot->getComponent().get()) != nullptr,
                   "midi-dot component is not a StatusBarMidiDot");
        }

        for (const auto* id : { "plugin-name-label", "audio-info-label", "time-label" }) {
            auto* label = ::jive::findItemWithID(*item, id);
            expect(label != nullptr, juce::String(id) + " item not found");
            if (label != nullptr) {
                expect(dynamic_cast<jive::TextComponent*>(label->getComponent().get()) != nullptr,
                       juce::String(id) + " component is not a TextComponent");
            }
        }
    }
    void testStatusBarMidiDotActivityAndDecay() {
        beginTest("StatusBarMidiDot activity trigger and frame decay");

        StatusBarMidiDot dot;
        expect(!dot.getIsActive(), "dot initially inactive");

        dot.triggerActivity(3);
        expect(dot.getIsActive(), "dot active after trigger");

        dot.decayFrame();
        expect(dot.getIsActive(), "dot still active after 1 decay frame (2 remaining)");

        dot.decayFrame();
        expect(dot.getIsActive(), "dot still active after 2 decay frames (1 remaining)");

        dot.decayFrame();
        expect(!dot.getIsActive(), "dot inactive after all frames decayed");
    }

    void testPluginPanelTreeInterprets() {
        beginTest("plugin panel tree interprets with all controls");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("PathEditor", [] {
            auto editor = std::make_unique<juce::TextEditor>();
            editor->setMultiLine(false);
            return editor;
        });
        interpreter.getComponentFactory().set("ListEditor", [] {
            auto editor = std::make_unique<juce::TextEditor>();
            editor->setMultiLine(true);
            editor->setReadOnly(true);
            return editor;
        });

        auto tree = devpiano::ui::jive::makePluginPanelTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "plugin panel interpretation failed");
        if (item == nullptr) {
            return;
        }

        const auto expectComponent = [this, &item](const char* id) {
            auto* found = ::jive::findItemWithID(*item, id);
            expect(found != nullptr, juce::String(id) + " item not found");
            return found;
        };
        expectComponent("plugin-selector");
        expectComponent("plugin-filter-combo");
        for (const char* id : { "load-btn", "unload-btn", "editor-btn", "toggle-btn", "scan-btn", "browse-btn" }) {
            expectComponent(id);
        }
        expectComponent("plugin-path-editor");
    }

    void testKeyboardAreaTreeInterprets() {
        beginTest("keyboard area tree interprets with viewport");

        ::jive::Interpreter interpreter;
        interpreter.getComponentFactory().set("CustomKeyboard", [] {
            auto viewport = std::make_unique<juce::Viewport>();
            viewport->setScrollBarsShown(false, true, false, true);
            auto keyboard = std::make_unique<jive::TextComponent>();
            viewport->setViewedComponent(keyboard.release(), true);
            return viewport;
        });

        auto tree = devpiano::ui::jive::makeKeyboardAreaTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "keyboard area interpretation failed");
        if (item == nullptr) {
            return;
        }

        auto* keyboard = ::jive::findItemWithID(*item, "custom-keyboard");
        expect(keyboard != nullptr, "custom-keyboard item not found");
        if (keyboard != nullptr) {
            expect(dynamic_cast<juce::Viewport*>(keyboard->getComponent().get()) != nullptr,
                   "custom-keyboard component is not a Viewport");
        }
    }

    void testRootLayoutInterprets() {
        beginTest("root layout interprets with every panel");

        ::jive::Interpreter interpreter;
        registerRootComponentFactory(interpreter);

        auto tree = devpiano::ui::jive::makeRootLayout();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "root layout interpretation failed");
        if (item == nullptr) {
            return;
        }

        // Every top-level panel must be present and nested correctly.
        for (const char* id :
             { "header", "plugin-panel", "content-row", "controls-panel", "keyboard-area", "status-bar", "main-area",
               "custom-keyboard", "midi-dot", "settings-btn", "preset-combo", "volume-knob" }) {
            expect(::jive::findItemWithID(*item, id) != nullptr, juce::String(id) + " missing from root layout");
        }

        // Layout the root and verify panels receive non-zero bounds.
        item->getComponent()->setBounds(0, 0, 1120, 760);
        const auto headerBounds = ::jive::findItemWithID(*item, "header")->getComponent()->getBounds();
        const auto statusBounds = ::jive::findItemWithID(*item, "status-bar")->getComponent()->getBounds();
        const auto keyboardBounds = ::jive::findItemWithID(*item, "keyboard-area")->getComponent()->getBounds();
        expect(headerBounds.getHeight() > 0, "header has zero height after layout");
        expect(statusBounds.getHeight() > 0, "status bar has zero height after layout");
        expect(keyboardBounds.getHeight() > 0, "keyboard area has zero height after layout");
        expect(statusBounds.getBottom() <= 760, "status bar overflows the window");
    }

    void testWindowRuleFontSizeInheritsToText() {
        beginTest("#window rule font-size inherits to text and hot-reloads");

        // Regression: the "#window" rule in style_sheets.json was dead --
        // the root node id was "root", so nothing matched. The root must be
        // id "window" and its font-size must inherit down to every Text
        // component through JIVE's StyleSheet ancestor chain.
        ::jive::Interpreter interpreter;
        registerRootComponentFactory(interpreter);

        auto& catalog = devpiano::ui::jive::StyleCatalog::get();
        const juce::var json1 = juce::JSON::parse(
            R"({ "#window": { "background": "#1A1C1E", "foreground": "#EEEEEE", "font-size": 14 } })");
        catalog.loadFromJSON(json1);

        auto tree = devpiano::ui::jive::makeRootLayout();
        catalog.applyToTree(tree);

        // The root node must carry id "window" so the #window rule applies.
        expectEquals(tree.getProperty("id").toString(), juce::String("window"));

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "root layout interpretation failed");
        if (item == nullptr) {
            return;
        }

        // Mount the root component so StyleSheets establish their ancestor
        // chain (inheritance resolves through the component tree).
        juce::Component host;
        host.setBounds(0, 0, 1120, 760);
        host.addAndMakeVisible(item->getComponent().get());
        item->getComponent()->setBounds(host.getLocalBounds());

        auto* titleItem = ::jive::findItemWithID(*item, "title");
        expect(titleItem != nullptr, "title item not found");
        if (titleItem == nullptr) {
            return;
        }

        auto* text = dynamic_cast<jive::TextComponent*>(titleItem->getComponent().get());
        expect(text != nullptr, "title component is not a TextComponent");
        if (text == nullptr) {
            return;
        }

        // getFont().getHeight() includes an environment-specific unit factor,
        // so assert the relative scale instead of absolute values.
        const auto heightAt14 = text->getFont().getHeight();
        expect(heightAt14 > 0.0f, "title font must have non-zero height");
        if (heightAt14 <= 0.0f) {
            return;
        }

        // Hot reload: #window font-size -> 32 must reach the live tree and
        // scale the rendered font by 32/14.
        const juce::var json2 = juce::JSON::parse(R"({ "#window": { "font-size": 32 } })");
        catalog.loadFromJSON(json2);
        catalog.refreshStyles(item->state);

        const auto heightAt32 = text->getFont().getHeight();
        expectWithinAbsoluteError(heightAt32 / heightAt14, 32.0f / 14.0f, 0.02f,
                                  "font-size must scale with #window rule after hot reload");

        // And a second reload scales back down.
        const juce::var json3 = juce::JSON::parse(R"({ "#window": { "font-size": 7 } })");
        catalog.loadFromJSON(json3);
        catalog.refreshStyles(item->state);

        const auto heightAt7 = text->getFont().getHeight();
        expectWithinAbsoluteError(heightAt7 / heightAt32, 7.0f / 32.0f, 0.02f,
                                  "font-size must scale down after second hot reload");
    }

    void testRealStyleSheetWindowFontSizeActsAsGlobalDefault() {
        beginTest("real style_sheets.json: #window font-size is the global default");

        // Load the ACTUAL shipped style sheet (found via CWD or exe walk-up).
        const auto styleFile = findShippedStyleSheet();
        if (!styleFile.existsAsFile()) {
            expect(false, "shipped style_sheets.json is required for this test");
            return;
        }

        auto json = juce::JSON::parse(styleFile);
        expect(!json.isVoid(), "real style_sheets.json must parse");
        if (json.isVoid()) {
            return;
        }

        ::jive::Interpreter interpreter;
        registerRootComponentFactory(interpreter);

        auto& catalog = devpiano::ui::jive::StyleCatalog::get();
        catalog.loadFromJSON(json);

        auto tree = devpiano::ui::jive::makeRootLayout();
        catalog.applyToTree(tree);

        // #title must still override the global default (18 in the shipped file).
        const auto findById = findNodeById;
        const auto titleNode = findById(tree, "title");
        expect(titleNode.isValid(), "title node missing");
        if (titleNode.isValid()) {
            auto* titleStyle = dynamic_cast<::jive::Object*>(titleNode["style"].getObject());
            expect(titleStyle != nullptr, "title must carry a style object");
            if (titleStyle != nullptr) {
                expectEquals(titleStyle->getProperty("font-size").toString(), juce::String("18"));
            }
        }

        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "root layout interpretation failed");
        if (item == nullptr) {
            return;
        }

        juce::Component host;
        host.setBounds(0, 0, 1120, 760);
        host.addAndMakeVisible(item->getComponent().get());
        item->getComponent()->setBounds(host.getLocalBounds());

        // Find the title (explicit font-size) and one inherited Text node.
        auto* titleItem = ::jive::findItemWithID(*item, "title");
        expect(titleItem != nullptr, "title item not found");
        if (titleItem == nullptr) {
            return;
        }

        auto* titleText = dynamic_cast<jive::TextComponent*>(titleItem->getComponent().get());
        expect(titleText != nullptr, "title component is not a TextComponent");
        if (titleText == nullptr) {
            return;
        }

        // An inherited text node: any Text component that is not the title
        // (e.g. the settings button label) must NOT carry its own font-size,
        // so it inherits the #window default.
        jive::TextComponent* inheritedText = nullptr;
        const std::function<void(::jive::GuiItem&)> findInheritedText = [&](::jive::GuiItem& guiItem) {
            if (auto* text = dynamic_cast<jive::TextComponent*>(guiItem.getComponent().get())) {
                if (guiItem.state.getProperty("id").toString() != "title" && inheritedText == nullptr) {
                    inheritedText = text;
                }
            }
            for (auto* child : guiItem.getChildren()) {
                findInheritedText(*child);
            }
        };
        findInheritedText(*item);
        expect(inheritedText != nullptr, "no inherited Text component found");
        if (inheritedText == nullptr) {
            return;
        }

        const auto titleHeightBefore = titleText->getFont().getHeight();
        const auto inheritedHeightBefore = inheritedText->getFont().getHeight();
        expect(inheritedHeightBefore > 0.0f, "inherited text must have a font");
        if (inheritedHeightBefore <= 0.0f) {
            return;
        }

        // Hot reload: bump #window font-size to 32. Inherited text must scale
        // by 32/14 while the title keeps its explicit 18.
        if (auto* windowRule = json.getDynamicObject()->getProperty("#window").getDynamicObject()) {
            windowRule->setProperty("font-size", 32);
        }
        catalog.loadFromJSON(json);
        catalog.refreshStyles(item->state);

        const auto titleHeightAfter = titleText->getFont().getHeight();
        const auto inheritedHeightAfter = inheritedText->getFont().getHeight();
        expectWithinAbsoluteError(inheritedHeightAfter / inheritedHeightBefore, 32.0f / 14.0f, 0.02f,
                                  "inherited text must scale with #window font-size");
        expectWithinAbsoluteError(titleHeightAfter / titleHeightBefore, 1.0f, 0.02f,
                                  "title must keep its explicit #title font-size");
    }

    void testRealStyleSheetDisabledPseudoStates() {
        beginTest("real style_sheets.json: disabled pseudo-states cover state-controlled buttons");

        // Regression: disabled buttons kept their normal colours and JIVE's
        // hover/active pseudo-states kept firing (ComponentInteractionState
        // ignores isEnabled), so a disabled Export/Save/Rename/Delete looked
        // clickable. The shipped sheet must carry "disabled" rules on Button,
        // Text and the transport icon buttons, with hover/active neutralised
        // inside them.
        const auto styleFile = findShippedStyleSheet();
        if (!styleFile.existsAsFile()) {
            expect(false, "shipped style_sheets.json is required for this test");
            return;
        }

        auto json = juce::JSON::parse(styleFile);
        expect(!json.isVoid(), "real style_sheets.json must parse");
        if (json.isVoid()) {
            return;
        }

        auto& catalog = devpiano::ui::jive::StyleCatalog::get();
        catalog.loadFromJSON(json);

        auto tree = devpiano::ui::jive::makeControlsPanelTree();
        catalog.applyToTree(tree);

        const auto findById = findNodeById;

        for (const char* id :
             { "export-midi-btn", "export-wav-btn", "save-perf-btn", "rename-preset-btn", "delete-preset-btn",
               "play-btn", "stop-btn", "back-btn", "record-btn", "metronome-toggle-btn" }) {
            const auto node = findById(tree, id);
            expect(node.isValid(), juce::String(id) + " node missing");
            if (!node.isValid()) {
                continue;
            }

            auto* styleObj = dynamic_cast<::jive::Object*>(node["style"].getObject());
            expect(styleObj != nullptr, juce::String(id) + " must carry a style object");
            if (styleObj == nullptr) {
                continue;
            }

            const auto disabled = styleObj->getProperty("disabled");
            expect(disabled.isObject(), juce::String(id) + " style missing disabled pseudo-state");
            if (disabled.isObject()) {
                expect(disabled.getDynamicObject()->getProperty("hover").isObject(),
                       juce::String(id) + " disabled must neutralise hover");
                expect(disabled.getDynamicObject()->getProperty("active").isObject(),
                       juce::String(id) + " disabled must neutralise active");
            }
        }
        const auto metroToggle = findById(tree, "metronome-toggle-btn");
        const auto stopButton = findById(tree, "stop-btn");
        expect(static_cast<bool>(metroToggle["toggle-on-click"]),
               "metronome button must expose its toggle state to JIVE");

        auto* metroStyle = dynamic_cast<::jive::Object*>(metroToggle["style"].getObject());
        auto* stopStyle = dynamic_cast<::jive::Object*>(stopButton["style"].getObject());
        expect(metroStyle != nullptr, "metronome button must have a declarative style");
        expect(stopStyle != nullptr, "stop button must have a declarative style");
        if (metroStyle != nullptr && stopStyle != nullptr) {
            expectEquals(metroStyle->getProperty("background").toString(),
                         stopStyle->getProperty("background").toString());
            expectEquals(metroStyle->getProperty("border").toString(), stopStyle->getProperty("border").toString());
            expectEquals(metroStyle->getProperty("border-radius").toString(),
                         stopStyle->getProperty("border-radius").toString());

            const auto checked = metroStyle->getProperty("checked");
            expect(checked.isObject(), "metronome button must declare a checked state");
            if (auto* checkedStyle = checked.getDynamicObject()) {
                expectEquals(checkedStyle->getProperty("background").toString(),
                             metroStyle->getProperty("background").toString());
                expectEquals(checkedStyle->getProperty("border").toString(),
                             metroStyle->getProperty("border").toString());
            }
        }

        // The button label (a Text child) must grey out along with the button.
        const auto exportBtn = findById(tree, "export-midi-btn");
        expect(exportBtn.isValid() && exportBtn.getNumChildren() > 0, "export button label missing");
        if (exportBtn.isValid() && exportBtn.getNumChildren() > 0) {
            auto* labelStyle = dynamic_cast<::jive::Object*>(exportBtn.getChild(0)["style"].getObject());
            expect(labelStyle != nullptr, "button label must carry a style object");
            if (labelStyle != nullptr) {
                expect(labelStyle->getProperty("disabled").isObject(), "Text style missing disabled pseudo-state");
            }
        }
    }

    void testComboPlaceholderRendersAboveCanvas() {
        beginTest("combo placeholder text renders above the background canvas");

        // Regression: JIVE's BackgroundCanvas painted the opaque style
        // background over the combo's own paint layer, hiding the LAF-drawn
        // "nothing selected" placeholder (the combo looked blank). With the
        // ComboBox style background transparent, the placeholder must render.
        const auto styleFile = findShippedStyleSheet();
        if (!styleFile.existsAsFile()) {
            expect(false, "shipped style_sheets.json is required for this test");
            return;
        }

        const auto styleJson = juce::JSON::parse(styleFile);
        expect(!styleJson.isVoid(), "shipped style_sheets.json must parse");
        if (styleJson.isVoid()) {
            return;
        }
        devpiano::ui::jive::StyleCatalog::get().loadFromJSON(styleJson);

        ::jive::Interpreter interpreter;
        auto& factory = interpreter.getComponentFactory();
        factory.set("DevKnob", [] { return std::make_unique<juce::Slider>(); });
        factory.set("SpeedSlider", [] {
            auto slider = std::make_unique<juce::Slider>();
            slider->setSliderStyle(juce::Slider::LinearHorizontal);
            return slider;
        });
        factory.set("AdsrCurve", [] { return std::make_unique<juce::Component>(); });
        for (const char* type : { "RecordButton", "PlayButton", "StopButton", "BackButton" }) {
            factory.set(type, [] { return std::make_unique<juce::TextButton>(); });
        }

        auto tree = devpiano::ui::jive::makeControlsPanelTree();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "controls tree interpretation failed");
        if (item == nullptr) {
            return;
        }

        DevPianoLookAndFeel laf;
        item->getComponent()->setLookAndFeel(&laf);

        auto* comboItem = ::jive::findItemWithID(*item, "preset-combo");
        auto* combo = comboItem != nullptr ? dynamic_cast<juce::ComboBox*>(comboItem->getComponent().get()) : nullptr;
        expect(combo != nullptr, "preset-combo is a ComboBox");
        if (combo == nullptr) {
            return;
        }

        // Empty-preset flow (mirrors setControlsPresets with no preset files).
        combo->clear(juce::dontSendNotification);
        combo->setTextWhenNothingSelected("Default");
        combo->setSelectedItemIndex(-1, juce::dontSendNotification);

        combo->setBounds(0, 0, 250, 28);
        const auto bg = juce::Colour(0xff202327);
        juce::Image img(juce::Image::ARGB, 250, 28, true);
        {
            juce::Graphics g(img);
            g.fillAll(bg);
            combo->paintEntireComponent(g, true);
        }
        int light = 0;
        for (int y = 0; y < 28; y += 2) {
            for (int x = 0; x < 250; x += 2) {
                if (img.getPixelAt(x, y).getRed() > 60 || img.getPixelAt(x, y) != bg) {
                    ++light;
                }
            }
        }
        expect(light > 4, "combo placeholder text must render above the background canvas");
        item->getComponent()->setLookAndFeel(nullptr);
        devpiano::test::drainMessages(2);
    }

    void testTitlesFollowLanguageSwitch() {
        beginTest("language switch re-evaluates all semantic titles in the JIVE tree");
        devpiano::test::ScopedLocaleReset localeGuard;
        ::jive::Interpreter interpreter;
        registerRootComponentFactory(interpreter);

        auto tree = devpiano::ui::jive::makeRootLayout();
        devpiano::ui::jive::StyleCatalog::get().applyToTree(tree);
        devpiano::ui::jive::ScopedJiveTree item = interpreter.interpret(tree);
        expect(item != nullptr, "root layout interpretation failed");
        if (item == nullptr) {
            devpiano::locale::activate(devpiano::locale::Language::en);
            return;
        }

        devpiano::test::drainMessages(2);
        const auto titleOf = [&item](const char* id) -> juce::String {
            if (auto* gi = ::jive::findItemWithID(*item, id)) {
                return gi->state["title"].toString();
            }
            return {};
        };

        const auto initialHeaderTitle = titleOf("header");
        const auto initialEditorTitle = titleOf("plugin-path-editor");
        const auto initialPresetTitle = titleOf("preset-combo");
        const auto initialSpeedTitle = titleOf("speed-knob");
        const auto initialPlayTitle = titleOf("play-btn");

        // Switch to zh-CN and trigger refreshTitles (the runtime mechanism used on language switch).
        devpiano::locale::activate(devpiano::locale::Language::zhCN);
        devpiano::ui::jive::refreshTitles(*item);
        devpiano::test::drainMessages(2);

        // Titles must follow active translation mappings and differ from English baseline where translated
        const auto zhHeaderTitle = titleOf("header");
        const auto zhEditorTitle = titleOf("plugin-path-editor");
        const auto zhPresetTitle = titleOf("preset-combo");
        const auto zhSpeedTitle = titleOf("speed-knob");
        const auto zhPlayTitle = titleOf("play-btn");

        expectNotEquals(zhHeaderTitle, initialHeaderTitle, "container title must update under localized mappings");
        expectNotEquals(zhEditorTitle, initialEditorTitle, "editor title must update under localized mappings");
        expectNotEquals(zhPresetTitle, initialPresetTitle, "preset combo title must update under localized mappings");
        expectNotEquals(zhSpeedTitle, initialSpeedTitle, "speed slider title must update under localized mappings");
        expectNotEquals(zhPlayTitle, initialPlayTitle, "play button title must update under localized mappings");
        // Switch back to English: fallback mechanism must restore original titles.
        devpiano::locale::activate(devpiano::locale::Language::en);
        devpiano::ui::jive::refreshTitles(*item);
        devpiano::test::drainMessages(2);

        expectEquals(titleOf("header"), initialHeaderTitle, "fallback must restore initial container title");
        expectEquals(titleOf("plugin-path-editor"), initialEditorTitle, "fallback must restore initial editor title");
        expectEquals(titleOf("preset-combo"), initialPresetTitle, "fallback must restore initial preset combo title");
        expectEquals(titleOf("speed-knob"), initialSpeedTitle, "fallback must restore initial speed slider title");
        expectEquals(titleOf("play-btn"), initialPlayTitle, "fallback must restore initial play button title");
    }
};

static StyleCatalogTest styleCatalogTest;
