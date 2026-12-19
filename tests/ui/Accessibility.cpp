#include "TestSupport.h"
#include "ui/LiveView.h"
#include "ui/Panel.h"
#include <set>

namespace fb::test {
namespace {
using namespace juce;

// No native window is created. The peer leaves the native handle null, so
// the tests construct handlers using Component::createAccessibilityHandler.
// It still exercises JUCE's actual focus and ComponentPeer::handleKeyPress.
class TestPeer final : public ComponentPeer {
public:
    explicit TestPeer(Component& owner, int flags) : ComponentPeer(owner, flags) {}
    void* getNativeHandle() const override { return nullptr; }
    void setVisible(bool) override {}
    void setTitle(const String&) override {}
    void setBounds(const Rectangle<int>& bounds, bool) override { area = bounds; }
    Rectangle<int> getBounds() const override { return area; }
    Point<float> localToGlobal(Point<float> point) override { return point; }
    Point<float> globalToLocal(Point<float> point) override { return point; }
    void setMinimised(bool) override {}
    bool isMinimised() const override { return false; }
    bool isShowing() const override { return true; }
    void setFullScreen(bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon(const Image&) override {}
    bool contains(Point<int> point, bool) const override { return area.contains(point); }
    OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop(bool) override { return false; }
    void toFront(bool) override {}
    void toBehind(ComponentPeer*) override {}
    bool isFocused() const override { return true; }
    void grabFocus() override {}
    void repaint(const Rectangle<int>&) override {}
    void performAnyPendingRepaintsNow() override {}
    void setAlpha(float) override {}
    StringArray getAvailableRenderingEngines() override { return {}; }
    void textInputRequired(Point<int>, TextInputTarget&) override {}
private:
    Rectangle<int> area;
};

struct TestWindow final : Component {
    TestWindow() {
        addAndMakeVisible(panel);
        setSize(1260, 726);
        setVisible(true);
        addToDesktop(0);
        panel.grabKeyboardFocus();
    }
    ~TestWindow() override {
        Component::unfocusAllComponents();
        removeFromDesktop();
    }
    ComponentPeer* createNewPeer(int styleFlags, void*) override {
        return new TestPeer(*this, styleFlags);
    }
    bool press(int code, ModifierKeys mods = {}) { return getPeer()->handleKeyPress(KeyPress(code, mods, code >= 32 && code <= 126 ? juce_wchar(code) : 0)); }
    TempDir folder{"accessibility"};
    Device device{false};
    Panel panel{device, File(folder.path.string())};
};

std::unique_ptr<AccessibilityHandler> handler(Component& component) {
    CHECK(component.getAccessibilityHandler() == nullptr);
    return component.createAccessibilityHandler();
}

void checkNames(const std::vector<Component*>& stops) {
    std::set<String> unique;
    for (auto* control : stops) {
        REQUIRE(control->isAccessible());
        auto node = handler(*control);
        REQUIRE(node != nullptr);
        const auto title = node->getTitle();
        INFO("Reachable control " << control->getName() << " / " << control->getTitle());
        CHECK(title.trim().length() >= 3);
        CHECK(title != "Button");
        CHECK(unique.insert(title).second);
        CHECK(node->getRole() != AccessibilityRole::unspecified);
    }
}

int section(Panel& panel, const Component* control) {
    const std::array<Component*, 7> groups{&panel.headerPanel(), &panel.transportPanel(), nullptr,
        &panel.footerPanel(), &panel.projectPanel(), &panel.patternBank(), &panel.mixerPanel()};
    for (int i = 0; i < int(groups.size()); ++i)
        if (groups[size_t(i)] && groups[size_t(i)]->isParentOf(control)) return i;
    return 2;
}

void checkTraversal(TestWindow& window) {
    auto& panel = window.panel;
    const auto stops = panel.createKeyboardFocusTraverser()->getAllComponents(&panel);
    REQUIRE_FALSE(stops.empty());
    checkNames(stops);
    std::vector<int> groups;
    for (auto* stop : stops) {
        CHECK(stop->isEnabled());
        CHECK(stop->isShowing());
        if (panel.currentLayout().narrow && panel.isSidePanelOpen() && section(panel, stop) < 4) {
            const auto o = panel.currentLayout().sidePanel;
            const auto bounds = panel.getLocalArea(stop, stop->getLocalBounds());
            CHECK_FALSE(bounds.intersects(Rectangle<int>{o.x, o.y, o.w, o.h}));
        }
        groups.push_back(section(panel, stop));
    }
    CHECK(std::is_sorted(groups.begin(), groups.end()));
    stops.front()->grabKeyboardFocus();
    REQUIRE(Component::getCurrentlyFocusedComponent() == stops.front());
    for (size_t i = 1; i <= stops.size(); ++i) {
        REQUIRE(window.press(KeyPress::tabKey));
        REQUIRE(Component::getCurrentlyFocusedComponent() == stops[i % stops.size()]);
    }
    for (size_t i = stops.size(); i > 0; --i) {
        REQUIRE(window.press(KeyPress::tabKey, ModifierKeys::shiftModifier));
        REQUIRE(Component::getCurrentlyFocusedComponent() == stops[i - 1]);
    }
}
}

TEST_CASE("Accessibility names and Tab traversal follow all tracks, views and layouts") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    constexpr std::array sizes{Point{1260, 726}, Point{1000, 726}, Point{1260, 620}, Point{880, 600}};
    for (const auto size : sizes)
        for (int track = 0; track < 4; ++track) {
            INFO(size.toString() << " track " << track);
            panel.applyLayout(ui::layoutWindow(size.x, size.y));
            window->press('1' + track);
            checkTraversal(*window);
            for (char view : String("PBRVCLTF").toStdString()) {
                INFO("View " << view);
                REQUIRE(window->press(view));
                checkTraversal(*window);
                if (panel.sidePanelAvailable()) {
                    REQUIRE(window->press('I'));
                    checkTraversal(*window);
                    REQUIRE(window->press(KeyPress::escapeKey));
                }
                panel.applyLayout(ui::layoutWindow(1260, 726));
                checkTraversal(*window);
                REQUIRE(window->press(KeyPress::escapeKey));
                REQUIRE(Component::getCurrentlyFocusedComponent() != nullptr);
                CHECK(Component::getCurrentlyFocusedComponent()->isShowing());
                panel.applyLayout(ui::layoutWindow(size.x, size.y));
                window->press('1' + track);
            }
        }
}

TEST_CASE("Accessibility announces transitions once and stays quiet in playback") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    auto& engine = window->device.engine;
    StringArray announcements;
    panel.setAnnouncementListener([&](const String& message) { announcements.add(message); });
    REQUIRE(window->press('2'));
    REQUIRE(window->press('2'));
    REQUIRE(window->press('P'));
    REQUIRE(window->press(KeyPress::escapeKey));
    panel.applyLayout(ui::layoutWindow(880, 600));
    REQUIRE(window->press('I'));
    REQUIRE(window->press(KeyPress::escapeKey));
    const StringArray expected{"Acid B", "Piano roll opened", "Piano roll closed",
                               "Side panel opened", "Side panel closed"};
    CHECK(announcements == expected);
    announcements.clear();
    engine.play();
    for (int i = 0; i < 30 * 60; ++i) panel.pollUi();
    engine.stop();
    CHECK(announcements.isEmpty());
    panel.setAnnouncementListener({});
}

TEST_CASE("Accessibility F6 covers all sections and restores focus from hidden controls") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    auto* acid = button(panel.headerPanel(), "Acid A");
    REQUIRE(acid != nullptr);
    acid->grabKeyboardFocus();
    for (int expected : {1, 2, 3, 4, 5, 6, 0}) {
        REQUIRE(window->press(KeyPress::F6Key));
        CHECK(section(panel, Component::getCurrentlyFocusedComponent()) == expected);
    }
    for (int expected : {6, 5, 4, 3, 2, 1, 0}) {
        REQUIRE(window->press(KeyPress::F6Key, ModifierKeys::shiftModifier));
        CHECK(section(panel, Component::getCurrentlyFocusedComponent()) == expected);
    }
    for (char view : String("PBRVCLTF").toStdString()) {
        acid->grabKeyboardFocus();
        REQUIRE(window->press(view));
        CHECK(section(panel, Component::getCurrentlyFocusedComponent()) == 2);
        REQUIRE(window->press(KeyPress::escapeKey));
        CHECK(Component::getCurrentlyFocusedComponent() == acid);
    }
    panel.applyLayout(ui::layoutWindow(880, 600));
    for (int expected : {6, 5, 4, 3, 2, 1, 0}) {
        REQUIRE(window->press(KeyPress::F6Key, ModifierKeys::shiftModifier));
        CHECK(section(panel, Component::getCurrentlyFocusedComponent()) == expected);
        CHECK(panel.isSidePanelOpen() == (expected >= 4));
    }
    auto* tempo = slider(panel.transportPanel(), "Tempo");
    REQUIRE(tempo != nullptr);
    tempo->grabKeyboardFocus();
    window->device.engine.midiIn.arm(true);
    panel.pollUi();
    CHECK_FALSE(tempo->isEnabled());
    auto* current = Component::getCurrentlyFocusedComponent();
    REQUIRE(current != nullptr);
    CHECK(current != tempo);
    CHECK(current->isEnabled());

    REQUIRE(window->press('3'));
    REQUIRE(window->press(']'));
    REQUIRE(window->press('I'));
    REQUIRE(panel.isSidePanelOpen());
    for (int i = 0; i < 16 && section(panel, Component::getCurrentlyFocusedComponent()) == 2; ++i)
        REQUIRE(window->press(KeyPress::rightKey));
    CHECK(section(panel, Component::getCurrentlyFocusedComponent()) == 0);
    REQUIRE(window->press(KeyPress::escapeKey));
    CHECK_FALSE(panel.isSidePanelOpen());
}

TEST_CASE("Accessibility F6 lands on the control in use") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    const auto at = [] {
        auto* current = Component::getCurrentlyFocusedComponent();
        auto* asButton = dynamic_cast<Button*>(current);
        return !current ? String() : asButton && current->getTitle().isEmpty() ? asButton->getButtonText()
                                                                               : current->getTitle();
    };
    const auto f6 = [&] { REQUIRE(window->press(KeyPress::F6Key)); return at(); };
    REQUIRE(window->press('2'));
    auto* third = button(panel.patternBank(), "Acid B pattern " + String(Pattern::label(2)));
    REQUIRE(third != nullptr);
    click(*third);
    for (int i = 0; i < 4; ++i) REQUIRE(window->press(']'));
    button(panel.headerPanel(), "Acid A")->grabKeyboardFocus();
    CHECK(f6() == "Tempo");
    CHECK(f6() == "Acid B step 5 note");
    CHECK(f6() == "Song view");
    CHECK(f6() == "Save");
    CHECK(f6() == third->getTitle());
    CHECK(f6() == "Acid B gain");
    CHECK(f6() == "Acid B");
    REQUIRE(window->press('4'));
    CHECK(f6() == "Tempo");
    CHECK(f6() == "Drum 09 grid");
}

TEST_CASE("Accessibility opening a view never leaves the arrow keys on a setting") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    for (const auto size : {Point{1260, 726}, Point{880, 600}}) {
        panel.applyLayout(ui::layoutWindow(size.x, size.y));
        for (int track = 0; track < 4; ++track)
            for (char view : String("PBRVCLTF").toStdString()) {
                INFO("View " << view << " track " << track << " width " << size.x);
                window->press('1' + track);
                REQUIRE(window->press(view));
                auto* opened = Component::getCurrentlyFocusedComponent();
                REQUIRE(opened != nullptr);
                CHECK(section(panel, opened) == 2);
                CHECK(dynamic_cast<Slider*>(opened) == nullptr);
                CHECK(dynamic_cast<ComboBox*>(opened) == nullptr);
                CHECK(dynamic_cast<TextEditor*>(opened) == nullptr);
                const auto before = Project::capture(panel.engine());
                for (int key : {KeyPress::upKey, KeyPress::downKey, KeyPress::leftKey, KeyPress::rightKey})
                    window->press(key);
                // The roll's grid is for editing notes, so arrows move them there.
                if (view != 'P') CHECK(Project::capture(panel.engine()) == before);
                // F6 all the way round comes back to the same control.
                opened->grabKeyboardFocus();
                for (int i = 0; i < 7; ++i) REQUIRE(window->press(KeyPress::F6Key));
                CHECK(Component::getCurrentlyFocusedComponent() == opened);
                REQUIRE(window->press(KeyPress::escapeKey));
            }
    }
}

TEST_CASE("Live keeps A to D for launching patterns") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    auto* view = findType<LiveView>(panel);
    REQUIRE(view != nullptr);
    REQUIRE(window->press('L'));
    for (int track = 0; track < 4; ++track)
        for (int slot = 3; slot >= 0; --slot) {
            INFO("Track " << track << " pattern " << slot);
            window->press('1' + track);
            REQUIRE(window->press('A' + slot));
            CHECK(view->isVisible());
            CHECK(panel.engine().tracks[size_t(track)].selected() == slot);
        }
}

TEST_CASE("Accessibility focus follows the selected synth step") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    auto* on = button(panel.synthPattern(), "Acid A step 1 on");
    REQUIRE(on != nullptr);
    on->grabKeyboardFocus();
    REQUIRE(window->press(']'));
    CHECK(Component::getCurrentlyFocusedComponent()->getTitle() == "Acid A step 2 on");
    REQUIRE(window->press(KeyPress::rightKey));
    CHECK(Component::getCurrentlyFocusedComponent()->getTitle() == "Acid A step 3 on");
    REQUIRE(window->press(KeyPress::tabKey));
    CHECK(Component::getCurrentlyFocusedComponent()->getTitle() == "Acid A step 3 accent");
    // Closing a view on another track returns to the editor now showing.
    REQUIRE(window->press('L'));
    REQUIRE(window->press('3'));
    REQUIRE(window->press('L'));
    CHECK(Component::getCurrentlyFocusedComponent()->getTitle() == "Drum 08 grid");
}

TEST_CASE("Accessibility reports cursor moves and step edits made by key") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    StringArray heard;
    panel.setAnnouncementListener([&](const String& text) { heard.add(text); });
    const auto step = panel.engine().bass[0].pattern.get(0);
    REQUIRE(window->press('G'));
    REQUIRE(window->press('A'));
    REQUIRE(window->press('S'));
    const auto flag = [](bool was) { return String(was ? " off" : " on"); };
    CHECK(heard == StringArray{"Step 1" + flag(step.enabled), "Step 1 accent" + flag(step.accent),
                               "Step 1 slide" + flag(step.slide)});
    panel.setAnnouncementListener({});
    heard.clear();

    REQUIRE(window->press('3'));
    REQUIRE(window->press(']'));
    auto* cursor = dynamic_cast<ui::CursorSurface*>(Component::getCurrentlyFocusedComponent());
    REQUIRE(cursor != nullptr);
    cursor->cursorListener = [&](const String& text) { heard.add(text); };
    REQUIRE(window->press(KeyPress::rightKey));
    REQUIRE(window->press(KeyPress::downKey));
    REQUIRE(window->press(KeyPress::returnKey));
    REQUIRE(heard.size() == 3);
    CHECK(heard[0].contains("step 3"));
    CHECK(heard[1].startsWith("Snare step 3"));
    CHECK(heard[1] != heard[2]);
    heard.clear();
    panel.engine().play();
    for (int i = 0; i < 300; ++i) panel.pollUi();
    panel.engine().stop();
    CHECK(heard.isEmpty());

    REQUIRE(window->press('1'));
    REQUIRE(window->press('P'));
    auto* roll = dynamic_cast<ui::CursorSurface*>(Component::getCurrentlyFocusedComponent());
    REQUIRE(roll != nullptr);
    roll->cursorListener = [&](const String& text) { heard.add(text); };
    REQUIRE(window->press(']'));
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].contains("step 2"));
}

TEST_CASE("Accessibility reports stable mixer names, units and engine mute state") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    auto* mute = button(panel.mixerPanel(), "Acid A mixer mute");
    auto* gain = slider(panel.mixerPanel(), "Acid A gain");
    REQUIRE(mute != nullptr);
    REQUIRE(gain != nullptr);
    const auto node = handler(*mute);
    CHECK(node->getRole() == AccessibilityRole::toggleButton);
    CHECK(node->getCurrentState().isCheckable());
    CHECK_FALSE(node->getCurrentState().isChecked());
    window->device.engine.tracks[0].muted.store(true);
    panel.pollUi();
    CHECK(node->getTitle() == "Acid A mixer mute");
    CHECK(node->getCurrentState().isChecked());
    CHECK(node->getValueInterface()->getCurrentValueAsString() == "On");
    mute->setEnabled(false);
    CHECK_FALSE(node->getCurrentState().isFocusable());
    gain->grabKeyboardFocus();
    const auto value = handler(*gain);
    REQUIRE(window->press(KeyPress::leftKey));
    REQUIRE(window->press(KeyPress::leftKey));
    CHECK(value->getRole() == AccessibilityRole::slider);
    CHECK(value->getValueInterface()->getCurrentValueAsString() == "-2 dB");
    REQUIRE(gain->hasKeyboardFocus(false));
    REQUIRE(gain->isDoubleClickReturnEnabled());
    REQUIRE(window->press(KeyPress::backspaceKey));
    CHECK(value->getValueInterface()->getCurrentValueAsString() == "0 dB");
}

TEST_CASE("Accessibility keyboard edits notes, types a setting and switches view while compact") {
    auto window = std::make_unique<TestWindow>();
    auto& panel = window->panel;
    auto& engine = window->device.engine;
    REQUIRE(window->press('2'));
    const auto old = engine.bass[1].pattern.get(1);
    REQUIRE(window->press(']'));
    REQUIRE(window->press('G'));
    REQUIRE(window->press('A'));
    REQUIRE(window->press('S'));
    auto step = engine.bass[1].pattern.get(1);
    CHECK(step.enabled != old.enabled);
    CHECK(step.accent != old.accent);
    CHECK(step.slide != old.slide);
    REQUIRE(window->press('Z', ModifierKeys::commandModifier));
    CHECK(engine.bass[1].pattern.get(1).slide == old.slide);
    REQUIRE(window->press('Z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier));
    CHECK(engine.bass[1].pattern.get(1).slide == step.slide);

    auto* cutoff = slider(panel.synthVoice(), "Acid B Cutoff");
    REQUIRE(cutoff != nullptr);
    cutoff->grabKeyboardFocus();
    REQUIRE(window->press(KeyPress::returnKey));
    auto* entry = dynamic_cast<TextEditor*>(Component::getCurrentlyFocusedComponent());
    REQUIRE(entry != nullptr);
    REQUIRE(window->press('A', ModifierKeys::commandModifier));
    REQUIRE(window->press('6'));
    REQUIRE(window->press('1'));
    REQUIRE(window->press('0'));
    // Escape closes the numeric editor and brings back the slider.
    REQUIRE(window->press(KeyPress::escapeKey));
    CHECK(cutoff->hasKeyboardFocus(true));

    panel.headerPanel().grabKeyboardFocus();
    REQUIRE(window->press('3'));
    REQUIRE(panel.trackIndex() == 2);
    REQUIRE(window->press(']'));
    REQUIRE(window->press(KeyPress::downKey));
    const auto hit = panel.grid().selectedHit();
    REQUIRE(window->press(KeyPress::returnKey));
    CHECK(panel.grid().selectedHit().enabled != hit.enabled);
    REQUIRE(window->press('A'));
    CHECK(panel.grid().selectedHit().accent);
    REQUIRE(window->press('M', ModifierKeys::commandModifier | ModifierKeys::shiftModifier));
    REQUIRE(Component::getCurrentlyFocusedComponent() != nullptr);
    auto* port = panel.timelinePanel().findChildWithID("MidiOutputPort");
    REQUIRE(port != nullptr);
    CHECK_FALSE(port->isEnabled());
    CHECK(section(panel, Component::getCurrentlyFocusedComponent()) == 2);
    panel.applyLayout(ui::layoutWindow(880, 600));
    REQUIRE(window->press('I'));
    REQUIRE(window->press(KeyPress::escapeKey));
    REQUIRE(window->press(KeyPress::escapeKey));
    CHECK_FALSE(panel.timelinePanel().isVisible());
    panel.applyLayout(ui::layoutWindow(1260, 726));
    REQUIRE(Component::getCurrentlyFocusedComponent() != nullptr);
    CHECK(Component::getCurrentlyFocusedComponent()->isShowing());
}

TEST_CASE("Accessibility text and focus colours meet contrast targets") {
    auto window = std::make_unique<TestWindow>();
    auto& mixer = window->panel.mixerPanel();
    const auto snapshot = mixer.createComponentSnapshot(mixer.getLocalBounds());
    const auto background = snapshot.getPixelAt(97, 17);
    double best = 1.0;
    for (int x = 101; x < 145; ++x)
        for (int y = 9; y < 28; ++y)
            best = std::max(best, ui::contrast(snapshot.getPixelAt(x, y), background));
    CHECK(best >= 4.5);
    CHECK(ui::contrast(ui::dim, ui::surface) >= 4.5);
    CHECK(ui::contrast(ui::dim, ui::keyFill) >= 4.5);
    CHECK(ui::contrast(ui::ink, ui::amber) >= 4.5);
    CHECK(ui::contrast(ui::ink, ui::mint) >= 4.5);
    CHECK(ui::contrast(ui::ink, ui::lilac) >= 4.5);
    CHECK(ui::contrast(Colours::black, Colours::white) >= 3.0);
}
}
