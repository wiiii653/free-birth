#include "DrumGrid.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, dim{0xffb5bdc9}, dark{0xff121417};
int xAt(int col) { return 96 + 50 * col + 6 * (col / 4); }
int yAt(int row) { return 23 + 25 * row; }
}

DrumGrid::DrumGrid(drums::Machine& machine, int track) : kit(machine), kitName(ui::trackName(track)) {
    addAndMakeVisible(hitCursor);
    hitCursor.setWantsKeyboardFocus(true);
    hitCursor.setTitle(kitName + " grid");
    hitCursor.setDescription("Arrows move between drums and steps. Enter toggles a hit. A accents.");
    hitCursor.setInterceptsMouseClicks(false, false);
    accent.setToggleable(true);
    auto add = [this](TextButton& b, Rectangle<int> bounds, Colour on) {
        addAndMakeVisible(b);
        b.setBounds(bounds);
        b.setColour(TextButton::buttonOnColourId, on);
        b.setColour(TextButton::buttonColourId, Colour{0xff353942});
        b.setWantsKeyboardFocus(true);
    };
    for (int i = 0; i < kit.size(); ++i) {
        history[i] = std::make_unique<PatternEditor>(kit.lanes[i].pattern);
        auto& name = names[i];
        add(name, {9, yAt(i), 82, 24}, mint);
        name.setButtonText(kit.sound(i).name);
        name.setWantsKeyboardFocus(false);
        name.setAccessible(false);
        name.setTooltip("Select this drum for sound and pattern editing.");
        name.onClick = [this, i] { select(i, step); focusHit(); };
        for (int j = 0; j < Clock::steps; ++j) {
            auto& cell = cells[i][j];
            add(cell, {xAt(j), yAt(i), 46, 24}, mint);
            cell.setWantsKeyboardFocus(false);
            cell.setAccessible(false);
            cell.setTitle(name.getButtonText() + " step " + String(page() * Clock::steps + j + 1));
            cell.setTooltip(cell.getTitle() + " - click to toggle, Shift-click to accent.");
            cell.setColour(TextButton::buttonColourId, j % 4 == 0 ? Colour{0xff404650} : Colour{0xff2e323a});
            cell.onClick = [this, i, j] {
                if (velocity.isMouseButtonDown()) return;
                editor().endDrag();
                row = i;
                step = page() * Clock::steps + j;
                toggle(ModifierKeys::getCurrentModifiers().isShiftDown());
                focusHit();
            };
        }
    }
    auto slider = [this](Slider& s, int x, int w, const String& title, int lo, int hi, int initial, const String& unit) {
        addAndMakeVisible(s);
        s.setName(title);
        s.setTitle(title);
        s.setWantsKeyboardFocus(true);
        s.setTooltip(title + ". Sound changes apply to the next hit.");
        s.setBounds(x, 392, w, 38);
        s.setSliderStyle(Slider::LinearHorizontal);
        s.setTextBoxStyle(Slider::TextBoxRight, false, 52, 24);
        s.setRange(lo, hi, 1);
        s.setTextValueSuffix(unit);
        s.setDoubleClickReturnValue(true, initial);
        s.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        s.setColour(Slider::thumbColourId, mint);
        s.setColour(Slider::trackColourId, mint.darker(0.3f));
        s.setColour(Slider::backgroundColourId, dark);
        s.onValueChange = [this] { updateTone(); };
    };
    slider(velocity, 16, 158, "Velocity", 1, 127, 100, "");
    slider(pitch, 198, 155, "Pitch", -12, 12, 0, " st");
    slider(decay, 365, 155, "Decay", 20, 200, 100, "%");
    slider(level, 532, 155, "Level", 0, 100, 80, "%");
    slider(trim, 699, 130, "Trim", 0, 90, 0, "%");
    velocity.onDragStart = [this] { editor().beginDrag(); };
    velocity.onDragEnd = [this] { editor().endDrag(); };
    velocity.onValueChange = [this] {
        auto data = kit.lanes[row].pattern.get(step);
        data.velocity = roundToInt(velocity.getValue());
        editor().edit(step, data);
        if (changed) changed();
    };
    add(accent, {100, 359, 80, 29}, amber);
    accent.onClick = [this] { toggle(true); };
    add(reverse, {829, 395, 84, 31}, mint);
    reverse.setClickingTogglesState(true);
    reverse.setTooltip("Play the original metallic sample backwards.");
    reverse.onClick = [this] { updateTone(); };
    refresh();
}

String DrumGrid::HitCursor::cursorValue() const {
    const auto hit = grid.selectedHit();
    return String(grid.rowName()) + " step " + String(grid.step + 1)
        + (hit.enabled ? hit.accent ? ", accented hit" : ", hit" : ", rest")
        + (grid.step < grid.length ? "" : ", outside loop");
}

bool DrumGrid::HitCursor::keyPressed(const KeyPress& key) {
    if (key == KeyPress::leftKey) grid.moveStep(-1);
    else if (key == KeyPress::rightKey) grid.moveStep(1);
    else if (key == KeyPress::returnKey) grid.toggle(false);
    else return false;
    return true;
}

void DrumGrid::setPosition(int position, int steps) {
    if (length != steps) {
        length = steps;
        for (int i = 0; i < kit.size(); ++i)
            for (int j = 0; j < Clock::steps; ++j)
                cells[i][j].getProperties().set("outsideLoop", page() * Clock::steps + j >= length);
    }
    if (cursor != position) {
        cursor = position;
        repaint(0, 0, getWidth(), 23);
    }
}

void DrumGrid::moveStep(int offset) {
    select(row, (step + offset + Pattern::capacity) % Pattern::capacity);
}

void DrumGrid::toggle(bool emphasis) {
    auto data = kit.lanes[row].pattern.get(step);
    if (emphasis) {
        data.accent = !data.enabled || !data.accent;
        data.enabled = true;
    } else {
        data.enabled = !data.enabled;
    }
    editor().edit(step, data);
    refresh();
}

void DrumGrid::select(int lane, int column) {
    editor().endDrag();
    row = lane;
    step = column;
    refresh();
}

void DrumGrid::updateTone() {
    kit.lanes[row].setTone({roundToInt(pitch.getValue()), roundToInt(decay.getValue()),
                            roundToInt(level.getValue()), roundToInt(trim.getValue()),
                            reverse.getToggleState()});
}

void DrumGrid::reset() {
    for (auto& h : history)
        if (h) h->reset();
    row = step = 0;
    cursor = -1;
}

void DrumGrid::refresh() {
    for (int i = 0; i < kit.size(); ++i) {
        const auto& sample = kit.custom()[i];
        names[i].setButtonText(String(sample.missing() ? "! " : sample.assigned() ? "+ " : "") + kit.sound(i).name);
        names[i].setTooltip(sample.assigned() ? String::fromUTF8(sample.name.c_str()) : String(kit.sound(i).name));
        names[i].setToggleState(i == row, dontSendNotification);
        for (int j = 0; j < Clock::steps; ++j) {
            const int index = page() * Clock::steps + j;
            const auto data = kit.lanes[i].pattern.get(index);
            const auto state = !data.enabled ? "rest" : data.accent ? "accent" : "hit";
            cells[i][j].setTitle(names[i].getButtonText() + " step " + String(index + 1) + ", " + state
                                 + (data.customized() ? ", custom settings" : "")
                                 + (index < length ? "" : ", outside loop"));
            cells[i][j].setButtonText(data.enabled ? data.accent ? "A" : "+" : "");
            cells[i][j].setTooltip(cells[i][j].getTitle() + " - click to toggle, Shift-click to accent.");
            cells[i][j].getProperties().set("outsideLoop", index >= length);
            cells[i][j].setToggleState(data.enabled, dontSendNotification);
            cells[i][j].setColour(TextButton::buttonOnColourId, data.accent ? amber : mint);
        }
    }
    hitCursor.setBounds(cells[row][step % Clock::steps].getBounds());
    hitCursor.cursorChanged();
    const auto data = kit.lanes[row].pattern.get(step);
    const auto tone = kit.lanes[row].tone();
    for (auto* s : {&pitch, &decay, &level, &trim, &velocity})
        s->setTitle(kitName + " " + kit.sound(row).name + " " + s->getName());
    accent.setTitle(kitName + " " + kit.sound(row).name + " accent");
    reverse.setTitle(kitName + " " + kit.sound(row).name + " reverse");
    accent.setToggleState(data.enabled && data.accent, dontSendNotification);
    velocity.setValue(data.velocity, dontSendNotification);
    pitch.setValue(tone.pitch, dontSendNotification);
    decay.setValue(tone.decay, dontSendNotification);
    level.setValue(tone.level, dontSendNotification);
    trim.setValue(tone.trim, dontSendNotification);
    reverse.setToggleState(tone.reverse, dontSendNotification);
    trim.setVisible(kit.sampled(row) && !kit.custom()[row].assigned());
    reverse.setVisible(trim.isVisible());
    level.setDoubleClickReturnValue(true, kit.sound(row).level);
    if (changed) changed();
    repaint();
}

void DrumGrid::paintOverChildren(Graphics& g) {
    g.setColour(Colour{0xffb7a4ff});
    for (int i = 0; i < kit.size(); ++i)
        for (int j = 0; j < Clock::steps; ++j)
            if (kit.lanes[i].pattern.get(page() * Clock::steps + j).customized())
                g.fillRoundedRectangle(float(xAt(j) + 32), float(yAt(i) + 4), 9, 5, 2);
}

void DrumGrid::paint(Graphics& g) {
    g.setFont(FontOptions(15.f, Font::bold));
    for (int j = 0; j < Clock::steps; ++j) {
        const int x = xAt(j);
        if (page() * Clock::steps + j == cursor) {
            g.setColour(amber);
            g.fillRoundedRectangle(float(x + 2), 0, 42, 21, 4);
        }
        g.setColour(page() * Clock::steps + j == cursor ? dark : page() * Clock::steps + j < length ? dim : Colour{0xff959da9});
        ui::drawText(g, String(page() * Clock::steps + j + 1).paddedLeft('0', 2), x, 0, 46, 21, Justification::centred);
    }
    g.setColour(Colours::white);
    g.drawRoundedRectangle(float(xAt(step % Clock::steps)), float(yAt(row)), 46, 24, 6, 1);
    g.setColour(Colour{0xff404650});
    g.drawHorizontalLine(353, 16, 904);
    g.setColour(dim);
    ui::drawText(g, "Velocity " + String(step + 1).paddedLeft('0', 2), 18, 359, 82, 29, Justification::centredLeft);
    for (auto* s : {&pitch, &decay, &level, &trim})
        if (s->isVisible())
            ui::drawText(g, s->getName(), s->getX() + 6, 360, 135, 28, Justification::centredLeft);
    if (!trim.isVisible()) {
        g.setColour(mint);
        const auto& s = kit.custom()[row];
        ui::drawText(g, s.assigned() ? String::fromUTF8(s.name.c_str()) : String(kit.sound(row).name), 708, 392, 196, 38, Justification::centredLeft);
    }
}
}
