#include "TestSupport.h"
#include "ui/HeaderPanel.h"
#include "ui/TransportPanel.h"
#include "ui/ProjectPanel.h"
#include "ui/PatternBankPanel.h"
#include "ui/MixerPanel.h"
#include "ui/FooterPanel.h"
#include "project/Project.h"
#include <atomic>

using namespace fb;
using namespace fb::test;

namespace {
struct Recording {
    int calls = 0, value = 0;
    void hit() { ++calls; }
    void hit(int v) { ++calls; value = v; }
};
}

TEST_CASE("HeaderPanel lays out and edits header controls") {
    auto engine = std::make_unique<Engine>();
    Recording select, live, audio;
    HeaderPanel header(*engine, [&](int i) { select.hit(i); }, [&] { live.hit(); }, [&] { audio.hit(); });
    CHECK(layoutProblems(header, 952, 66).empty());
    click(*textButton(header, "Acid B"));
    CHECK(select.calls == 1);
    CHECK(select.value == 1);
    click(*textButton(header, "Live"));
    CHECK(live.calls == 1);
    click(*textButton(header, "Audio"));
    CHECK(audio.calls == 1);
    auto* mute = button(header, "Mute Acid A");
    REQUIRE(mute != nullptr);
    click(*mute);
    CHECK(engine->tracks[0].muted.load() == 1);
    header.setTrack(2);
    header.setLiveActive(true);
    CHECK(textButton(header, "Acid A")->getToggleState() == false);
    CHECK(textButton(header, "Drum 08")->getToggleState() == true);
    CHECK(textButton(header, "Back") != nullptr);
    header.setStatus("48 kHz");
    CHECK(textButton(header, "Audio")->getTooltip().startsWith("48 kHz"));
    Project project;
    project.tracks[1].mute = true;
    header.syncMutes(project);
    CHECK(mute->getToggleState() == false);
    CHECK(button(header, "Mute Acid B")->getToggleState() == true);
}

TEST_CASE("TransportPanel edits the engine and honours external clock and meters") {
    auto engine = std::make_unique<Engine>();
    Recording play, stop, keys, monitor;
    TransportPanel transport(*engine, [&] { play.hit(); }, [&] { stop.hit(); }, [&] { keys.hit(); },
                             [&](bool on) { monitor.hit(on ? 1 : 0); });
    CHECK(layoutProblems(transport, 924, 86).empty());
    auto* tempo = slider(transport, "Tempo");
    auto* gain = slider(transport, "Master gain");
    REQUIRE(tempo != nullptr);
    REQUIRE(gain != nullptr);
    setValue(*tempo, 145);
    setValue(*gain, -24);
    CHECK(engine->bpm() == 145);
    CHECK(engine->gainDb() == -24);
    click(*textButton(transport, "Play"));
    click(*textButton(transport, "Stop"));
    click(*textButton(transport, "Keys   R"));
    CHECK(play.calls == 1);
    CHECK(stop.calls == 1);
    CHECK(keys.calls == 1);
    click(*textButton(transport, "440 Hz"));
    CHECK(textButton(transport, "440 Hz")->getToggleState() == true);
    CHECK(monitor.calls == 1);
    CHECK(monitor.value == 1);
    click(*textButton(transport, "Mute"));
    CHECK(engine->isMuted());
    click(*textButton(transport, "Mute"));
    CHECK(!engine->isMuted());
    transport.poll(false);
    CHECK(textButton(transport, "Play")->isEnabled() == false);
    transport.poll(true);
    CHECK(textButton(transport, "Play")->isEnabled() == true);
    engine->midiIn.arm(true);
    transport.poll(true);
    CHECK(textButton(transport, "Play")->isEnabled() == false);
    CHECK(tempo->isEnabled() == false);
    engine->midiIn.arm(false);
    transport.poll(true);
    transport.setMonitor(true);
    CHECK(monitor.calls == 2);
    transport.setMonitorEnabled(false);
    CHECK(textButton(transport, "440 Hz")->isEnabled() == false);

    auto step = engine->bass[0].pattern.get(0);
    step.enabled = true;
    step.note = 48;
    engine->bass[0].pattern.set(0, step);
    engine->prepare(48000);
    engine->play();
    float out[512]{};
    float* outputs[] = {out};
    for (int block = 0; block < 24; ++block) engine->render(outputs, 1, 512);
    transport.poll(true);
    CHECK(transport.meterValue() > 0.f);
    for (int i = 0; i < 200; ++i) transport.poll(true);
    CHECK(transport.meterValue() == 0.f);
}

TEST_CASE("ProjectPanel edits options and calls actions once") {
    Recording actions[5];
    ProjectPanel project({[&] { actions[0].hit(); }, [&] { actions[1].hit(); },
                          [&] { actions[2].hit(); }, [&] { actions[3].hit(); },
                          [&] { actions[4].hit(); }});
    CHECK(layoutProblems(project, 288, 134).empty());
    click(*textButton(project, "New"));
    click(*textButton(project, "Open"));
    click(*textButton(project, "Save"));
    click(*textButton(project, "Save as"));
    click(*textButton(project, "Export WAV"));
    for (auto& action : actions) CHECK(action.calls == 1);
    auto* depth = combo(project, "Export resolution");
    auto* rate = combo(project, "Export sample rate");
    auto* bars = combo(project, "Duration in 4/4 bars");
    REQUIRE(depth != nullptr);
    REQUIRE(rate != nullptr);
    REQUIRE(bars != nullptr);
    CHECK(project.exportOptions().rate == 48000);
    CHECK(project.exportOptions().bits == 24);
    CHECK(project.exportOptions().bars == 4);
    CHECK(project.exportOptions().dither == false);
    select(*depth, 17);
    select(*rate, 96000);
    select(*bars, 8);
    click(*textButton(project, "Tail"));
    CHECK(project.exportOptions().rate == 96000);
    CHECK(project.exportOptions().bits == 16);
    CHECK(project.exportOptions().dither == true);
    CHECK(project.exportOptions().tail == true);
    CHECK(project.exportOptions().bars == 8);
    project.setExporting(true, 42);
    CHECK(textButton(project, "Cancel 42%") != nullptr);
    CHECK(textButton(project, "New")->isEnabled() == false);
    CHECK(textButton(project, "Open")->isEnabled() == false);
    project.setExporting(false, 0);
    CHECK(textButton(project, "Export WAV") != nullptr);
    CHECK(textButton(project, "New")->isEnabled() == true);
    int patternBars = 4;
    project.updateSongBars(true, "64 bars", patternBars);
    CHECK(bars->getText() == "Song 64 bars");
    CHECK(bars->isEnabled() == false);
    project.updateSongBars(false, "", patternBars);
    CHECK(bars->getSelectedId() == 8);
    CHECK(bars->isEnabled() == true);
    project.setProject("demo.fbproj", true, "Saved");
    project.setProject("demo.fbproj", false, "Saved");
}

TEST_CASE("PatternBankPanel handles presets, slots, pages and clipboard actions") {
    auto engine = std::make_unique<Engine>();
    Recording bank, page, turn, copy, paste, twice, presetHit;
    PatternBankPanel::Actions actions;
    actions.onBank = [&](int i) { bank.hit(i); };
    actions.onPage = [&](int i) { page.hit(i); };
    actions.onTurnPage = [&](int d) { turn.hit(d); };
    actions.onCopy = [&] { copy.hit(); };
    actions.onPaste = [&] { paste.hit(); };
    actions.onDouble = [&] { twice.hit(); };
    actions.onPreset = [&] { presetHit.hit(); };
    PatternBankPanel panel(*engine, actions);
    CHECK(layoutProblems(panel, 288, 182).empty());
    panel.setTrack(0);
    panel.syncWorkspace(false, {"Bright wire", "Deep pulse"}, false, 0, 0);
    auto* patches = combo(panel, "Apply a factory sound to this instrument");
    REQUIRE(patches != nullptr);
    CHECK(patches->getNumItems() == 2);
    select(*patches, 2);
    CHECK(presetHit.calls == 1);
    CHECK(engine->bass[0].synth.read() != acid::Patch{});
    auto* b1 = textButton(panel, "Edit pattern B");
    REQUIRE(b1 != nullptr);
    click(*b1);
    CHECK(bank.calls == 1);
    CHECK(bank.value == 1);
    auto* steps = textButton(panel, "Steps 17 to 32");
    REQUIRE(steps != nullptr);
    click(*steps);
    CHECK(page.calls == 1);
    CHECK(page.value == 1);
    click(*textButton(panel, "Previous pattern page"));
    click(*textButton(panel, "Next pattern page"));
    CHECK(turn.calls == 2);
    CHECK(turn.value == 1);
    click(*textButton(panel, "Copy"));
    click(*textButton(panel, "Paste"));
    click(*textButton(panel, "Double"));
    CHECK(copy.calls == 1);
    CHECK(paste.calls == 1);
    CHECK(twice.calls == 1);
    auto& t = engine->tracks[0];
    t.setLength(32);
    panel.syncPages(0, t.steps());
    CHECK(textButton(panel, "Double")->isEnabled() == true);
    t.setLength(33);
    panel.syncPages(0, t.steps());
    CHECK(textButton(panel, "Double")->isEnabled() == false);
    t.setLength(16);
    panel.setPasteEnabled(true);
    CHECK(textButton(panel, "Paste")->isEnabled() == true);
    panel.syncWorkspace(true, {}, true, 0, 0);
    CHECK(combo(panel, "Apply a factory sound to this instrument")->getNumItems() == 4);
    panel.poll();
}

TEST_CASE("MixerPanel keeps each strip on its own track and switches views") {
    auto engine = std::make_unique<Engine>();
    Recording mute;
    MixerPanel mixer(*engine, [&](int i, bool m) { mute.calls += 1; mute.value = i * 2 + int(m); });
    CHECK(layoutProblems(mixer, 288, 358).empty());
    auto* gainB = find<juce::Slider>(mixer, "Acid B gain");
    auto* panD = find<juce::Slider>(mixer, "Drum 09 pan");
    auto* delayA = find<juce::Slider>(mixer, "Acid A delay send");
    auto* reverbD = find<juce::Slider>(mixer, "Drum 09 reverb send");
    REQUIRE(gainB != nullptr);
    REQUIRE(panD != nullptr);
    REQUIRE(delayA != nullptr);
    REQUIRE(reverbD != nullptr);
    setValue(*gainB, -12);
    setValue(*panD, -45);
    setValue(*delayA, 37);
    setValue(*reverbD, 64);
    CHECK(engine->tracks[1].gain.load() == -12);
    CHECK(engine->tracks[0].gain.load() == 0);
    CHECK(engine->tracks[3].pan.load() == -45);
    CHECK(engine->tracks[0].delaySend.load() == 37);
    CHECK(engine->tracks[3].reverbSend.load() == 64);
    CHECK(engine->tracks[1].delaySend.load() == 0);
    auto* muteC = find<juce::TextButton>(mixer, "Mute Drum 08");
    REQUIRE(muteC != nullptr);
    click(*muteC);
    CHECK(engine->tracks[2].muted.load() == 1);
    CHECK(mute.calls == 1);
    CHECK(mute.value == 5);
    auto* view = textButton(mixer, "Mixer view");
    REQUIRE(view != nullptr);
    CHECK(delayA->isVisible() == false);
    click(*view);
    CHECK(delayA->isVisible() == true);
    CHECK(reverbD->isVisible() == true);
    CHECK(gainB->isVisible() == false);
    CHECK(panD->isVisible() == false);
    CHECK(textButton(mixer, "Mixer view")->getButtonText() == "Sends");

    Project project;
    project.tracks[0].gain = -30;
    project.tracks[1].pan = 25;
    project.tracks[2].delaySend = 50;
    project.tracks[3].reverbSend = 75;
    project.tracks[3].solo = true;
    mixer.sync(project);
    CHECK(find<juce::Slider>(mixer, "Acid A gain")->getValue() == -30);
    CHECK(find<juce::Slider>(mixer, "Acid B pan")->getValue() == 25);
    CHECK(find<juce::Slider>(mixer, "Drum 08 delay send")->getValue() == 50);
    CHECK(find<juce::Slider>(mixer, "Drum 09 reverb send")->getValue() == 75);
    CHECK(find<juce::TextButton>(mixer, "Solo Drum 09. Mute takes priority.")->getToggleState() == true);
    engine->tracks[0].gain.store(5);
    engine->tracks[0].pan.store(-12);
    engine->tracks[0].delaySend.store(9);
    engine->tracks[0].reverbSend.store(11);
    mixer.syncFromEngine();
    CHECK(find<juce::Slider>(mixer, "Acid A gain")->getValue() == 5);
    CHECK(engine->tracks[0].gain.load() == 5);
    CHECK(engine->tracks[0].pan.load() == -12);
    CHECK(engine->tracks[0].delaySend.load() == 9);
    CHECK(engine->tracks[0].reverbSend.load() == 11);

    engine->prepare(48000);
    auto step = engine->bass[0].pattern.get(0);
    step.enabled = true;
    step.note = 48;
    engine->bass[0].pattern.set(0, step);
    engine->play();
    float out[64]{};
    float* outputs[] = {out};
    engine->render(outputs, 1, 64);
    mixer.poll();
    CHECK(mixer.peakValue(0) > 0.f);
    engine->stop();
    for (int i = 0; i < 300; ++i) mixer.poll();
    CHECK(mixer.peakValue(0) == 0.f);
}

TEST_CASE("FooterPanel edits selected steps and reflects view states") {
    auto engine = std::make_unique<Engine>();
    Step step;
    step.probability = 80;
    step.ratchets = 2;
    step.lockA = 40;
    step.lockB = 60;
    int edits = 0;
    bool kit = false;
    int drags = 0;
    Recording sound, song, effects, help;
    FooterPanel::Actions actions;
    actions.isKit = [&] { return kit; };
    actions.getStep = [&] { return step; };
    actions.editStep = [&](Step s) { step = s; ++edits; };
    actions.beginDrag = [&] { ++drags; };
    actions.endDrag = [&] { ++drags; };
    actions.onSound = [&] { sound.hit(); };
    actions.onSong = [&] { song.hit(); };
    actions.onEffects = [&] { effects.hit(); };
    actions.onHelp = [&] { help.hit(); };
    FooterPanel footer(actions);
    CHECK(layoutProblems(footer, 952, 78).empty());
    footer.syncTools();
    auto* probability = slider(footer, "Probability");
    auto* hits = slider(footer, "Hits per step");
    auto* first = slider(footer, "First lock");
    REQUIRE(probability != nullptr);
    REQUIRE(hits != nullptr);
    REQUIRE(first != nullptr);
    CHECK(probability->getValue() == 80);
    CHECK(hits->getValue() == 2);
    CHECK(first->getValue() == 40);
    setValue(*probability, 35);
    setValue(*hits, 3);
    setValue(*first, 75);
    CHECK(edits == 3);
    CHECK(step.probability == 35);
    CHECK(step.ratchets == 3);
    CHECK(step.lockA == 75);
    kit = true;
    step.lockC = 55;
    footer.syncTools();
    CHECK(find<juce::TextButton>(footer, "Lock selector") != nullptr);
    CHECK(edits == 3);
    click(*textButton(footer, "Sound"));
    click(*textButton(footer, "Song"));
    click(*textButton(footer, "FX + Swing"));
    click(*textButton(footer, "Help  F1"));
    CHECK(sound.calls == 1);
    CHECK(song.calls == 1);
    CHECK(effects.calls == 1);
    CHECK(help.calls == 1);
    footer.setSoundActive(true);
    CHECK(textButton(footer, "Back") != nullptr);
    footer.setEffectsActive(true);
    footer.setSongOpen(true);
    footer.setSongEnabled(true);
    footer.setStatus("ready", true);
    footer.setHint("hint");
    footer.setToolsVisible(false);
    CHECK(probability->isVisible() == false);
    footer.setToolsVisible(true);
    CHECK(probability->isVisible() == true);
}

TEST_CASE("PatternBankPanel keeps pattern pages and step pages apart") {
    auto engine = std::make_unique<Engine>();
    engine->prepare(48000);
    PatternBankPanel panel(*engine, {});
    panel.setTrack(0);
    panel.syncWorkspace(false, {}, false, 0, 2);
    CHECK(textButton(panel, "Steps 33 to 48")->getToggleState());
    CHECK_FALSE(textButton(panel, "Steps 1 to 16")->getToggleState());
    engine->play();
    float out[64]{};
    float* outputs[] = {out};
    engine->render(outputs, 1, 64);
    panel.syncPages(3, 64);
    panel.poll();
    const auto lit = [&](const char* name) {
        return textButton(panel, name)->findColour(juce::TextButton::buttonOnColourId) == ui::amber;
    };
    // Pattern A plays on pattern page 1 whatever steps are in view.
    CHECK(lit("Edit pattern A"));
    panel.setPatternPage(1, 0);
    panel.syncPages(0, 64);
    panel.poll();
    CHECK_FALSE(textButton(panel, "Edit pattern " + juce::String(Pattern::label(4)))
                    ->findColour(juce::TextButton::buttonOnColourId) == ui::amber);
}

TEST_CASE("PatternBankPanel shows the song as soon as it really starts") {
    auto engine = std::make_unique<Engine>();
    engine->prepare(48000);
    auto song = engine->timeline.read();
    song.enabled = true;
    engine->timeline.apply(song);
    PatternBankPanel panel(*engine, {});
    panel.setTrack(0);
    panel.poll();
    CHECK(panel.statusText() == "Selected A");
    engine->play();
    panel.poll(); // the audio thread has not rendered a block yet
    CHECK(panel.statusText() == "Selected A");
    float out[64]{};
    float* outputs[] = {out};
    engine->render(outputs, 1, 64);
    REQUIRE(engine->timeline.position.load() >= 0);
    panel.poll();
    CHECK(panel.statusText() == "Live A");
    engine->stop();
    engine->render(outputs, 1, 64);
    panel.poll();
    CHECK(panel.statusText() == "Selected A");
}

TEST_CASE("ProjectPanel fits a long song length into its field") {
    const auto fontHeight = [](ProjectPanel& project) {
        auto* label = findType<juce::Label>(*combo(project, "Duration in 4/4 bars"));
        REQUIRE(label != nullptr);
        return label->getFont().getHeight();
    };
    ProjectPanel project({});
    project.setSize(288, 134);
    const float normal = fontHeight(project);
    int patternBars = 4;
    project.updateSongBars(true, "12345 steps", patternBars);
    CHECK(fontHeight(project) < normal);
    project.updateSongBars(false, "", patternBars);
    CHECK(fontHeight(project) == normal);
}
