#include "SynthPatternPanel.h"

namespace fb {
using namespace juce;

SynthPatternPanel::SynthPatternPanel(Engine& e, std::function<PatternEditor&()> activeEditor,
                                     std::function<void(int)> onSelectStep,
                                     std::function<void()> onEdited)
    : engine(e), editor(std::move(activeEditor)), selectStep(std::move(onSelectStep)),
      edited(std::move(onEdited)) {
    setComponentID("SynthPattern");
    setTitle("Synth pattern");
    for (int i = 0; i < Clock::steps; ++i) {
        auto& c = columns[size_t(i)];
        ui::addButton(style, *this, c.pitch, {}, ui::mint);
        ui::addButton(style, *this, c.on, {}, ui::mint);
        ui::addButton(style, *this, c.accent, {}, ui::amber);
        ui::addButton(style, *this, c.slide, {}, ui::lilac);
        c.pitch.setChoice();
        c.pitch.readValue = [&c] { return c.pitch.getButtonText() + (c.pitch.getToggleState() ? ", selected" : ""); };
        for (auto* toggle : {&c.on, &c.accent, &c.slide}) {
            toggle->setToggleable(true);
            toggle->getProperties().set("textMarksState", true);
        }
        const auto id = "Page column " + String(i + 1);
        c.pitch.setComponentID("column " + String(i + 1) + " pitch");
        c.on.setComponentID("column " + String(i + 1) + " on");
        c.accent.setComponentID("column " + String(i + 1) + " accent");
        c.slide.setComponentID("column " + String(i + 1) + " slide");
        c.pitch.setTooltip(id + " - select to edit pitch, velocity and gate.");
        c.on.setTooltip(id + " - play or rest (G).");
        c.accent.setTooltip(id + " - accent (A).");
        c.slide.setTooltip(id + " - hold into the next step (S).");
        for (auto* b : {&c.pitch, &c.on, &c.accent, &c.slide}) {
            b->setTitle(b->getTooltip());
            b->onClick = [this, i, b] {
                if (kitMode) return;
                auto& col = columns[size_t(i)];
                const int index = (selected / Clock::steps) * Clock::steps + i;
                auto step = engine.bass[size_t(currentTrack)].pattern.get(index);
                if (b == &col.on) step.enabled = !step.enabled;
                if (b == &col.accent) step.accent = !step.accent;
                if (b == &col.slide) step.slide = !step.slide;
                if (b != &col.pitch) {
                    editor().edit(index, step);
                }
                if (selectStep) selectStep(index);
                if (b->hasKeyboardFocus(false)) ui::focus(*b);
            };
        }
    }
    ui::addSlider(style, *this, note, {}, "MIDI note", Pattern::minNote, Pattern::maxNote, 36, "");
    ui::addSlider(style, *this, velocity, {}, "Velocity", 1, 127, 100, "");
    ui::addSlider(style, *this, gate, {}, "Gate", 1, 100, 60, "%");
    for (auto* s : {&note, &velocity, &gate}) {
        s->onDragStart = [this] { editor().beginDrag(); };
        s->onDragEnd = [this] { editor().endDrag(); };
        s->onValueChange = [this, s] {
            if (kitMode) return;
            auto step = engine.bass[size_t(currentTrack)].pattern.get(selected);
            const auto value = roundToInt(s->getValue());
            if (s == &note) step.note = value;
            if (s == &velocity) step.velocity = value;
            if (s == &gate) step.gate = value;
            editor().edit(selected, step);
            if (edited) edited();
            columns[size_t(selected % Clock::steps)].pitch.setButtonText(ui::noteName(step.note));
            repaint();
        };
    }
    setSelected(0);
}

void SynthPatternPanel::resized() {
    for (int i = 0; i < Clock::steps; ++i) {
        const int x = ui::columnX(i) - 18;
        auto& c = columns[size_t(i)];
        c.pitch.setBounds(x, 70, 46, 38);
        c.on.setBounds(x, 111, 46, 24);
        c.accent.setBounds(x, 138, 46, 24);
        c.slide.setBounds(x, 165, 46, 24);
    }
    note.setBounds(142, 241, 236, 36);
    velocity.setBounds(402, 241, 232, 36);
    gate.setBounds(658, 241, 240, 36);
}

void SynthPatternPanel::paint(Graphics& g) {
    ui::box(g, {2, 2, 920, 294}, ui::surface, ui::rim);
    const auto& bass = engine.bass[size_t(currentTrack)];
    ui::label(g, bass.voices() > 1 ? "VOICE 1" : "PATTERN", 22, 12, 95, 30, 17, ui::bright);
    constexpr const char* divisions[]{"1/16", "1/8", "1/16T", "1/32"};
    const auto& current = engine.tracks[size_t(currentTrack)];
    ui::label(g, String(current.steps()) + " steps   /   "
              + divisions[std::clamp(current.resolution.load(), 0, 3)],
              124, 12, 210, 30, 15, ui::dim);
    const bool running = engine.playing();
    const int step = !running ? 0
        : current.sounding.load() == current.selected() ? current.position.load() : -1;
    ui::label(g, running ? "Playing" : "Stopped", 682, 12, 115, 30, 15,
              running ? ui::mint : ui::dim, Justification::centredRight);
    ui::label(g, step < 0 ? String("--") : String(step + 1).paddedLeft('0', 2),
              802, 8, 50, 38, 25, ui::amber, Justification::centredRight);
    ui::label(g, "/ " + String(current.steps()), 859, 12, 50, 30, 18, ui::dim);
    ui::label(g, "Note", 22, 70, 70, 38, 15, ui::dim);
    ui::label(g, "On", 22, 111, 70, 24, 15, ui::mint);
    ui::label(g, "Accent", 22, 138, 70, 24, 15, ui::amber);
    ui::label(g, "Slide", 22, 165, 70, 24, 15, ui::lilac);
    const int page = selected / Clock::steps;
    for (int i = 0; i < Clock::steps; ++i) {
        const int x = ui::columnX(i) - 18;
        const int index = page * Clock::steps + i;
        if (bass.pattern.get(index).customized()) {
            g.setColour(ui::lilac);
            g.fillRoundedRectangle(float(x + 11), 67, 24, 3, 1);
        }
        if (running && index == step)
            ui::box(g, {float(x + 2), 44, 42, 23}, ui::amber, ui::amber, 4);
        ui::label(g, String(index + 1).paddedLeft('0', 2), x, 44, 46, 23, 15,
                  running && index == step ? ui::ink : i % 4 == 0 ? ui::bright : ui::dim,
                  Justification::centred);
    }
    g.setColour(ui::rim);
    g.drawHorizontalLine(203, 22, 902);
    ui::label(g, "STEP  " + String(selected + 1).paddedLeft('0', 2), 24, 217, 100, 24, 15, ui::dim);
    ui::label(g, ui::noteName(roundToInt(note.getValue())), 24, 242, 110, 32, 26, ui::mint);
    ui::label(g, "MIDI note", 148, 217, 200, 24, 15, ui::dim);
    ui::label(g, "Velocity", 408, 217, 200, 24, 15, ui::dim);
    ui::label(g, "Gate", 664, 217, 200, 24, 15, ui::dim);
}

void SynthPatternPanel::setTrack(int track, bool kit) {
    currentTrack = track;
    kitMode = kit;
    setVisible(!kit);
    if (!kit) setSelected(selected);
}

void SynthPatternPanel::setSelected(int index) {
    selected = std::clamp(index, 0, Pattern::capacity - 1);
    const auto step = engine.bass[size_t(currentTrack)].pattern.get(selected);
    for (auto* slider : {&note, &velocity, &gate})
        slider->setTitle(ui::trackName(currentTrack) + " " + slider->getName());
    note.setValue(step.note, dontSendNotification);
    velocity.setValue(step.velocity, dontSendNotification);
    gate.setValue(step.gate, dontSendNotification);
    const int page = selected / Clock::steps;
    const int steps = engine.tracks[size_t(currentTrack)].steps();
    for (int j = 0; j < Clock::steps; ++j) {
        auto& c = columns[size_t(j)];
        const int indexInPage = page * Clock::steps + j;
        const auto data = engine.bass[size_t(currentTrack)].pattern.get(indexInPage);
        for (auto* b : {&c.pitch, &c.on, &c.accent, &c.slide})
            b->getProperties().set("outsideLoop", indexInPage >= steps);
        const auto prefix = ui::trackName(currentTrack) + " step " + String(indexInPage + 1);
        c.pitch.setTitle(prefix + " note");
        c.on.setTitle(prefix + " on");
        c.accent.setTitle(prefix + " accent");
        c.slide.setTitle(prefix + " slide");
        for (auto* b : {&c.pitch, &c.on, &c.accent, &c.slide})
            b->setWantsKeyboardFocus(indexInPage == selected);
        c.on.setButtonText(data.enabled ? "On" : "");
        c.accent.setButtonText(data.accent ? "A" : "");
        c.slide.setButtonText(data.slide ? "S" : "");
        c.pitch.setButtonText(ui::noteName(data.note));
        c.pitch.setToggleState(indexInPage == selected, dontSendNotification);
        c.on.setToggleState(data.enabled, dontSendNotification);
        c.accent.setToggleState(data.accent, dontSendNotification);
        c.slide.setToggleState(data.slide, dontSendNotification);
    }
    // Only the selected column is a Tab stop, so focus moves along its row.
    if (const int row = focusedRow(); row >= 0) {
        auto& c = columns[size_t(selected % Clock::steps)];
        const std::array<ui::Button*, 4> buttons{&c.pitch, &c.on, &c.accent, &c.slide};
        if (!buttons[size_t(row)]->hasKeyboardFocus(false)) ui::focus(*buttons[size_t(row)]);
    }
    repaint();
}

void SynthPatternPanel::poll() {
    if (kitMode || !isVisible()) return;
    const auto& current = engine.tracks[size_t(currentTrack)];
    const bool running = engine.playing();
    const int step = running ? (current.sounding.load() == current.selected() ? current.position.load() : -1) : -1;
    const int steps = current.steps(), division = current.resolution.load();
    if (int(running) == lastPlaying && step == lastStep && steps == lastLength
        && division == lastDivision) return;
    lastPlaying = int(running);
    lastStep = step;
    lastLength = steps;
    lastDivision = division;
    repaint(98, 4, 818, 66);
}

int SynthPatternPanel::focusedRow() const {
    const auto* focused = Component::getCurrentlyFocusedComponent();
    for (const auto& c : columns) {
        const std::array<const ui::Button*, 4> row{&c.pitch, &c.on, &c.accent, &c.slide};
        const auto which = std::find(row.begin(), row.end(), focused);
        if (which != row.end()) return int(which - row.begin());
    }
    return -1;
}

bool SynthPatternPanel::keyPressed(const KeyPress& key) {
    const bool left = key == KeyPress::leftKey, right = key == KeyPress::rightKey;
    if ((!left && !right) || focusedRow() < 0) return false;
    selectStep((selected + (left ? Pattern::capacity - 1 : 1)) % Pattern::capacity);
    return true;
}
}
