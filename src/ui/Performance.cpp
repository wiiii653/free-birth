#include "Panel.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, ink{0xff090c0e},
             bright{0xfff0f3f5}, dim{0xffa9b1bd}, surface{0xff202328}, rim{0xff373b42};
int column(int i) { return 18 + i * 55 + i / 4 * 3; }
}

void Panel::setupStepTools() {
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
    if (footerUi) footerUi->syncTools();
}

void Panel::startView(Component& view) {
    auto* focused = Component::getCurrentlyFocusedComponent();
    if (openView && (openView == focused || openView->isParentOf(focused)))
        focused = viewOpener.getComponent();
    viewOpener = focused && isParentOf(focused) ? focused : nullptr;
    openView = &view;
}

void Panel::endView(Component& view, Component& fallback) {
    viewHadFocus = view.hasKeyboardFocus(true);
    if (!viewHadFocus) return;
    // Move focus before the view is hidden when its opener can take it.
    // Otherwise viewChanged picks a control once the editor is back.
    auto* target = viewOpener ? viewOpener.getComponent() : &fallback;
    const auto stops = focusStops();
    if (std::find(stops.begin(), stops.end(), target) != stops.end()) ui::focus(*target);
}

void Panel::viewChanged(Component& view, bool visible, Component* opener) {
    if (visible) {
        focusSection(2, &view);
    } else if (openView == &view) {
        auto* current = Component::getCurrentlyFocusedComponent();
        if (viewHadFocus || !current || view.isParentOf(current) || current == &view || focusGroup(current) < 0)
            restoreFocus(viewOpener ? viewOpener.getComponent() : opener);
        viewHadFocus = false;
        openView = nullptr;
        viewOpener = nullptr;
    }
    announce(view.getTitle() + (visible ? " opened" : " closed"));
}

void Panel::coverEditor(bool covered) {
    editor().endDrag();
    voiceUi->setEnabled(!covered);
    patternUi->setEnabled(!covered);
    drumUi->setEnabled(!covered);
    trackControlsUi->setEnabled(!covered);
    footerUi->setToolsVisible(!covered);
    if (!covered) updateHistory();
}

void Panel::showTimeline(bool visible) {
    if (!timelineView || visible == timelineView->isVisible()) return;
    if (visible) {
        showEffects(false);
        showChip(false);
    }
    if (visible) startView(*timelineView);
    coverEditor(visible);
    footerUi->setSongOpen(visible);
    if (!visible) endView(*timelineView, footerUi->songOpener());
    timelineView->setVisible(visible);
    if (visible) { timelineView->toFront(false); raiseSidePanel(); }
    footerUi->setHint(visible ? "Drag scenes to reorder. MIDI channels swap when occupied. Negative offsets send earlier." : String());
    viewChanged(*timelineView, visible, &footerUi->songOpener());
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
    if (visible) startView(*performance);
    coverEditor(visible);
    footerUi->setEffectsActive(visible);
    if (!visible) endView(*performance, footerUi->effectsOpener());
    performance->setVisible(visible);
    if (visible) { performance->toFront(false); raiseSidePanel(); }
    footerUi->setHint(visible ? "Master FX    /    Select a parameter below its knob to edit the 16-step automation lane." : String());
    viewChanged(*performance, visible, &footerUi->effectsOpener());
    repaint();
}

Performance::Performance(Panel& parent) : panel(parent), effects(parent.engine().effects) {
    setTitle("FX and Swing");
    setOpaque(true);
    auto button = [&](TextButton& b, Rectangle<int> rect, Colour c) {
        ui::addButton(panel.style(), *this, b, rect, c);
        addAndMakeVisible(b);
    };
    auto slider = [&](Slider& s, Rectangle<int> rect, String name, int min, int max, int value, String unit, bool rotary) {
        ui::addSlider(panel.style(), *this, s, rect, name, min, max, value, unit, rotary);
        addAndMakeVisible(s);
    };
    slider(swing, {262, 10, 142, 35}, "Swing", 50, 75, 50, "%", false);
    slider(seed, {474, 10, 146, 35}, "Seed", 1, 99999, 338, "", false);
    swing.onValueChange = [this] { panel.engine().swing.store(roundToInt(swing.getValue())); };
    seed.onValueChange = [this] { panel.engine().seed.store(roundToInt(seed.getValue())); };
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
        lanes[i].setTitle(String(spec.name) + " automation lane");
        lanes[i].setChoice();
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
        b.setToggleable(true);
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
    swing.setValue(panel.engine().swing.load(), dontSendNotification);
    seed.setValue(panel.engine().seed.load(), dontSendNotification);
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
        switches[i].setTitle(name + " automation");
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
    panel.announce(String(forward ? "Redid " : "Undid ") + fx::ranges[lane].name + " automation");
}

void Performance::poll() {
    const int step = panel.engine().playing() ? panel.engine().step() : -1;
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
        ui::drawText(g, s, x, y, w, 26, Justification::centredLeft);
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
