#include "TestSupport.h"
#include "ui/Panel.h"
#include "ui/HeaderPanel.h"
#include "ui/ProjectPanel.h"
#include "ui/PatternBankPanel.h"
#include "ui/MixerPanel.h"
#include "ui/PlayView.h"
#include "ui/RollView.h"
#include "ui/Sampler.h"
#include "ui/SoundView.h"
#include "ui/ChipView.h"
#include "ui/LiveView.h"
#include "ui/TimelineView.h"
#include "ui/Performance.h"
#include <algorithm>
#include <set>
#include <tuple>

using namespace fb;
using namespace fb::test;

namespace {
struct Window {
    TempDir folder{"responsive"};
    std::unique_ptr<Device> device = std::make_unique<Device>(false);
    std::unique_ptr<Panel> panel;
    Window() {
        panel = std::make_unique<Panel>(*device, juce::File(folder.path.string()));
        panel->setVisible(true);
    }
};

bool isShownAndEnabled(const juce::Component* c, const juce::Component& root) {
    for (; c != nullptr; c = c->getParentComponent()) {
        if (!c->isVisible() || !c->isEnabled()) return false;
        if (c == &root) return true;
    }
    return false;
}

bool isControl(const juce::Component* c) {
    return dynamic_cast<const juce::Button*>(c) != nullptr
        || dynamic_cast<const juce::Slider*>(c) != nullptr
        || dynamic_cast<const juce::ComboBox*>(c) != nullptr
        || dynamic_cast<const juce::TextEditor*>(c) != nullptr;
}

juce::Rectangle<int> panelRect(const juce::Component& c, const Panel& panel) {
    return panel.getLocalArea(&c, c.getLocalBounds());
}

bool insideSidebar(Panel& panel, const juce::Component* c) {
    for (; c != nullptr; c = c->getParentComponent())
        if (c == &panel.projectPanel() || c == &panel.patternBank() || c == &panel.mixerPanel())
            return true;
    return false;
}

std::vector<juce::String> assemblyProblems(Panel& panel, bool open) {
    if (panel.sidePanelAvailable() && panel.isSidePanelOpen() != open)
        panel.toggleSidePanel();
    const auto& layout = panel.currentLayout();
    std::vector<juce::String> problems;
    const auto panelBounds = panel.getLocalBounds();
    std::vector<std::pair<juce::Component*, juce::Rectangle<int>>> controls;
    for (auto* c : descendants(panel)) {
        if (!isControl(c) || !isShownAndEnabled(c, panel)) continue;
        const auto b = c->getBounds();
        auto* parent = c->getParentComponent();
        if (parent && (b.getX() < 0 || b.getY() < 0 || b.getRight() > parent->getWidth()
                       || b.getBottom() > parent->getHeight())) {
            juce::String s;
            s << "clipped control " << c->getName() << " " << c->getTitle() << " bounds "
              << b.toString() << " parent " << parent->getName() << " "
              << parent->getWidth() << "x" << parent->getHeight();
            problems.push_back(s);
        }
        const auto global = panelRect(*c, panel);
        if (!panelBounds.contains(global)) {
            juce::String s;
            s << "outside panel " << c->getName() << " " << c->getTitle() << " " << global.toString();
            problems.push_back(s);
        }
        if (global.getWidth() <= 0 || global.getHeight() <= 0) {
            problems.push_back("empty control " + c->getName() + " " + c->getTitle());
        }
        // The open side panel deliberately overlays the right edge of the editor.
        if (open && layout.narrow && !insideSidebar(panel, c)
            && global.intersects(juce::Rectangle<int>{layout.sidePanel.x, layout.sidePanel.y,
                                                      layout.sidePanel.w, layout.sidePanel.h}))
            continue;
        controls.push_back({c, global});
        const auto cx = global.getCentreX();
        const auto cy = global.getCentreY();
        if (!panel.getLocalBounds().contains(cx, cy)) {
            problems.push_back("centre outside panel " + c->getName() + " " + c->getTitle());
        } else {
            auto* top = panel.getComponentAt(cx, cy);
            bool reachable = top == c || (top != nullptr && (c->isParentOf(top) || top->isParentOf(c)));
            if (!reachable) {
                juce::String s;
                s << "unreachable control " << c->getName() << " " << c->getTitle()
                  << " at " << global.toString() << " hit "
                  << (top ? top->getName() + "/" + top->getTitle() : juce::String("none"));
                problems.push_back(s);
            }
        }
    }
    auto* playView = findType<PlayView>(panel);
    for (size_t i = 0; i < controls.size(); ++i)
        for (size_t j = i + 1; j < controls.size(); ++j) {
            auto* a = controls[i].first;
            auto* b = controls[j].first;
            const bool keys = playView && playView->isParentOf(a) && playView->isParentOf(b)
                && a->getName() == "Note" && b->getName() == "Note";
            if (keys) continue;
            if (controls[i].second.intersects(controls[j].second)) {
                juce::String s;
                s << "overlap " << a->getName() << " " << a->getTitle() << " "
                  << controls[i].second.toString() << " / " << b->getName() << " "
                  << b->getTitle() << " " << controls[j].second.toString();
                problems.push_back(s);
            }
        }
    return problems;
}

void closeAllViews(Panel& panel) {
    panel.showRoll(false);
    panel.showSampler(false);
    panel.showPlaying(false);
    panel.showSound(false);
    panel.showChip(false);
    panel.showLive(false);
    panel.showTimeline(false);
    panel.showEffects(false);
}

void openKeyView(Panel& panel, int view) {
    const std::array<int, 8> keys{'P', 'B', 'R', 'V', 'C', 'L', 'T', 'F'};
    if (view < 0) return;
    panel.keyPressed(juce::KeyPress(keys[size_t(view)]));
}
}

TEST_CASE("Assembled window keeps every control inside, unclipped, separate and reachable") {
    const std::array<std::pair<int, int>, 5> sizes{{
        {1260, 726}, {1024, 700}, {1400, 640}, {880, 600}, {1920, 1080}}};
    std::vector<juce::String> problems;
    int checkedStates = 0;
    for (const auto& size : sizes) {
        Window w;
        auto& panel = *w.panel;
        panel.applyLayout(ui::layoutWindow(size.first, size.second, false));
        for (int track = 0; track < 4; ++track) {
            panel.selectTrack(track);
            for (int view = -1; view < 8; ++view) {
                closeAllViews(panel);
                openKeyView(panel, view);
                for (int mode = 0; mode < 2; ++mode) {
                    const bool wantPoly = mode == 1;
                    const int current = panel.trackIndex();
                    if (!panel.isKit() && current < 2
                        && (panel.engine().bass[size_t(current)].voices() > 1) != wantPoly)
                        panel.togglePoly();
                    for (int sends = 0; sends < 2; ++sends) {
                        const bool currentlySends = textButton(panel.mixerPanel(), "Mixer view")->getButtonText() == "Sends";
                        if (currentlySends != bool(sends)) {
                            auto* viewButton = textButton(panel.mixerPanel(), "Mixer view");
                            viewButton->onClick();
                        }
                        for (bool open : {false, true}) {
                            if (open && !panel.sidePanelAvailable()) continue;
                            ++checkedStates;
                            const auto found = assemblyProblems(panel, open);
                            for (const auto& s : found) {
                                if (problems.size() < 60) {
                                    juce::String line;
                                    line << size.first << "x" << size.second << " track " << track
                                         << " view " << view << " poly " << mode << " sends " << sends
                                         << " open " << int(open) << ": " << s;
                                    problems.push_back(line);
                                }
                            }
                        }
                        if (panel.sidePanelAvailable() && panel.isSidePanelOpen()) panel.toggleSidePanel();
                    }
                }
                closeAllViews(panel);
            }
            const int current = panel.trackIndex();
            if (!panel.isKit() && current < 2 && panel.engine().bass[size_t(current)].voices() > 1)
                panel.togglePoly();
        }
    }
    CHECK(checkedStates > 400);
    juce::String joined;
    for (const auto& s : problems) joined << s << "\n";
    CHECK_MESSAGE(problems.empty(), joined.toStdString());
}

TEST_CASE("Side panel button, shortcut, Esc order, F6 directions and indicators") {
    Window w;
    auto& panel = *w.panel;
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    REQUIRE(panel.sidePanelAvailable());
    auto* toggle = textButton(panel.headerPanel(), "Side panel");
    REQUIRE(toggle != nullptr);
    CHECK(toggle->isVisible());
    CHECK_FALSE(panel.isSidePanelOpen());
    CHECK_FALSE(panel.projectPanel().isVisible());
    CHECK_FALSE(panel.patternBank().isVisible());
    CHECK_FALSE(panel.mixerPanel().isVisible());

    click(*toggle);
    CHECK(panel.isSidePanelOpen());
    CHECK(toggle->getButtonText() == "Close");
    CHECK(panel.projectPanel().isVisible());
    CHECK(panel.patternBank().isVisible());
    CHECK(panel.mixerPanel().isVisible());
    click(*toggle);
    CHECK_FALSE(panel.isSidePanelOpen());
    CHECK(toggle->getButtonText() == "Panels");

    // I toggles the side panel, including from an overlay view.
    panel.keyPressed(juce::KeyPress('P'));
    REQUIRE(findType<RollView>(panel) != nullptr);
    CHECK(findType<RollView>(panel)->isVisible());
    CHECK(panel.keyPressed(juce::KeyPress('I')));
    CHECK(panel.isSidePanelOpen());
    // Esc closes the open side panel first and leaves the view open.
    CHECK(panel.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    CHECK_FALSE(panel.isSidePanelOpen());
    CHECK(findType<RollView>(panel)->isVisible());
    CHECK(panel.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    CHECK_FALSE(findType<RollView>(panel)->isVisible());

    // F6 forward: transport, editor, Song, then the three side panel parts.
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    CHECK_FALSE(panel.isSidePanelOpen());
    const auto f6 = [&] { panel.keyPressed(juce::KeyPress(juce::KeyPress::F6Key)); };
    const auto back = [&] {
        panel.keyPressed(juce::KeyPress(juce::KeyPress::F6Key,
                                        juce::ModifierKeys::shiftModifier, 0));
    };
    f6(); CHECK_FALSE(panel.isSidePanelOpen()); // transport
    f6(); CHECK_FALSE(panel.isSidePanelOpen()); // editor
    f6(); CHECK_FALSE(panel.isSidePanelOpen()); // Song
    f6(); CHECK(panel.isSidePanelOpen());        // project
    f6(); CHECK(panel.isSidePanelOpen());        // pattern bank
    f6(); CHECK(panel.isSidePanelOpen());        // mixer
    f6(); CHECK_FALSE(panel.isSidePanelOpen());  // back to transport
    // F6 backwards enters the panel at mixer and leaves at Song.
    back(); CHECK(panel.isSidePanelOpen());      // mixer
    back(); CHECK(panel.isSidePanelOpen());      // pattern bank
    back(); CHECK(panel.isSidePanelOpen());      // project
    back(); CHECK_FALSE(panel.isSidePanelOpen()); // Song
    back(); CHECK_FALSE(panel.isSidePanelOpen()); // editor
    // If the user opened the panel, F6 leaving it leaves it open.
    panel.keyPressed(juce::KeyPress('I'));
    CHECK(panel.isSidePanelOpen());
    f6(); CHECK(panel.isSidePanelOpen());
    f6(); CHECK(panel.isSidePanelOpen());
    f6(); CHECK(panel.isSidePanelOpen()); // still open because F6 did not open it
    panel.keyPressed(juce::KeyPress('I'));
    CHECK_FALSE(panel.isSidePanelOpen());

    // Unsaved dot follows project polls; progress appears only while closed.
    panel.keyPressed(juce::KeyPress('1'));
    auto* note = find<juce::Slider>(panel.synthPattern(), "MIDI note");
    REQUIRE(note != nullptr);
    setValue(*note, note->getValue() + 1);
    for (int i = 0; i < 12; ++i) panel.pollWorkspace();
    CHECK(panel.projectPanel().dirty());
    CHECK(bool(toggle->getProperties()["unsavedDot"]));
    panel.projectPanel().setExporting(true, 42);
    panel.pollWorkspace();
    CHECK(bool(toggle->getProperties()["unsavedDot"]) == true);
    CHECK(toggle->getProperties()["exportProgress"].toString() == "42%");
    panel.keyPressed(juce::KeyPress('I'));
    CHECK(panel.isSidePanelOpen());
    CHECK_FALSE(bool(toggle->getProperties()["unsavedDot"]));
    CHECK(toggle->getProperties()["exportProgress"].toString().isEmpty());
    panel.keyPressed(juce::KeyPress('I'));
    CHECK(panel.isSidePanelOpen() == false);
    CHECK(bool(toggle->getProperties()["unsavedDot"]));
    CHECK(toggle->getProperties()["exportProgress"].toString() == "42%");
    panel.projectPanel().setExporting(false, 0);
}

TEST_CASE("Resizing across every limit while playing keeps view, focus target, values and playback") {
    Window w;
    auto& panel = *w.panel;
    panel.selectTrack(0);
    auto& engine = panel.engine();
    engine.prepare(48000);
    auto step = engine.bass[0].pattern.get(0);
    step.enabled = true;
    step.note = 48;
    engine.bass[0].pattern.set(0, step);
    engine.play();
    panel.applyLayout(ui::layoutWindow(1260, 726, false));

    panel.keyPressed(juce::KeyPress('R'));
    auto* keys = findType<PlayView>(panel);
    REQUIRE(keys != nullptr);
    CHECK(keys->isVisible());
    auto* slider = find<juce::Slider>(*keys, "Metronome volume");
    REQUIRE(slider != nullptr);
    setValue(*slider, 77);
    const auto patternBefore = engine.bass[0].pattern.get(0);
    const auto cutoffBefore = engine.bass[0].synth.read()[acid::cutoff];
    const auto trackBefore = panel.trackIndex();
    const auto valueBefore = slider->getValue();
    CHECK(valueBefore == 77);
    CHECK(engine.playing());

    const std::array<std::pair<int, int>, 12> sequence{{
        {1260, 726}, {1155, 726}, {1154, 726}, {1154, 666}, {1154, 665},
        {1400, 640}, {880, 600}, {1024, 600}, {1400, 640}, {1260, 726},
        {1155, 665}, {880, 600}}};
    for (const auto& size : sequence) {
        CAPTURE(size.first);
        CAPTURE(size.second);
        panel.applyLayout(ui::layoutWindow(size.first, size.second, false));
        CHECK(keys->isVisible());
        CHECK(slider->isVisible());
        CHECK(slider->isEnabled());
        CHECK(panel.trackIndex() == trackBefore);
        CHECK(slider->getValue() == valueBefore);
        CHECK(engine.playing());
        CHECK(engine.bass[0].synth.read()[acid::cutoff] == cutoffBefore);
        CHECK(engine.bass[0].pattern.get(0) == patternBefore);
        CHECK(panel.currentLayout().windowWidth == size.first);
        CHECK(panel.currentLayout().windowHeight == size.second);
        CHECK(panel.currentLayout().scale >= ui::minimumScale - 1e-6f);
    }
    // Crossing back to narrow modes leaves the panel closed because it was closed.
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    CHECK_FALSE(panel.isSidePanelOpen());
    CHECK(keys->isVisible());
    engine.stop();
}

TEST_CASE("Short mode moves Help and License to the header and keeps them reachable") {
    Window w;
    auto& panel = *w.panel;
    for (const auto& size : std::array<std::pair<int, int>, 2>{{{1400, 640}, {880, 600}}}) {
        panel.applyLayout(ui::layoutWindow(size.first, size.second, false));
        auto* help = findVisible<juce::TextButton>(panel, "Help");
        auto* license = findVisible<juce::TextButton>(panel, "License");
        REQUIRE(help != nullptr);
        REQUIRE(license != nullptr);
        CHECK(help->getTooltip().contains("F1"));
        CHECK(help->isEnabled());
        CHECK(license->isEnabled());
        auto* footerHelp = textButton(panel.footerPanel(), "Help  F1");
        REQUIRE(footerHelp != nullptr);
        CHECK_FALSE(footerHelp->isVisible());
    }
    panel.applyLayout(ui::layoutWindow(1260, 726, false));
    CHECK(textButton(panel.footerPanel(), "Help  F1")->isVisible());
    CHECK_FALSE(findVisible<juce::TextButton>(panel, "Help") != nullptr);
}

TEST_CASE("A view resized while open matches the same view opened at that size") {
    const std::array<std::pair<int, int>, 4> sizes{{{1260, 726}, {1024, 700}, {1400, 640}, {880, 600}}};
    auto places = [](Panel& panel) {
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> result;
        for (auto* c : descendants(panel))
            if (isControl(c) && isShownAndEnabled(c, panel))
                result.push_back({c->getName() + "/" + c->getTitle(), panelRect(*c, panel)});
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            return std::make_tuple(a.first, a.second.getX(), a.second.getY())
                 < std::make_tuple(b.first, b.second.getX(), b.second.getY());
        });
        return result;
    };
    std::array<Window, 4> windows;
    for (int track : {0, 2})
        for (int view = -1; view < 8; ++view) {
            std::array<decltype(places(*windows[0].panel)), 4> opened;
            for (size_t i = 0; i < sizes.size(); ++i) {
                auto& panel = *windows[i].panel;
                closeAllViews(panel);
                panel.selectTrack(track);
                panel.applyLayout(ui::layoutWindow(sizes[i].first, sizes[i].second, false));
                openKeyView(panel, view);
                opened[i] = places(panel);
            }
            for (size_t from = 0; from < sizes.size(); ++from)
                for (size_t to = 0; to < sizes.size(); ++to) {
                    auto& panel = *windows[from].panel;
                    panel.applyLayout(ui::layoutWindow(sizes[to].first, sizes[to].second, false));
                    CAPTURE(track);
                    CAPTURE(view);
                    CAPTURE(sizes[from].first);
                    CAPTURE(sizes[to].first);
                    CHECK(places(panel) == opened[to]);
                }
        }
}

TEST_CASE("The synth pattern tools stay on the pattern heading's row") {
    Window w;
    auto& panel = *w.panel;
    panel.selectTrack(0);
    for (const auto& size : std::array<std::pair<int, int>, 4>{{{1260, 726}, {1024, 700}, {1400, 640}, {880, 600}}}) {
        CAPTURE(size.first);
        CAPTURE(size.second);
        panel.applyLayout(ui::layoutWindow(size.first, size.second, false));
        for (const auto* name : {"Undo", "Redo", "Clear", "Starter"}) {
            auto* tool = textButton(panel.trackControls(), name);
            REQUIRE(tool != nullptr);
            CHECK(panelRect(*tool, panel).getY() - panel.synthPattern().getY() == 11);
        }
    }
}

TEST_CASE("The side panel button has dark text on its lit background") {
    Window w;
    auto& panel = *w.panel;
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    panel.toggleSidePanel();
    auto* toggle = textButton(panel.headerPanel(), "Side panel");
    REQUIRE(toggle != nullptr);
    const auto image = toggle->createComponentSnapshot(toggle->getLocalBounds());
    int dark = 0;
    for (int y = 8; y < image.getHeight() - 8; ++y)
        for (int x = 8; x < image.getWidth() - 8; ++x)
            if (image.getPixelAt(x, y).getPerceivedBrightness() < 0.3f) ++dark;
    CHECK(dark > 20);
}
