#include "TestSupport.h"
#include "ui/Panel.h"
#include "ui/RollView.h"
#include "ui/Sampler.h"
#include "ui/SoundView.h"
#include "ui/ChipView.h"
#include "ui/PlayView.h"
#include "ui/LiveView.h"
#include "ui/TimelineView.h"
#include "ui/Performance.h"
#include "ui/SynthVoicePanel.h"
#include "ui/SynthPatternPanel.h"
#include "ui/DrumPanel.h"
#include "ui/TrackControls.h"
#include "ui/FooterPanel.h"
#include "ui/MixerPanel.h"
#include "ui/ProjectPanel.h"
#include "ui/PatternBankPanel.h"

using namespace fb;
using namespace fb::test;

namespace {
struct Window {
    TempDir folder{"panel"};
    std::unique_ptr<Device> device = std::make_unique<Device>(false);
    std::unique_ptr<Panel> panel;
    Window() {
        panel = std::make_unique<Panel>(*device, juce::File(folder.path.string()));
    }
};
void press(Panel& panel, int key) {
    panel.keyPressed(juce::KeyPress(key));
}
void escape(Panel& panel) {
    panel.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
}
template <class T>
void requireView(Window& w, bool visible) {
    auto* view = findType<T>(*w.panel);
    REQUIRE(view != nullptr);
    CHECK(view->isVisible() == visible);
}
}

TEST_CASE("Assembled window switches every track and overlay view") {
    Window w;
    for (int i = 0; i < 4; ++i) {
        press(*w.panel, '1' + i);
        CHECK(w.panel->trackIndex() == i);
        CHECK(w.panel->isKit() == (i >= 2));
        CHECK(w.panel->synthVoice().isVisible() == (i < 2));
        CHECK(w.panel->synthPattern().isVisible() == (i < 2));
        CHECK(w.panel->drumEditor().isVisible() == (i >= 2));
        CHECK(w.panel->trackControls().isVisible());
    }
    press(*w.panel, '1');
    press(*w.panel, 'r');
    requireView<PlayView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'B');
    requireView<Sampler>(w, true);
    requireView<PlayView>(w, false);
    escape(*w.panel);
    press(*w.panel, 'V');
    requireView<SoundView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'C');
    requireView<ChipView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'P');
    requireView<RollView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'L');
    requireView<LiveView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'T');
    requireView<TimelineView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'F');
    requireView<Performance>(w, true);
    escape(*w.panel);
    requireView<Performance>(w, false);
    press(*w.panel, '4');
    press(*w.panel, 'B');
    requireView<Sampler>(w, true);
    escape(*w.panel);
    press(*w.panel, 'C');
    requireView<ChipView>(w, true);
    escape(*w.panel);
    press(*w.panel, 'R');
    requireView<PlayView>(w, true);
    escape(*w.panel);
}

TEST_CASE("Assembled shortcuts reach the right part of the window") {
    Window w;
    auto& panel = *w.panel;
    auto* mute = textButton(panel.transportPanel(), "Mute");
    REQUIRE(mute != nullptr);
    const bool before = mute->getToggleState();
    press(panel, 'M');
    CHECK(mute->getToggleState() != before);
    CHECK((panel.engine().isMuted()) == mute->getToggleState());
    press(panel, '2');
    CHECK(panel.trackIndex() == 1);
    // F6 cycles focus groups without changing track or view.
    CHECK(panel.keyPressed(juce::KeyPress(juce::KeyPress::F6Key)));
    pump(4);
    CHECK(panel.keyPressed(juce::KeyPress(juce::KeyPress::F6Key)));
    pump(4);
    CHECK(panel.trackIndex() == 1);
}

TEST_CASE("Assembled new, edit, save and reopen keeps visible values") {
    TempDir folder("roundtrip");
    auto path = folder.path / "round.fbproj";
    auto device = std::make_unique<Device>(false);
    auto device2 = std::make_unique<Device>(false);
    std::unique_ptr<Panel> panel;
    std::unique_ptr<Panel> reopened;
    panel = std::make_unique<Panel>(*device, juce::File(folder.path.string()));
    panel->selectTrack(0);
    auto* length = find<juce::Slider>(*panel, "Track length");
    auto* cutoff = find<juce::Slider>(*panel, acid::ranges[acid::cutoff].name);
    auto* note = slider(panel->synthPattern(), "MIDI note");
    auto* on = find<juce::TextButton>(panel->synthPattern(), "column 1 on");
    REQUIRE(length != nullptr);
    REQUIRE(cutoff != nullptr);
    REQUIRE(note != nullptr);
    REQUIRE(on != nullptr);
    const bool wasEnabled = panel->engine().bass[0].pattern.get(0).enabled;
    setValue(*length, 24);
    setValue(*cutoff, 555);
    setValue(*note, 48);
    click(*on);
    CHECK(panel->engine().tracks[0].steps() == 24);
    CHECK(panel->engine().bass[0].pattern.get(0).note == 48);
    CHECK(panel->engine().bass[0].pattern.get(0).enabled == !wasEnabled);
    panel->saveProject(juce::File(path.string()));
    REQUIRE(std::filesystem::exists(path));
    reopened = std::make_unique<Panel>(*device2, juce::File(folder.path.string()));
    reopened->openProject(juce::File(path.string()));
    CHECK(reopened->trackIndex() == 0);
    auto* length2 = find<juce::Slider>(*reopened, "Track length");
    auto* cutoff2 = find<juce::Slider>(*reopened, acid::ranges[acid::cutoff].name);
    auto* note2 = slider(reopened->synthPattern(), "MIDI note");
    REQUIRE(length2 != nullptr);
    REQUIRE(cutoff2 != nullptr);
    REQUIRE(note2 != nullptr);
    CHECK(length2->getValue() == 24);
    CHECK(cutoff2->getValue() == 555);
    CHECK(note2->getValue() == 48);
    CHECK(reopened->engine().bass[0].pattern.get(0).enabled == !wasEnabled);
    const auto title = juce::String("Acid A step 1, ") + (!wasEnabled ? "on" : "rest");
    CHECK(find<juce::TextButton>(reopened->synthPattern(), title) != nullptr);
}

TEST_CASE("Assembled undo refreshes the visible pattern controls") {
    Window w;
    auto& panel = *w.panel;
    panel.selectTrack(0);
    auto* note = slider(panel.synthPattern(), "MIDI note");
    auto* velocity = slider(panel.synthPattern(), "Velocity");
    REQUIRE(note != nullptr);
    REQUIRE(velocity != nullptr);
    const auto initial = note->getValue();
    setValue(*note, 52);
    setValue(*velocity, 77);
    CHECK(panel.engine().bass[0].pattern.get(panel.selectedStep()).note == 52);
    auto* undo = textButton(panel.trackControls(), "Undo");
    REQUIRE(undo != nullptr);
    CHECK(undo->isEnabled());
    click(*undo);
    CHECK((note->getValue() != 52 || velocity->getValue() != 77));
    const auto afterUndo = note->getValue();
    click(*textButton(panel.trackControls(), "Redo"));
    CHECK(note->getValue() == 52);
    CHECK(velocity->getValue() == 77);
    click(*textButton(panel.trackControls(), "Undo"));
    click(*textButton(panel.trackControls(), "Undo"));
    CHECK(note->getValue() == initial);
}

TEST_CASE("Assembled window closes and destroys in every view state") {
    const std::array<int, 8> keys{'R', 'B', 'V', 'C', 'P', 'L', 'T', 'F'};
    for (int track = 0; track < 4; ++track) {
        for (int key : keys) {
            Window w;
            press(*w.panel, '1' + track);
            press(*w.panel, key);
            // Destroy the whole window while the view is open and its callbacks exist.
            w.panel.reset();
            pump(4);
        }
    }
    Window w;
    Window last;
    press(*last.panel, '1');
    press(*last.panel, 'R');
    CHECK(last.panel->keyPressed(juce::KeyPress(juce::KeyPress::F1Key)));
    last.panel.reset();
    dispatchPending();
    CHECK(true);
}
