#include <JuceHeader.h>
#include <cmath>

#include "Input/KeyboardMidiMapper.h"
#include "Midi/MidiChannelMapper.h"
#include "UI/CustomKeyboard.h"
#include "UI/KeyboardTypes.h"
#include "UI/jive/DesignTokens.h"

// =============================================================================
// Tests for the CustomKeyboard hit-mapping geometry (AUDIT TEST-007):
//   - white-key hit mapping (absolute note from component-local x)
//   - black keys take priority over white keys in the black-key zone
//   - out-of-range positions return -1
//   - setAvailableRange shrinks the hit area
//
// NOTE (TEST-007 scope): the audit's "AdsrCurve drag clamping" sub-item no
// longer applies — AdsrCurveComponent is a paint-only component with no
// mouse interaction; ADSR values are clamped in AudioEngine::setAdsr
// (covered by AudioEngineTest).
// =============================================================================

namespace {

int countWhiteKeys(int rangeLow, int n) {
    int count = 0;
    for (int note = rangeLow; note <= n; ++note) {
        if (devpiano::ui::isWhiteKey(note)) {
            ++count;
        }
    }
    return count;
}

const devpiano::ui::KeyGeometry* keyForNote(const CustomKeyboard& keyboard, int note) {
    for (const auto& key : keyboard.getKeyGeometries()) {
        if (key.midiNote == note) {
            return &key;
        }
    }
    return nullptr;
}

juce::Point<int> keyCentre(const CustomKeyboard& keyboard, int note) {
    if (const auto* key = keyForNote(keyboard, note)) {
        return { juce::roundToInt(key->bounds.getCentreX()), juce::roundToInt(key->bounds.getCentreY()) };
    }
    return { -1, -1 };
}

} // namespace

class KeyboardHitMappingTest final : public juce::UnitTest {
public:
    KeyboardHitMappingTest()
        : juce::UnitTest("CustomKeyboard: hit mapping and octave scrolling", "DevPiano/UI") {
    }

    void runTest() override {
        testWhiteKeyHits();
        testDefaultKeyboardFitsViewport();
        testBlackKeyPriority();
        testOutOfRange();
        testAvailableRange();
        testReleaseHeldMouseNote();
        testDestructorReleasesHeldMouseNote();
        testMultiChannelColorVisualization();
        testMouseDragGlissando();
        testMouseReleaseUsesMappedIdentityAfterMapperChange();
        testMessageThreadListenerAndTimerBehavior();
        testResizePreservesHeldKeyVisuals();
        testResizePreservesDecayingKeyVisuals();
        testAvailableRangeClearsRetiredVisuals();
        testFadeEndpointsTerminate();
        testProjectedCustomizationColours();
        testStackedLabelLayout();
    }

private:
    void testWhiteKeyHits() {
        testCase("white-key centres map to notes in the standard 88-key range", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);

            expectEquals(kb.findNoteAt(keyCentre(kb, 60)), 60);
            expectEquals(kb.findNoteAt(keyCentre(kb, 36)), 36);
            expectEquals(kb.findNoteAt(keyCentre(kb, 21)), 21, "lowest white key A0");
            expectEquals(kb.findNoteAt(keyCentre(kb, 108)), 108, "highest white key C8");
        });

        testCase("wide viewport centres the keybed and preserves empty side margins", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            constexpr int visibleWidth = 1888;
            kb.updateViewportBounds(visibleWidth, 138);

            const auto contentWidth = static_cast<float>(countWhiteKeys(21, 108)) * kb.getKeyboardSettings().keyWidth;
            const auto expectedOffset = (static_cast<float>(visibleWidth) - contentWidth) * 0.5f;
            expect(std::abs(kb.getKeybedOffsetX() - expectedOffset) < 0.01f, "keybed is horizontally centred");
            expectEquals(kb.findNoteAt(keyCentre(kb, 60)), 60);
            expectEquals(kb.findNoteAt({ juce::roundToInt(expectedOffset) - 10, 69 }), -1, "left margin misses");
            expectEquals(kb.findNoteAt({ visibleWidth - 10, 69 }), -1, "right margin misses");
        });

        testCase("taller viewport centres a proportionate keybed without stretching it", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            kb.updateViewportBounds(1888, 170);

            const auto* middleC = keyForNote(kb, 60);
            expect(middleC != nullptr);
            if (middleC == nullptr) {
                return;
            }

            const auto keyWidth = kb.getKeyboardSettings().keyWidth;
            expectEquals(kb.getHeight(), 170, "component fills the taller viewport");
            expect(std::abs(middleC->bounds.getHeight() - keyWidth * 6.4f) < 0.01f,
                   "white-key length remains proportional to its width");
            const auto centre = keyCentre(kb, 60);
            expectEquals(kb.findNoteAt(centre), 60);
            expectEquals(kb.findNoteAt({ centre.x, 160 }), -1, "centred vertical padding is not a key");
        });
    }

    void testDefaultKeyboardFitsViewport() {
        testCase("default viewport fits the full keybed while a narrow viewport requires scrolling", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            const auto* lowestKey = keyForNote(kb, 21);
            expect(lowestKey != nullptr);
            if (lowestKey == nullptr) {
                return;
            }

            const auto visibleHeight = juce::roundToInt(lowestKey->bounds.getHeight());
            const auto defaultWidth = devpiano::ui::DesignTokens::get().windowDefaultWidth() - 32;
            const auto narrowWidth = devpiano::ui::DesignTokens::get().windowMinWidth() - 32;
            const auto keybedWidth
                = juce::roundToInt(static_cast<float>(countWhiteKeys(21, 108)) * kb.getKeyboardSettings().keyWidth);

            kb.updateViewportBounds(defaultWidth, visibleHeight);
            expectEquals(kb.getWidth(), defaultWidth, "default window displays the complete keybed");
            expect(kb.getWidth() >= keybedWidth);

            kb.updateViewportBounds(narrowWidth, visibleHeight);
            expectEquals(kb.getWidth(), keybedWidth, "narrow viewport keeps the full scrollable keybed width");
            expect(kb.getWidth() > narrowWidth, "narrow viewport leaves horizontal content to scroll");
        });
    }

    void testBlackKeyPriority() {
        testCase("black-key zone hits the black note, below it the right white key", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            const auto* cSharp = keyForNote(kb, 61);
            expect(cSharp != nullptr);
            if (cSharp == nullptr) {
                return;
            }

            const auto centre = keyCentre(kb, 61);
            expectEquals(kb.findNoteAt(centre), 61, "black key wins inside its bounds");
            const auto belowBlack = juce::Point<int> { centre.x, juce::roundToInt(cSharp->bounds.getBottom() + 5.0f) };
            expectEquals(kb.findNoteAt(belowBlack), 62, "below the black key the right white key receives the hit");
        });

        testCase("D# (note 63) black key sits between D and E", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            expectEquals(kb.findNoteAt(keyCentre(kb, 63)), 63);
        });
    }

    void testOutOfRange() {
        testCase("positions beyond the keybed return -1", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            kb.setSize(2000, 128);

            expectEquals(kb.findNoteAt({ 5000, 64 }), -1, "far right must miss");
            expectEquals(kb.findNoteAt({ -10, 64 }), -1, "negative x must miss");
        });
    }

    void testAvailableRange() {
        testCase("setAvailableRange shrinks the hit area", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            kb.setAvailableRange(24, 96);
            const auto totalWidth
                = juce::roundToInt(static_cast<float>(countWhiteKeys(24, 96)) * kb.getKeyboardSettings().keyWidth);
            kb.setSize(totalWidth, 138);

            expectEquals(kb.findNoteAt({ totalWidth + 50, 69 }), -1, "beyond the range must miss");
            expectEquals(kb.findNoteAt(keyCentre(kb, 60)), 60, "in-range note must hit");
            expectEquals(kb.findNoteAt(keyCentre(kb, 96)), 96);
        });
    }

    void testReleaseHeldMouseNote() {
        testCase("releaseHeldMouseNote is a no-op without a held mouse note", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            int callbackCount = 0;
            kb.onNoteOff = [&](const devpiano::core::MidiNoteIdentity&) { ++callbackCount; };

            // 无鼠标按住的音符时调用必须为 no-op（失焦 Panic 的幂等性）。
            kb.releaseHeldMouseNote();
            kb.releaseHeldMouseNote();
            expectEquals(callbackCount, 0, "no callback without a held note");
        });

        // 注：鼠标按下后的主动释放路径（失焦 Panic 调用 releaseHeldMouseNote）
        // 尚无用例；合成 MouseEvent 可在无头环境模拟按下（见下方析构释放用例）。
    }

    void testDestructorReleasesHeldMouseNote() {
        testCase("destructor releases a mouse-held note", [&] {
            juce::MidiKeyboardState ks;
            int noteOnCount = 0;
            int noteOffCount = 0;
            {
                CustomKeyboard kb(ks);
                kb.setKeyboardLayout(KeyboardMidiMapper().createQwertySnapshot());
                kb.setSize(1248, 120);
                kb.onNoteOn = [&](int note, int channel, float) {
                    ++noteOnCount;
                    return devpiano::core::MidiNoteIdentity {
                        devpiano::core::MidiNoteNumber::fromClamped(note),
                        devpiano::core::MidiChannel::fromClamped(channel),
                    };
                };
                kb.onNoteOff = [&](const devpiano::core::MidiNoteIdentity&) { ++noteOffCount; };

                auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto xC4 = static_cast<float>(keyCentre(kb, 60).x);
                juce::MouseEvent downEvent(source, { xC4, 80.0f }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f,
                                           0.0f, 0.0f, 0.0f, &kb, &kb, juce::Time::getCurrentTime(), { xC4, 80.0f },
                                           juce::Time::getCurrentTime(), 1, false);
                static_cast<juce::Component&>(kb).mouseDown(downEvent);
                expectEquals(noteOnCount, 1, "mouse down must trigger one note-on");
                expectEquals(noteOffCount, 0, "no note-off while the mouse remains held");
            }
            expectEquals(noteOffCount, 1, "destruction must release the held note exactly once");
        });
    }

    void testMouseDragGlissando() {
        testCase("mouse drag glissando across keys triggers noteOff and noteOn", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            kb.setKeyboardLayout(KeyboardMidiMapper().createQwertySnapshot());
            kb.setSize(1248, 120);

            // Focus configuration check
            expect(!kb.getWantsKeyboardFocus(), "CustomKeyboard does not want keyboard focus");
            expect(!kb.getMouseClickGrabsKeyboardFocus(), "CustomKeyboard does not grab focus on mouse click");

            std::vector<int> notesOn;
            std::vector<int> notesOff;
            kb.onNoteOn = [&](int note, int sourceChannel, float) {
                notesOn.push_back(note);
                return devpiano::core::MidiNoteIdentity { devpiano::core::MidiNoteNumber::fromClamped(note),
                                                          devpiano::core::MidiChannel::fromClamped(sourceChannel) };
            };
            kb.onNoteOff
                = [&](const devpiano::core::MidiNoteIdentity& identity) { notesOff.push_back(identity.note.value); };

            auto source = juce::Desktop::getInstance().getMainMouseSource();
            const auto xC4 = keyCentre(kb, 60).x;
            const auto xD4 = keyCentre(kb, 62).x;
            const auto xE4 = keyCentre(kb, 64).x;

            // 1. Mouse down on C4 (60)
            juce::MouseEvent downEvent(source, { static_cast<float>(xC4), 80.0f },
                                       juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &kb, &kb,
                                       juce::Time::getCurrentTime(), { static_cast<float>(xC4), 80.0f },
                                       juce::Time::getCurrentTime(), 1, false);
            static_cast<juce::Component&>(kb).mouseDown(downEvent);

            expectEquals(notesOn.size(), static_cast<size_t>(1));
            if (!notesOn.empty()) {
                expectEquals(notesOn.back(), 60);
            }

            // 2. Drag to D4 (62)
            juce::MouseEvent dragEvent1(source, { static_cast<float>(xD4), 80.0f },
                                        juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &kb, &kb,
                                        juce::Time::getCurrentTime(), { static_cast<float>(xC4), 80.0f },
                                        juce::Time::getCurrentTime(), 1, true);
            static_cast<juce::Component&>(kb).mouseDrag(dragEvent1);

            expectEquals(notesOn.size(), static_cast<size_t>(2));
            expectEquals(notesOff.size(), static_cast<size_t>(1));
            if (notesOn.size() >= 2) {
                expectEquals(notesOn.back(), 62);
            }
            if (!notesOff.empty()) {
                expectEquals(notesOff.back(), 60);
            }

            // 3. Drag to E4 (64)
            juce::MouseEvent dragEvent2(source, { static_cast<float>(xE4), 80.0f },
                                        juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &kb, &kb,
                                        juce::Time::getCurrentTime(), { static_cast<float>(xC4), 80.0f },
                                        juce::Time::getCurrentTime(), 1, true);
            static_cast<juce::Component&>(kb).mouseDrag(dragEvent2);

            expectEquals(notesOn.size(), static_cast<size_t>(3));
            expectEquals(notesOff.size(), static_cast<size_t>(2));
            if (notesOn.size() >= 3) {
                expectEquals(notesOn.back(), 64);
            }
            if (notesOff.size() >= 2) {
                expectEquals(notesOff.back(), 62);
            }

            // 4. Mouse up releases E4 (64)
            juce::MouseEvent upEvent(source, { static_cast<float>(xE4), 80.0f }, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f,
                                     0.0f, 0.0f, &kb, &kb, juce::Time::getCurrentTime(),
                                     { static_cast<float>(xC4), 80.0f }, juce::Time::getCurrentTime(), 1, false);
            static_cast<juce::Component&>(kb).mouseUp(upEvent);

            expectEquals(notesOff.size(), static_cast<size_t>(3));
            if (notesOff.size() >= 3) {
                expectEquals(notesOff.back(), 64);
            }
        });
    }
    void testMouseReleaseUsesMappedIdentityAfterMapperChange() {
        testCase("mouse release uses the mapped identity captured at press time", [&] {
            devpiano::midi::ChannelMatrix initialMatrix;
            initialMatrix.active = true;
            initialMatrix.channels[0].outputChannel = 3;
            initialMatrix.channels[0].transpose = 12;
            devpiano::midi::MidiChannelMapper initialMapper(initialMatrix, false, 0);

            devpiano::midi::ChannelMatrix updatedMatrix;
            updatedMatrix.active = true;
            updatedMatrix.channels[0].outputChannel = 8;
            updatedMatrix.channels[0].transpose = -12;
            devpiano::midi::MidiChannelMapper updatedMapper(updatedMatrix, false, 0);

            auto* activeMapper = &initialMapper;
            juce::MidiKeyboardState state;
            CustomKeyboard keyboard(state);
            keyboard.setKeyboardLayout(KeyboardMidiMapper().createQwertySnapshot());
            keyboard.setSize(1248, 120);
            keyboard.onNoteOn = [&](int note, int sourceChannel, float velocity) {
                return activeMapper->sendNoteOn(sourceChannel - 1, note, velocity, state);
            };
            keyboard.onNoteOff = [&](const devpiano::core::MidiNoteIdentity& identity) {
                activeMapper->sendNoteOff(identity, 1.0f, state);
            };

            const auto x = keyCentre(keyboard, 60).x;
            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            const juce::MouseEvent pressEvent(source, { static_cast<float>(x), 80.0f },
                                              juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                              &keyboard, &keyboard, juce::Time::getCurrentTime(),
                                              { static_cast<float>(x), 80.0f }, juce::Time::getCurrentTime(), 1, false);
            keyboard.mouseDown(pressEvent);

            expect(state.isNoteOn(4, 72));
            activeMapper = &updatedMapper;
            keyboard.releaseHeldMouseNote();

            expect(!state.isNoteOn(4, 72), "the original mapped note must be released");
            expect(!state.isNoteOn(9, 48), "the replacement mapping must not receive the old note-off");
        });
    }

    void testMultiChannelColorVisualization() {
        testCase("multi-channel noteOn maps distinct channel colors in channel colorMode", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);

            devpiano::ui::KeyboardSettings settings;
            settings.colourMode = devpiano::ui::KeyColourMode::channel;
            kb.setKeyboardSettings(settings);
            kb.setSize(1248, 120);

            // Channel 1 -> Note 60 (C4)
            ks.noteOn(1, 60, 0.8f);
            // Channel 2 -> Note 64 (E4)
            ks.noteOn(2, 64, 0.8f);
            // Channel 3 -> Note 67 (G4)
            ks.noteOn(3, 67, 0.8f);

            expectEquals(static_cast<int>(kb.getPerKeyChannel(60)), 0); // 0-based Ch 1
            expectEquals(static_cast<int>(kb.getPerKeyChannel(64)), 1); // 0-based Ch 2
            expectEquals(static_cast<int>(kb.getPerKeyChannel(67)), 2); // 0-based Ch 3

            kb.triggerTimerCallbackForTest();

            juce::Colour c60;
            juce::Colour c64;
            juce::Colour c67;
            bool found60 = false;
            bool found64 = false;
            bool found67 = false;
            for (const auto& k : kb.getKeyGeometries()) {
                const auto& visual = kb.getKeyVisual(k.midiNote);
                if (k.midiNote == 60) {
                    c60 = visual.colour1;
                    found60 = true;
                    expectEquals(visual.fade, 1.0f);
                } else if (k.midiNote == 64) {
                    c64 = visual.colour1;
                    found64 = true;
                    expectEquals(visual.fade, 1.0f);
                } else if (k.midiNote == 67) {
                    c67 = visual.colour1;
                    found67 = true;
                    expectEquals(visual.fade, 1.0f);
                }
            }

            expect(found60 && found64 && found67, "all three notes should be rendered");
            expect(c60 != c64, "Channel 1 and Channel 2 should have distinct colors");
            expect(c64 != c67, "Channel 2 and Channel 3 should have distinct colors");
            expect(c60 != c67, "Channel 1 and Channel 3 should have distinct colors");

            // Release note 60, others stay held
            ks.noteOff(1, 60, 0.0f);
            kb.triggerTimerCallbackForTest();

            for (const auto& k : kb.getKeyGeometries()) {
                const auto& visual = kb.getKeyVisual(k.midiNote);
                if (k.midiNote == 60) {
                    expectLessThan(visual.fade, 1.0f);
                } else if (k.midiNote == 64 || k.midiNote == 67) {
                    expectEquals(visual.fade, 1.0f);
                }
            }
        });
    }

    void testMessageThreadListenerAndTimerBehavior() {
        testCase("CustomKeyboard timer starts on note activity and stops on idle (THR-003)", [&] {
            juce::MidiKeyboardState ks;
            CustomKeyboard kb(ks);
            kb.setSize(1248, 120);
            auto display = kb.getKeyboardSettings();
            display.fadeSpeed = 0.5f;
            display.previewAlpha = 0.0f;
            kb.setKeyboardSettings(display);

            // Initially created, idle tick settles keys and stops the timer
            kb.triggerTimerCallbackForTest();
            expect(!kb.isTimerRunningForTest(),
                   "timer must stop when no notes are active (no blanket always-run timer)");

            // Note on from message thread: wakes the timer and updates per-key channel/velocity
            ks.noteOn(2, 60, 0.75f);
            expect(kb.isTimerRunningForTest(), "handleNoteOn must start timer on note arrival");
            expectEquals(static_cast<int>(kb.getPerKeyChannel(60)), 1);

            // Animation tick steps the fade to 1.0f while held
            kb.triggerTimerCallbackForTest();
            expect(kb.isTimerRunningForTest(), "timer continues running while notes are held");

            // Note off: ensures timer is running for decay animation
            ks.noteOff(2, 60, 0.0f);
            expect(kb.isTimerRunningForTest(), "handleNoteOff must ensure timer running for decay");

            // Tick repeatedly until fade settles below epsilon
            for (int i = 0; i < 60; ++i) {
                kb.triggerTimerCallbackForTest();
            }
            expect(!kb.isTimerRunningForTest(), "timer must stop after key fade settles");

            // External notification (e.g. computer keyboard input) wakes timer
            kb.notifyNoteActivity();
            expect(kb.isTimerRunningForTest(), "notifyNoteActivity must start timer");
            kb.triggerTimerCallbackForTest();
            expect(!kb.isTimerRunningForTest(), "timer settles and stops again");

            // Focus release panic releases held note without assertion or hanging state
            int offCallbackCount = 0;
            kb.onNoteOff = [&](const devpiano::core::MidiNoteIdentity&) { ++offCallbackCount; };
            kb.releaseHeldMouseNote();
            expectEquals(offCallbackCount, 0, "releaseHeldMouseNote without held note is clean no-op");
        });
    }
    void testResizePreservesHeldKeyVisuals() {
        testCase("resize preserves held key fade and colour", [&] {
            juce::MidiKeyboardState state;
            CustomKeyboard keyboard(state);
            keyboard.setSize(1248, 120);

            state.noteOn(1, 60, 0.8f);
            keyboard.triggerTimerCallbackForTest();

            const auto* before = keyForNote(keyboard, 60);
            expect(before != nullptr);
            if (before == nullptr) {
                return;
            }
            const auto& beforeVisual = keyboard.getKeyVisual(60);
            expectEquals(beforeVisual.fade, 1.0f);
            const auto colourBefore = beforeVisual.colour1;

            keyboard.updateViewportBounds(1600, 180);

            const auto* after = keyForNote(keyboard, 60);
            expect(after != nullptr);
            if (after == nullptr) {
                return;
            }
            const auto& afterVisual = keyboard.getKeyVisual(60);
            expectEquals(afterVisual.fade, 1.0f);
            expect(afterVisual.colour1 == colourBefore, "held key keeps its active colour across resize");
        });
    }

    void testResizePreservesDecayingKeyVisuals() {
        testCase("resize preserves an in-flight release fade", [&] {
            juce::MidiKeyboardState state;
            CustomKeyboard keyboard(state);
            auto settings = keyboard.getKeyboardSettings();
            settings.fadeSpeed = 0.9f;
            settings.previewAlpha = 0.0f;
            keyboard.setKeyboardSettings(settings);
            keyboard.setSize(1248, 120);

            state.noteOn(1, 60, 0.8f);
            keyboard.triggerTimerCallbackForTest();
            state.noteOff(1, 60, 0.0f);
            keyboard.triggerTimerCallbackForTest();

            const auto* before = keyForNote(keyboard, 60);
            expect(before != nullptr);
            if (before == nullptr) {
                return;
            }
            const auto fadeBefore = keyboard.getKeyVisual(60).fade;
            expect(fadeBefore > 0.0f && fadeBefore < 1.0f);

            keyboard.updateViewportBounds(1400, 160);

            const auto* after = keyForNote(keyboard, 60);
            expect(after != nullptr);
            if (after == nullptr) {
                return;
            }
            expectWithinAbsoluteError(keyboard.getKeyVisual(60).fade, fadeBefore, 0.00001f);
        });
    }

    void testAvailableRangeClearsRetiredVisuals() {
        testCase("retiring a decaying key does not resurrect its glow on re-expansion", [&] {
            juce::MidiKeyboardState state;
            CustomKeyboard keyboard(state);
            keyboard.setSize(1248, 120);

            state.noteOn(1, 24, 0.8f);
            keyboard.triggerTimerCallbackForTest();
            state.noteOff(1, 24, 0.0f);
            keyboard.triggerTimerCallbackForTest();
            expect(keyboard.getKeyVisual(24).fade > 0.0f && keyboard.getKeyVisual(24).fade < 1.0f);

            keyboard.setAvailableRange(48, 96);
            expectEquals(keyboard.getKeyVisual(24).fade, 0.0f);

            keyboard.setAvailableRange(21, 108);
            expectEquals(keyboard.getKeyVisual(24).fade, 0.0f,
                         "re-expanding the range must not resurrect a retired glow");
        });
    }

    void testProjectedCustomizationColours() {
        testCase("configured white and black key colours follow the final mapping projection", [&] {
            devpiano::midi::ChannelMatrix matrix;
            matrix.channels[0].transpose = 12;
            devpiano::midi::MidiChannelMapper channels(matrix, false, 0);
            KeyboardMidiMapper mapper;
            auto layout = devpiano::core::makeDefaultKeyboardLayout();
            layout.bindings = { devpiano::core::makeNoteBinding('A', 60), devpiano::core::makeNoteBinding('S', 61) };
            mapper.setLayout(layout);
            mapper.setChannelMapper(&channels);
            juce::MidiKeyboardState state;
            CustomKeyboard keyboard(state);
            keyboard.setKeyboardLayout(mapper.createQwertySnapshot());
            auto settings = keyboard.getKeyboardSettings();
            settings.customKeyColours[60] = juce::Colours::magenta;
            settings.customKeyColours[61] = juce::Colours::cyan;
            keyboard.setKeyboardSettings(settings);
            const auto image = keyboard.createComponentSnapshot(keyboard.getLocalBounds());
            for (const auto note : { 72, 73 }) {
                const auto* key = keyForNote(keyboard, note);
                expect(key != nullptr);
                if (key == nullptr) {
                    continue;
                }
                const auto sampleY = key->bounds.getY() + key->bounds.getHeight() * (key->isWhite ? 0.7f : 0.5f);
                const auto pixel
                    = image.getPixelAt(juce::roundToInt(key->bounds.getCentreX()), juce::roundToInt(sampleY));
                const auto expected = note == 72 ? juce::Colours::magenta : juce::Colours::cyan;
                expectEquals<juce::uint64>(pixel.getARGB(), expected.getARGB());
            }
        });
    }

    void testStackedLabelLayout() {
        using devpiano::ui::computeStackedKeyLabelLayout;
        constexpr auto whiteLineHeight = 10.35f;
        constexpr auto whiteLabelHeight = 44.16f;
        constexpr auto blackLineHeight = 9.2f;
        constexpr auto blackLabelHeight = 48.0f;

        testCase("three bindings fit the default white-key label area", [&] {
            const auto layout = computeStackedKeyLabelLayout(3, whiteLabelHeight, whiteLineHeight);
            expectEquals(layout.visibleBindings, 3);
            expectEquals(layout.overflowBindings, 0);
            expectEquals(layout.totalLines, 3);
        });

        testCase("four bindings use the fourth white-key line", [&] {
            const auto layout = computeStackedKeyLabelLayout(4, whiteLabelHeight, whiteLineHeight);
            expectEquals(layout.visibleBindings, 4);
            expectEquals(layout.overflowBindings, 0);
            expectEquals(layout.totalLines, 4);
        });

        testCase("overflow reserves an independent line within the available height", [&] {
            const auto white = computeStackedKeyLabelLayout(5, whiteLabelHeight, whiteLineHeight);
            expectEquals(white.visibleBindings, 3);
            expectEquals(white.overflowBindings, 2);
            expectEquals(white.totalLines, 4);

            const auto black = computeStackedKeyLabelLayout(6, blackLabelHeight, blackLineHeight);
            expectEquals(black.visibleBindings, 4);
            expectEquals(black.overflowBindings, 2);
            expectEquals(black.totalLines, 5);
        });

        testCase("one-line capacity falls back to an inline overflow count", [&] {
            const auto tiny = computeStackedKeyLabelLayout(3, 5.0f, whiteLineHeight);
            expectEquals(tiny.visibleBindings, 1);
            expectEquals(tiny.overflowBindings, 2);
            expectEquals(tiny.totalLines, 1);

            const auto empty = computeStackedKeyLabelLayout(0, whiteLabelHeight, whiteLineHeight);
            expectEquals(empty.totalLines, 0);
        });
    }

    void testFadeEndpointsTerminate() {
        testCase("endpoint and out-of-range decay coefficients remain bounded and settle", [&] {
            for (const auto speed : { 1.0f, 1.5f, 10.0f }) {
                juce::MidiKeyboardState state;
                CustomKeyboard keyboard(state);
                auto settings = keyboard.getKeyboardSettings();
                settings.fadeSpeed = speed;
                settings.previewAlpha = 0.2f;
                keyboard.setKeyboardSettings(settings);
                state.noteOn(1, 60, 1.0f);
                keyboard.triggerTimerCallbackForTest();
                state.noteOff(1, 60, 1.0f);
                for (int frame = 0; frame < 1200 && keyboard.isTimerRunningForTest(); ++frame) {
                    keyboard.triggerTimerCallbackForTest();
                    for (const auto& key : keyboard.getKeyGeometries()) {
                        const auto fade = keyboard.getKeyVisual(key.midiNote).fade;
                        expect(fade >= 0.0f && fade <= 1.0f);
                    }
                }
                expect(!keyboard.isTimerRunningForTest());
                for (const auto& key : keyboard.getKeyGeometries()) {
                    expectWithinAbsoluteError(keyboard.getKeyVisual(key.midiNote).fade, 0.2f, 0.00001f);
                }
            }
        });
    }
};

static KeyboardHitMappingTest keyboardHitMappingTest;
