#include "TestSupport.h"
#include "ui/SynthVoicePanel.h"
#include "ui/SynthPatternPanel.h"
#include "ui/DrumPanel.h"
#include "ui/TrackControls.h"

using namespace fb;
using namespace fb::test;

TEST_CASE("SynthVoicePanel shows engine values and edits the active synth") {
    auto engine = std::make_unique<Engine>();
    int roll = 0, poly = 0;
    SynthVoicePanel voice(*engine, [&] { ++roll; }, [&] { ++poly; });
    CHECK(layoutProblems(voice, 924, 186).empty());
    voice.setTrack(0, false);
    engine->bass[0].synth.set(acid::cutoff, 777);
    engine->bass[0].synth.set(acid::square, 1);
    engine->bass[0].synth.set(acid::width, 25);
    voice.sync();
    auto* cutoff = slider(voice, acid::ranges[acid::cutoff].name);
    REQUIRE(cutoff != nullptr);
    CHECK(cutoff->getValue() == 777);
    CHECK(textButton(voice, "Saw")->getToggleState() == false);
    CHECK(textButton(voice, "Square")->getToggleState() == true);
    CHECK(textButton(voice, "Pulse") != nullptr);
    setValue(*cutoff, 600);
    CHECK(engine->bass[0].synth.read()[acid::cutoff] == 600);
    click(*textButton(voice, "Saw"));
    CHECK(engine->bass[0].synth.read()[acid::square] == 0);
    click(*textButton(voice, "Piano roll   P"));
    click(*textButton(voice, "Mono"));
    CHECK(roll == 1);
    CHECK(poly == 1);
    engine->bass[0].toggle();
    voice.syncPoly();
    CHECK(textButton(voice, "Poly   /   4") != nullptr);
    engine->bass[0].toggle();
    engine->bass[0].synth.set(acid::cutoff, 888);
    voice.sync();
    CHECK(engine->bass[0].synth.read()[acid::cutoff] == 888);
    CHECK(cutoff->getValue() == 888);
    voice.setTrack(2, true);
    CHECK(voice.isVisible() == false);
    voice.setTrack(1, false);
    engine->bass[1].synth.set(acid::cutoff, 321);
    voice.sync();
    CHECK(cutoff->getValue() == 321);
    voice.setMonitor(true);
    CHECK(voice.isVisible());
}

TEST_CASE("SynthPatternPanel edits selected steps and the right page") {
    auto engine = std::make_unique<Engine>();
    PatternEditor editor(engine->bass[0]);
    int selectedCalls = 0, lastSelected = -1, editedCalls = 0;
    SynthPatternPanel pattern(*engine, [&]() -> PatternEditor& { return editor; },
                              [&](int i) { ++selectedCalls; lastSelected = i; },
                              [&] { ++editedCalls; });
    CHECK(layoutProblems(pattern, 924, 298).empty());
    pattern.setTrack(0, false);
    auto step0 = engine->bass[0].pattern.get(0);
    step0.enabled = false;
    step0.note = 40;
    step0.velocity = 90;
    step0.gate = 55;
    engine->bass[0].pattern.set(0, step0);
    auto step16 = engine->bass[0].pattern.get(16);
    step16.enabled = false;
    engine->bass[0].pattern.set(16, step16);
    engine->tracks[0].setLength(20);
    pattern.setSelected(0);
    auto* note = slider(pattern, "MIDI note");
    auto* velocity = slider(pattern, "Velocity");
    auto* gate = slider(pattern, "Gate");
    REQUIRE(note != nullptr);
    REQUIRE(velocity != nullptr);
    REQUIRE(gate != nullptr);
    CHECK(note->getValue() == 40);
    CHECK(velocity->getValue() == 90);
    CHECK(gate->getValue() == 55);
    setValue(*note, 52);
    CHECK(editedCalls == 1);
    CHECK(engine->bass[0].pattern.get(0).note == 52);
    setValue(*velocity, 70);
    setValue(*gate, 80);
    CHECK(editedCalls == 3);
    CHECK(engine->bass[0].pattern.get(0).velocity == 70);
    CHECK(engine->bass[0].pattern.get(0).gate == 80);
    // Syncing from the engine must not send a value back as a new edit.
    engine->bass[0].pattern.set(0, step0);
    setValue(*note, 40);
    editedCalls = 0;
    pattern.setSelected(0);
    CHECK(editedCalls == 0);
    CHECK(engine->bass[0].pattern.get(0) == step0);

    // Select step 17 (page 2, column 1) and toggle it on via its column button.
    pattern.setSelected(16);
    auto* col0On = find<juce::TextButton>(pattern, "column 1 on");
    REQUIRE(col0On != nullptr);
    click(*col0On);
    CHECK(engine->bass[0].pattern.get(16).enabled == true);
    CHECK(engine->bass[0].pattern.get(0).enabled == false);
    CHECK(selectedCalls >= 1);
    CHECK(lastSelected == 16);
    auto* pitch = find<juce::TextButton>(pattern, "column 2 pitch");
    REQUIRE(pitch != nullptr);
    click(*pitch);
    CHECK(lastSelected == 17);
    // Dimmed steps beyond the track length are marked by alpha 0.4.
    pattern.setSelected(0);
    CHECK(find<juce::TextButton>(pattern, "column 1 on")->getAlpha() == 1.f);
    pattern.setSelected(16);
    CHECK(bool(find<juce::TextButton>(pattern, "column 5 on")->getProperties()["outsideLoop"]));
    pattern.setTrack(2, true);
    CHECK(pattern.isVisible() == false);
}

TEST_CASE("DrumPanel exposes the active grid and reports changes") {
    auto engine = std::make_unique<Engine>();
    int changes = 0;
    DrumPanel drums(*engine, [&] { ++changes; });
    CHECK(layoutProblems(drums, 924, 492).empty());
    drums.setTrack(2);
    CHECK(drums.isVisible());
    CHECK(drums.grid(0).isVisible());
    CHECK(drums.grid(1).isVisible() == false);
    drums.setTrack(3);
    CHECK(drums.grid(1).isVisible());
    CHECK(drums.grid(0).isVisible() == false);
    drums.activeGrid().selectRow(3);
    CHECK(drums.activeGrid().selectedRow() == 3);
    auto* cell = drums.activeGrid().getChildComponent(0);
    (void)cell;
    auto& machine = engine->kits[1];
    auto step = machine.lanes[3].pattern.get(drums.activeGrid().selectedStep());
    step.enabled = !step.enabled;
    drums.activeGrid().editor().edit(drums.activeGrid().selectedStep(), step);
    drums.activeGrid().refresh();
    CHECK(changes > 0);
    drums.reset();
    CHECK(drums.grid(0).selectedRow() == 0);
}

TEST_CASE("TrackControls owns length, history and chip controls") {
    auto engine = std::make_unique<Engine>();
    PatternEditor editor(engine->bass[0]);
    int lengthChanged = 0, editorChanged = 0, samples = 0, chips = 0;
    TrackControls::Actions actions;
    actions.activeEditor = [&]() -> PatternEditor& { return editor; };
    actions.onLengthChanged = [&] { ++lengthChanged; };
    actions.onEditorChanged = [&] { ++editorChanged; };
    actions.onSample = [&] { ++samples; };
    actions.onChip = [&] { ++chips; };
    TrackControls controls(*engine, actions);
    CHECK(layoutProblems(controls, 920, 235).empty());
    controls.setTrack(0, false);
    CHECK(textButton(controls, "Sampler   B")->isVisible() == false);
    CHECK(textButton(controls, "Chip")->isVisible() == true);
    auto* length = slider(controls, "Track length");
    REQUIRE(length != nullptr);
    CHECK(length->getMinimum() == 1);
    CHECK(length->getMaximum() == Pattern::capacity);
    setValue(*length, 64);
    CHECK(engine->tracks[0].steps() == 64);
    CHECK(lengthChanged == 1);
    setValue(*length, 24);
    CHECK(engine->tracks[0].steps() == 24);
    CHECK(lengthChanged == 2);
    auto step = engine->bass[0].pattern.get(0);
    step.note = 50;
    editor.edit(0, step);
    controls.updateHistory();
    CHECK(textButton(controls, "Undo")->isEnabled());
    CHECK(textButton(controls, "Redo")->isEnabled() == false);
    click(*textButton(controls, "Undo"));
    controls.updateHistory();
    CHECK(editorChanged == 1);
    CHECK(engine->bass[0].pattern.get(0).note == 36);
    CHECK(textButton(controls, "Redo")->isEnabled());
    click(*textButton(controls, "Redo"));
    CHECK(engine->bass[0].pattern.get(0).note == 50);
    click(*textButton(controls, "Clear"));
    CHECK(engine->bass[0].pattern.get(0).enabled == false);
    click(*textButton(controls, "Starter"));
    CHECK(editorChanged >= 4);
    click(*textButton(controls, "Chip"));
    CHECK(chips == 1);
    controls.setTrack(3, true);
    CHECK(textButton(controls, "Sampler   B")->isVisible() == true);
    click(*textButton(controls, "Sampler   B"));
    CHECK(samples == 1);
    controls.setChipActive(true);
    CHECK(textButton(controls, "Chip")->getToggleState());
    juce::Component host;
    host.setSize(1260, 726);
    controls.floatChipAbove(host, 612, 168);
    CHECK(textButton(host, "Chip") != nullptr);
    controls.dockChip();
    CHECK(textButton(controls, "Chip") != nullptr);
    controls.setLengthValue(17);
    CHECK(length->getValue() == 17);
}
