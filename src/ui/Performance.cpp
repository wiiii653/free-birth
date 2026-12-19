#include "Panel.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, ink{0xff090c0e},
             bright{0xfff0f3f5}, dim{0xffa9b1bd}, surface{0xff202328}, rim{0xff373b42};
int column(int i) { return 18 + i * 55 + i / 4 * 3; }
struct LockInfo {
    const char* name;
    const char* title;
    const char* range;
};
const std::array<LockInfo, 5> synthLocks{{
    {"Cut lock", "Cutoff lock, percent", "Cutoff from 40 Hz to 10 kHz. Double-click for Off."},
    {"Res lock", "Resonance lock, percent", "Resonance from 0% to 100%. Double-click for Off."},
    {"Decay lock", "Decay lock, percent", "Decay from 20 ms to 1200 ms. Double-click for Off."},
    {"Env lock", "Env mod lock, percent", "Env mod from 0% to 100%. Double-click for Off."},
    {"Acc lock", "Accent lock, percent", "Accent from 0% to 100%, audible on accented steps. Double-click for Off."}
}};
const std::array<LockInfo, 3> drumLocks{{
    {"Pitch lock", "Pitch lock, percent", "Pitch from -12 to +12 semitones. Double-click for Off."},
    {"Decay lock", "Decay lock, percent", "Decay from 20% to 200%. Double-click for Off."},
    {"Level lock", "Level lock, percent", "Level from 0% to 100%. Double-click for Off."}
}};
int* lockField(Step& step, int index) {
    int* fields[]{&step.lockA, &step.lockB, &step.lockC, &step.lockD, &step.lockE};
    return fields[std::clamp(index, 0, 4)];
}
int lockValue(const Step& step, int index) {
    switch (index) {
        case 0: return step.lockA;
        case 1: return step.lockB;
        case 2: return step.lockC;
        case 3: return step.lockD;
        default: return step.lockE;
    }
}
const LockInfo& lockInfo(bool kit, int index) {
    return kit ? drumLocks[size_t(std::clamp(index, 0, 2))]
               : synthLocks[size_t(std::clamp(index, 0, 4))];
}
}

void Panel::setupStepTools() {
    addButton(soundButton, {712, 653, 75, 32}, mint);
    soundButton.setColour(TextButton::buttonColourId, Colour{0xff246457});
    soundButton.setTooltip("Voice layers, distortion, chorus and compression (V)");
    soundButton.onClick = [this] { showSound(!sound->isVisible()); };
    addButton(showSong, {789, 653, 65, 32}, mint);
    showSong.setColour(TextButton::buttonColourId, Colour{0xff246457});
    showSong.setTooltip("Song timeline, MIDI input and output, mixer undo and stems (T).");
    showSong.onClick = [this] { showTimeline(!timelineView->isVisible()); };
    addButton(showRack, {856, 653, 84, 32}, violet);
    showRack.setColour(TextButton::buttonColourId, Colour{0xff554b7d});
    showRack.setTooltip("Open the master effects, automation, swing and probability seed (F).");
    showRack.onClick = [this] { showEffects(!performance->isVisible()); };
    for (int k = 0; k < 2; ++k) {
        auto& button = lockButtons[k];
        addButton(button, {k == 0 ? 366 : 538, 652, 69, 32}, violet);
        button.setColour(TextButton::buttonColourId, Colour{0xff2a2e36});
        button.setName("Lock selector");
        button.onClick = [this, k] { showLockMenu(k); };
    }
    for (int i = 0; i < 4; ++i) {
        auto& control = tools[i];
        const char* names[]{"Probability", "Hits per step", "First lock", "Second lock"};
        addSlider(control, {91 + 172 * i, 652, 103, 32}, names[i],
                  i == 0 ? 0 : i == 1 ? 1 : -1, i == 1 ? 4 : 100, i == 0 ? 100 : i == 1 ? 1 : -1, "");
        control.setColour(Slider::thumbColourId, i < 2 ? mint : violet);
        control.textFromValueFunction = [i](double x) {
            if (x < 0) return String("Off");
            return String(roundToInt(x)) + (i == 1 ? "x" : "%");
        };
        control.valueFromTextFunction = [i](const String& s) {
            return i > 1 && s.trim().equalsIgnoreCase("off") ? -1.0 : s.getDoubleValue();
        };
        control.updateText();
        control.onDragStart = [this] { editor().beginDrag(); };
        control.onDragEnd = [this] { editor().endDrag(); };
        control.onValueChange = [this, i] {
            auto step = isKit() ? grid().selectedHit() : bass().pattern.get(selected);
            if (i < 2) {
                int* fields[]{&step.probability, &step.ratchets};
                *fields[i] = roundToInt(tools[i].getValue());
            } else {
                const auto& choices = isKit() ? drumLockChoice : synthLockChoice;
                *lockField(step, choices[i - 2]) = roundToInt(tools[i].getValue());
            }
            editor().edit(isKit() ? grid().selectedStep() : selected, step);
            updateHistory();
            repaint();
        };
    }
    performance = std::make_unique<Performance>(*this);
    addChildComponent(*performance);
    performance->setBounds(20, 160, 920, 488);
    timelineView = std::make_unique<TimelineView>(*this);
    addChildComponent(*timelineView);
    timelineView->setBounds(performance->getBounds());
    live = std::make_unique<LiveView>(*this);
    addChildComponent(*live);
    live->setBounds(performance->getBounds());
    sound = std::make_unique<SoundView>(*this);
    addChildComponent(*sound);
    sound->setBounds(performance->getBounds());
    addButton(chipButton, {612, 168, 63, 33}, violet);
    chipButton.setColour(TextButton::buttonColourId, Colour{0xff554b7d});
    chipButton.setTooltip("Per-track Crunch insert: stepped rate, levels, push, filter and tone (C)");
    chipButton.onClick = [this] { showChip(!chip->isVisible()); };
    chip = std::make_unique<ChipView>(*this);
    addChildComponent(*chip);
    chip->setBounds(performance->getBounds());
    playingView = std::make_unique<PlayView>(*this);
    addChildComponent(*playingView);
    playingView->setBounds(performance->getBounds());
    sampler = std::make_unique<Sampler>(*this);
    addChildComponent(*sampler);
    sampler->setBounds(performance->getBounds());
    roll = std::make_unique<RollView>(*this);
    addChildComponent(*roll);
    roll->setBounds(performance->getBounds());
    syncStepTools();
}

void Panel::syncStepTools() {
    if (!performance) return;
    const bool kit = isKit();
    const auto step = kit ? grid().selectedHit() : bass().pattern.get(selected);
    tools[0].setValue(step.probability, dontSendNotification);
    tools[1].setValue(step.ratchets, dontSendNotification);
    const auto& choices = kit ? drumLockChoice : synthLockChoice;
    bool hidden = false;
    const int count = kit ? 3 : 5;
    for (int i = 0; i < count; ++i)
        if (i != choices[0] && i != choices[1] && lockValue(step, i) >= 0) hidden = true;
    for (int k = 0; k < 2; ++k) {
        const int choice = choices[k];
        const auto& info = lockInfo(kit, choice);
        auto& slider = tools[2 + k];
        slider.setValue(lockValue(step, choice), dontSendNotification);
        slider.setTitle(info.title);
        slider.setTooltip(info.range);
        auto& button = lockButtons[k];
        button.setButtonText(info.name);
        button.setTitle(String(k == 0 ? "First lock: " : "Second lock: ") + info.name);
        button.setTooltip(String(k == 0 ? "First lock: " : "Second lock: ") + info.name
                          + ". Click to choose another lock. " + info.range
                          + (hidden ? " The dot means this step has a lock that neither slider shows." : ""));
        button.getProperties().set("hiddenLock", hidden);
        button.repaint();
    }
}

void Panel::showLockMenu(int selector) {
    if (!performance || selector < 0 || selector > 1) return;
    const bool kit = isKit();
    const auto step = kit ? grid().selectedHit() : bass().pattern.get(selected);
    const auto& choices = kit ? drumLockChoice : synthLockChoice;
    const int count = kit ? 3 : 5;
    PopupMenu menu;
    for (int i = 0; i < count; ++i) {
        const auto& info = lockInfo(kit, i);
        const int value = lockValue(step, i);
        menu.addItem(i + 1, String(info.name) + ": "
                     + (value < 0 ? String("Off") : String(value) + "%"),
                     true, choices[selector] == i);
    }
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&lockButtons[selector]),
                       [safe = SafePointer<Panel>(this), selector](int result) {
                           if (!safe || result <= 0) return;
                           safe->selectLock(selector, result - 1);
                       });
}

void Panel::selectLock(int selector, int choice) {
    if (selector < 0 || selector > 1) return;
    const bool kit = isKit();
    auto& choices = kit ? drumLockChoice : synthLockChoice;
    const int count = kit ? 3 : 5;
    if (choice < 0 || choice >= count || choices[selector] == choice) return;
    const int other = 1 - selector;
    if (choices[other] == choice) choices[other] = choices[selector];
    choices[selector] = choice;
    syncStepTools();
    repaint();
}

void Panel::coverEditor(bool covered) {
    group = -1;
    editor().endDrag();
    const bool chipOpen = chip && chip->isVisible();
    for (auto* child : getChildren()) {
        if (child == roll.get() || child == sampler.get() || child == playingView.get()
            || child == performance.get() || child == live.get() || child == timelineView.get()
            || child == sound.get())
            continue;
        if (chipOpen && (child == chip.get() || child == &chipButton)) continue;
        if (child->getY() >= 160 && child->getBottom() <= 648 && child->getX() < 941)
            child->setEnabled(!covered);
    }
    for (auto& s : tools) s.setVisible(!covered);
    for (auto& b : lockButtons) b.setVisible(!covered);
    if (!covered) updateHistory();
}

void Panel::showTimeline(bool visible) {
    if (!timelineView || visible == timelineView->isVisible()) return;
    if (visible) {
        showEffects(false);
        showChip(false);
    }
    coverEditor(visible);
    showSong.setButtonText(visible ? "Back" : "Song");
    timelineView->setVisible(visible);
    if (visible) timelineView->toFront(false);
    repaint();
}

void Panel::showEffects(bool visible) {
    showRoll(false);
    showSampler(false);
    showPlaying(false);
    showSound(false);
    showLive(false);
    showTimeline(false);
    if (!performance || visible == performance->isVisible()) return;
    if (visible) showChip(false);
    coverEditor(visible);
    showRack.setButtonText(visible ? "Back" : "FX + Swing");
    showRack.setToggleState(visible, dontSendNotification);
    performance->setVisible(visible);
    if (visible) performance->toFront(false);
    repaint();
}

Performance::Performance(Panel& parent) : panel(parent), effects(parent.device.engine.effects) {
    setOpaque(true);
    auto button = [&](TextButton& b, Rectangle<int> rect, Colour c) {
        panel.addButton(b, rect, c);
        addAndMakeVisible(b);
    };
    auto slider = [&](Slider& s, Rectangle<int> rect, String name, int min, int max, int value, String unit, bool rotary) {
        panel.addSlider(s, rect, name, min, max, value, unit, rotary);
        addAndMakeVisible(s);
    };
    slider(swing, {262, 10, 142, 35}, "Swing", 50, 75, 50, "%", false);
    slider(seed, {474, 10, 146, 35}, "Seed", 1, 99999, 338, "", false);
    swing.onValueChange = [this] { panel.device.engine.swing.store(roundToInt(swing.getValue())); };
    seed.onValueChange = [this] { panel.device.engine.seed.store(roundToInt(seed.getValue())); };
    addAndMakeVisible(division);
    division.setBounds(674, 12, 118, 31);
    division.addItemList({"1/16", "1/8", "Dotted 1/8", "1/4"}, 1);
    division.setTitle("Delay time");
    division.setTooltip("Ping-pong delay time relative to the straight beat.");
    division.onChange = [this] { effects.division.store(division.getSelectedId()); };
    button(bypass, {805, 10, 98, 35}, amber);
    bypass.setClickingTogglesState(true);
    bypass.setTooltip("Bypass master effects. Swing, probability and locks stay active.");
    bypass.onClick = [this] { effects.bypass.store(bypass.getToggleState()); };
    for (int i = 0; i < fx::count; ++i) {
        const auto& spec = fx::ranges[i];
        const int x = 20 + i * 111;
        slider(knobs[i], {x, 74, 102, 110}, spec.name, spec.low, spec.high, spec.initial,
               spec.low < 0 ? " dB" : "%", true);
        knobs[i].onValueChange = [this, i] {
            effects.values[i].store(roundToInt(knobs[i].getValue()));
            if (lane == i) sync();
        };
        button(lanes[i], {x, 186, 102, 32}, violet);
        lanes[i].setButtonText(spec.name);
        lanes[i].setTooltip("Edit the " + String(spec.name) + " automation lane.");
        lanes[i].onClick = [this, i] { choose(i); };
    }
    button(undo, {636, 242, 70, 30}, mint);
    button(redo, {709, 242, 70, 30}, mint);
    button(clear, {785, 242, 116, 30}, amber);
    undo.onClick = [this] { history(false); };
    redo.onClick = [this] { history(true); };
    clear.onClick = [this] {
        remember();
        for (auto& point : effects.lanes[lane]) point.store(fx::manual);
        sync();
    };
    for (int i = 0; i < Clock::steps; ++i) {
        const int x = column(i);
        auto& s = points[i];
        slider(s, {x, 306, 50, 152}, "Step " + String(i + 1), 0, 100, 0, "", false);
        s.setSliderStyle(Slider::LinearVertical);
        s.setTextBoxStyle(Slider::TextBoxBelow, false, 50, 24);
        s.setTooltip("Drag or enter a value to automate this step. Toggle its number to return to the knob.");
        s.onDragStart = [this] { dragging = true; grouped = false; };
        s.onDragEnd = [this] { dragging = grouped = false; };
        s.onValueChange = [this, i] { setPoint(i, roundToInt(points[i].getValue())); };
        auto& b = switches[i];
        button(b, {x, 278, 50, 28}, violet);
        b.setButtonText(String(i + 1).paddedLeft('0', 2));
        b.setTooltip("Toggle automation for this step.");
        b.onClick = [this, i] {
            setPoint(i, switches[i].getToggleState() ? fx::manual : effects.values[lane].load());
        };
    }
    reset();
}

void Performance::reset() {
    past.clear();
    future.clear();
    syncKnobs();
    choose(fx::delay);
}

void Performance::syncKnobs() {
    swing.setValue(panel.device.engine.swing.load(), dontSendNotification);
    seed.setValue(panel.device.engine.seed.load(), dontSendNotification);
    division.setSelectedId(effects.division.load(), dontSendNotification);
    bypass.setToggleState(effects.bypass.load(), dontSendNotification);
    for (int i = 0; i < fx::count; ++i)
        knobs[i].setValue(effects.values[i].load(), dontSendNotification);
    sync();
}

void Performance::choose(int i) {
    lane = i;
    dragging = grouped = false;
    for (int j = 0; j < fx::count; ++j)
        lanes[j].setToggleState(j == lane, dontSendNotification);
    const auto& spec = fx::ranges[lane];
    for (auto& point : points) {
        point.setRange(spec.low, spec.high, 1);
        point.setDoubleClickReturnValue(true, spec.initial);
    }
    sync();
}

void Performance::sync() {
    bool any = false;
    for (int i = 0; i < Clock::steps; ++i) {
        const int value = effects.lanes[lane][i].load();
        const bool active = value != fx::manual;
        any |= active;
        const auto name = String(fx::ranges[lane].name) + " step " + String(i + 1);
        switches[i].setTitle(name + (active ? ", automated" : ", manual"));
        points[i].setTitle(name + " value");
        switches[i].setToggleState(active, dontSendNotification);
        points[i].setValue(active ? value : effects.values[lane].load(), dontSendNotification);
        points[i].setColour(Slider::thumbColourId, active ? violet : dim);
        points[i].setColour(Slider::trackColourId, active ? violet.darker(0.3f) : rim);
    }
    clear.setEnabled(any);
    undo.setEnabled(!past.empty());
    redo.setEnabled(!future.empty());
    repaint();
}

void Performance::setPoint(int i, int value) {
    if (effects.lanes[lane][i].load() == value) return;
    if (!grouped) remember();
    grouped = dragging;
    effects.lanes[lane][i].store(value);
    sync();
}

Performance::Edit Performance::snapshot() const {
    return {lane, effects.read().lanes[lane]};
}

void Performance::remember() {
    if (past.size() == 128) past.pop_front();
    past.push_back(snapshot());
    future.clear();
}

void Performance::history(bool forward) {
    auto& from = forward ? future : past;
    auto& to = forward ? past : future;
    if (from.empty()) return;
    lane = from.back().lane;
    to.push_back(snapshot());
    for (int i = 0; i < Clock::steps; ++i)
        effects.lanes[lane][i].store(from.back().values[i]);
    from.pop_back();
    choose(lane);
}

void Performance::poll() {
    const int step = panel.device.engine.playing() ? panel.device.engine.step() : -1;
    if (position != step) {
        position = step;
        repaint(0, 273, 920, 6);
    }
}

void Performance::paint(Graphics& g) {
    g.fillAll(Colour{0xff121417});
    g.setColour(surface);
    g.fillRoundedRectangle(0, 0, 920, 226, 10);
    g.fillRoundedRectangle(0, 236, 920, 252, 10);
    auto label = [&](String s, int x, int y, int w, Colour colour, float size = 15) {
        g.setColour(colour);
        g.setFont(FontOptions(size, Font::bold));
        g.drawText(s, x, y, w, 26, Justification::centredLeft);
    };
    label("MASTER FX", 20, 14, 170, mint, 19);
    label("Swing", 207, 14, 55, dim);
    label("Seed", 427, 14, 47, dim);
    label("Time", 630, 14, 44, dim);
    for (int i : {0, 1, 4, 6}) {
        const int x = 23 + i * 111, width = (i == 0 ? 1 : i == 1 ? 3 : 2) * 111 - 18;
        label(i == 0 ? "DISTORTION" : i == 1 ? "EQUALIZER" : i == 4 ? "PING-PONG DELAY" : "REVERB",
              x, 50, width, dim, 14);
        g.setColour(rim);
        g.drawHorizontalLine(74, float(x), float(x + width));
    }
    const auto& spec = fx::ranges[lane];
    label("AUTOMATION", 20, 244, 132, bright, 17);
    label(String(spec.name) + (spec.low < 0 ? "   /   dB" : "   /   %"), 155, 244, 195, violet, 17);
    label("1 bar   /   16 steps", 455, 244, 165, dim);
    if (position >= 0) {
        g.setColour(amber);
        g.fillRoundedRectangle(float(column(position) + 2), 273, 46, 4, 2);
    }
    label("Drag to write a step. Click its number to toggle between the lane and the knob.", 20, 458, 890, dim, 14);
}
}
