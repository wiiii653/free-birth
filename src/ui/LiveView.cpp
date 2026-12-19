#include "Panel.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, violet{0xffb7a4ff}, graphite{0xff202328},
             dim{0xffbac4cd}, bright{0xfff0f3f5}, rim{0xff414853}, ink{0xff101316}, red{0xffff8279};
const char* tracks[]{"Acid A", "Acid B", "Drum 08", "Drum 09"};
}

void Panel::showLive(bool visible) {
    if (!live || visible == live->isVisible()) return;
    if (visible) {
        showEffects(false);
        showChip(false);
    }
    if (visible) startView(*live);
    coverEditor(visible);
    headerPanel().setLiveActive(visible);
    if (!visible) endView(*live, header->liveOpener());
    live->setVisible(visible);
    if (visible) { live->toFront(false); raiseSidePanel(); }
    else refreshEditor();
    footerPanel().setHint(visible ? "1-4 select track     A-D launch     [ ] step     Up / Down drum row     L return to editor" : String());
    viewChanged(*live, visible, &header->liveOpener());
    repaint();
}

LiveView::LiveView(Panel& parent) : panel(parent), engine(parent.engine()) {
    setTitle("Live");
    setOpaque(true);
    for (auto& row : padAppearance) row.fill(-1);
    mode.setTitle("Song mode");
    mode.setToggleable(true);
    record.setToggleable(true);
    protect.setToggleable(true);
    auto button = [&](TextButton& b, Rectangle<int> rect, Colour c, String text, String hint) {
        ui::addButton(panel.style(), *this, b, rect, c);
        addAndMakeVisible(b);
        b.setButtonText(text);
        b.setTitle(text);
        b.setTooltip(hint);
    };
    auto combo = [&](ComboBox& b, Rectangle<int> rect, String title, StringArray items, int initial) {
        addAndMakeVisible(b);
        b.setBounds(rect);
        b.setTitle(title);
        b.setTooltip(title);
        b.setColour(ComboBox::backgroundColourId, ink);
        b.setColour(ComboBox::outlineColourId, rim);
        b.addItemList(items, 1);
        b.setSelectedId(initial, dontSendNotification);
    };
    addAndMakeVisible(report);
    report.setAccessible(false);
    report.setBounds(280, 13, 332, 34);
    report.setFont(FontOptions(15.f, Font::bold));
    report.setTitle("Live transport and recording status");
    combo(grid, {150, 13, 118, 34}, "Launch boundary", {"Step", "Beat", "Bar", "4 bars"}, 3);
    button(mode, {619, 12, 118, 36}, mint, "Pattern", "Return to pattern playback at the next bar.");
    mode.onClick = [this] {
        auto song = engine.timeline.read();
        song.enabled = !song.enabled;
        engine.timeline.apply(song);
        status.clear();
        panel.timelinePanel().refresh();
        poll();
    };
    button(record, {744, 12, 158, 36}, red, "Record song",
           "Record launches from the next bar. Finish replaces the song. Undo in Song restores it.");
    record.onClick = [this] { recordTake(); };
    for (int i = 0; i < 4; ++i) {
        const int y = 68 + 55 * i;
        const auto color = i < 2 ? mint : violet;
        button(names[i], {17, y, 100, 46}, color, tracks[i], String("Edit groove for ") + tracks[i]);
        names[i].setTitle(String(tracks[i]) + " groove track");
        names[i].setChoice();
        names[i].onClick = [this, i] { panel.selectTrack(i, true); sync(); };
        for (int j = 0; j < 4; ++j) {
            auto& pad = pads[i][j];
            const auto initial = String(Pattern::label(j));
            button(pad, {126 + j * 153, y, 146, 46}, color, initial,
                   String(tracks[i]) + " launch pattern " + initial);
            pad.setChoice();
            pad.readSelection = [this, i, j] {
                return engine.tracks[i].selected() == panel.patternPageNumber() * Pattern::pageSize + j;
            };
            pad.readValue = [&pad] { return pad.getProperties()["paintText"].toString(); };
            pad.onClick = [this, i, j] { launch(i, panel.patternPageNumber() * Pattern::pageSize + j); };
        }
        combo(rates[i], {746, y + 4, 154, 38}, String(tracks[i]) + " step resolution",
              {"1/16", "1/8", "1/16 triplet", "1/32"}, 1);
        rates[i].onChange = [this, i] { engine.tracks[i].resolution.store(rates[i].getSelectedId() - 1); };
    }
    const char* gestures[]{"Tom fill", "Snare roll", "Echo", "Reverb"};
    for (int i = 0; i < 4; ++i) {
        auto& b = holds[i];
        button(b, {126 + i * 195, 297, 189, 39}, i < 2 ? amber : violet, gestures[i],
               String("Hold for ") + gestures[i] + ". Release to return. Not recorded.");
        b.onStateChange = [this, i] {
            auto& pad = holds[i];
            const bool down = pad.isDown() && isVisible() && engine.playing();
            if (down) engine.gestures.fetch_or(1 << i);
            else engine.gestures.fetch_and(~(1 << i));
            if (pad.getToggleState() != down) pad.setToggleState(down, dontSendNotification);
        };
    }
    auto slider = [&](Slider& control, int x, String title, int lo, int hi, int value) {
        ui::addSlider(panel.style(), *this, control, {x, 367, 142, 35}, title, lo, hi, value, "%");
        addAndMakeVisible(control);
    };
    slider(nudge, 260, "Timing offset, negative plays early", -12, 12, 0);
    nudge.onDragStart = [this] { panel.editor().beginDrag(); };
    nudge.onDragEnd = [this] { panel.editor().endDrag(); };
    nudge.onValueChange = [this] { change(false); };
    button(protect, {411, 366, 94, 37}, amber, "Protect", "Protect this step from mutation");
    protect.onClick = [this] { change(true); };
    slider(amount, 565, "Mutation probability", 1, 100, 25);
    button(mutate, {712, 366, 105, 37}, violet, "Mutate", "Vary this bassline or drum row. Protected steps stay unchanged.");
    mutate.onClick = [this] {
        panel.editor().mutate(engine.tracks[panel.trackIndex()].steps(), unsigned(engine.seed.load()) + variation++,
                              roundToInt(amount.getValue()), panel.isKit());
        panel.refreshEditor();
        sync();
    };
    button(undo, {822, 366, 79, 37}, mint, "Undo", "Undo one pattern or drum row edit");
    undo.onClick = [this] { panel.patternHistory(false); panel.refreshEditor(); sync(); };
    for (int i = 0; i < 16; ++i) {
        button(steps[i], {63 + 50 * i, 425, 47, 42}, mint, "", "Select step");
        steps[i].setChoice();
        steps[i].readValue = [this, i] { return steps[i].getButtonText(); };
        steps[i].onClick = [this, i] { move(i - selected() % 16); };
    }
    button(prev, {16, 425, 42, 42}, mint, "<", "Previous 16 steps");
    button(next, {866, 425, 38, 42}, mint, ">", "Next 16 steps");
    prev.setTitle("Previous Live step page");
    next.setTitle("Next Live step page");
    prev.onClick = [this] { move(-16); };
    next.onClick = [this] { move(16); };
    mode.setTitle("Live song mode");
    addAndMakeVisible(otherPages);
    otherPages.setAccessible(false);
    otherPages.setBounds(18, 468, 884, 19);
    otherPages.setFont(FontOptions(13.f, Font::bold));
    otherPages.setColour(Label::textColourId, dim);
    otherPages.setJustificationType(Justification::centredLeft);
    otherPages.setName("Pattern page and other pattern page status");
    otherPages.setTitle("Pattern page and other pattern page status");
}

int LiveView::selected() const {
    return panel.isKit() ? panel.grid().selectedStep() : panel.selectedStep();
}

void LiveView::move(int delta) {
    if (panel.isKit()) panel.grid().moveStep(delta);
    else panel.selectStep((selected() + 64 + delta) % 64);
    sync();
}

void LiveView::change(bool pin) {
    auto step = panel.isKit() ? panel.grid().selectedHit() : panel.bass().pattern.get(selected());
    if (pin) step.protect = !step.protect;
    else step.shift = roundToInt(nudge.getValue());
    panel.editor().edit(selected(), step);
    panel.refreshEditor();
    sync();
}

Component& LiveView::anchor() { return names[size_t(panel.trackIndex())]; }

void LiveView::sync() {
    const auto row = panel.editor().copy();
    const int pos = selected();
    nudge.setValue(row[pos].shift, dontSendNotification);
    protect.setToggleState(row[pos].protect, dontSendNotification);
    protect.setButtonText(row[pos].protect ? "Protected" : "Protect");
    undo.setEnabled(panel.editor().canUndo());
    for (int i = 0; i < 4; ++i) {
        rates[i].setSelectedId(engine.tracks[i].resolution.load() + 1, dontSendNotification);
        names[i].setToggleState(i == panel.trackIndex(), dontSendNotification);
    }
    for (int i = 0; i < 16; ++i) {
        const int col = i + pos / 16 * 16;
        const auto& hit = row[col];
        auto& b = steps[i];
        b.setButtonText(String(col + 1) + (hit.enabled ? "+" : "") + (hit.protect ? "*" : ""));
        b.setTitle(ui::trackName(panel.trackIndex()) + " Live step " + String(col + 1));
        b.setTooltip("Plus marks a hit, star protects it from mutation.");
        b.setToggleState(pos == col, dontSendNotification);
        b.setColour(TextButton::buttonColourId, hit.enabled ? Colour(0xff31605b) : ink);
        b.getProperties().set("outsideLoop", col >= engine.tracks[panel.trackIndex()].steps());
    }
    repaint();
}

void LiveView::launch(int track, int slot) {
    if (engine.timeline.read().enabled) return;
    constexpr int quantum[]{1, 4, 16, 64};
    engine.selectSlot(track, slot, quantum[std::clamp(grid.getSelectedId() - 1, 0, 3)]);
    if (!recording) status.clear();
    panel.selectTrack(track, true);
    sync();
    poll();
}

bool LiveView::shortcut(const KeyPress& key) {
    if (key.isKeyCode(',') || key.isKeyCode('.')) {
        panel.changePatternPage(key.isKeyCode(',') ? -1 : 1);
        sync();
        poll();
        return true;
    }
    const auto code = CharacterFunctions::toUpperCase(juce_wchar(key.getKeyCode()));
    if (code >= '1' && code <= '4') {
        const int before = panel.trackIndex();
        panel.selectTrack(code - '1', true);
        if (before != panel.trackIndex()) panel.announce(ui::trackName(panel.trackIndex()));
    }
    else if (code >= 'A' && code <= 'D')
        launch(panel.trackIndex(), panel.patternPageNumber() * Pattern::pageSize + int(code - 'A'));
    else if (code == '[' || code == ']') move(code == '[' ? -1 : 1);
    else if (panel.isKit() && (code == KeyPress::upKey || code == KeyPress::downKey))
        panel.grid().moveRow(code == KeyPress::upKey ? -1 : 1);
    else return false;
    sync();
    return true;
}

void LiveView::recordTake() {
    if (recording) { finish(); return; }
    if (!panel.audioDevice().ready() || engine.midiIn.external() || engine.timeline.read().enabled) return;
    recording = engine.record();
    if (!recording) status = "Transport changed. Try again.";
    panel.announce(recording ? "Song recording started" : status);
    poll();
}

void LiveView::finish() {
    if (!recording) return;
    recording = false;
    engine.take.end();
    auto song = engine.take.read();
    if (song.length) {
        panel.timelinePanel().refresh();
        engine.timeline.apply(song);
        panel.timelinePanel().refresh();
        status = engine.take.complete() ? "Full   /   Kept " + String(Song::capacity) + " scenes" : "Saved to Song   /   " + String(song.length) + " scenes";
    } else status = "Cancelled before first bar";
    panel.announce("Song recording stopped. " + status);
    poll();
}

void LiveView::visibilityChanged() {
    if (isVisible()) { status.clear(); sync(); poll(); }
    else { engine.gestures.store(0); finish(); }
}

void LiveView::poll() {
    if (!isVisible()) return;
    const bool running = engine.playing() && panel.audioDevice().ready();
    if (recording && (!running || engine.take.complete())) { finish(); return; }
    const bool song = engine.timeline.read().enabled;
    mode.setEnabled(!recording);
    for (auto& b : holds) b.setEnabled(running);
    mode.setButtonText(song ? "Song on" : "Pattern");
    mode.setToggleState(song, dontSendNotification);
    record.setEnabled(recording || (panel.audioDevice().ready() && !engine.midiIn.external() && !song));
    record.setButtonText(recording ? "Finish take" : "Record song");
    record.setToggleState(recording, dontSendNotification);
    if (recording) {
        const auto take = engine.take.read();
        status = take.length ? "REC    " + String(take.length) + " / " + String(Song::capacity) + " scenes    " + String(take.steps()) + " steps" : "Armed   /   Waiting for bar";
    }
    const int base = panel.patternPageNumber() * Pattern::pageSize;
    String offPage;
    for (int i = 0; i < 4; ++i) {
        const auto& track = engine.tracks[i];
        const int playing = running ? track.sounding.load() : track.selected();
        const int queuedSlot = track.selected();
        for (int j = 0; j < 4; ++j) {
            auto& pad = pads[i][j];
            const int slot = base + j;
            const bool live = playing == slot;
            const bool queued = !song && !live && queuedSlot == slot;
            const int appearance = slot * 4 + (queued ? 1 : live ? running ? 2 : 3 : 0);
            auto& previous = padAppearance[size_t(i)][size_t(j)];
            if (previous != appearance) {
                if (previous < 0 || previous / 4 != slot) {
                    const auto name = String(tracks[i]) + " launch " + String(Pattern::label(slot));
                    pad.setTitle(name);
                    pad.setTooltip("Launch A to D use the visible pattern page.");
                }
                previous = appearance;
                pad.getProperties().set("paintText", String(Pattern::label(slot))
                    + (queued ? "   NEXT" : live ? running ? "   LIVE" : "   READY" : ""));
                pad.getProperties().set("launchLit", live);
                pad.repaint();
                pad.setColour(TextButton::buttonColourId, queued ? Colour(0xff82531f) : Colour(0xff353942));
            }
            pad.setEnabled(!song);
        }
        String state;
        if (playing != Scene::rest && playing / Pattern::pageSize != panel.patternPageNumber())
            state = String(running ? "live " : "selected ") + String(Pattern::label(playing));
        if (!song && running && queuedSlot != playing && queuedSlot != Scene::rest
            && queuedSlot / Pattern::pageSize != panel.patternPageNumber()) {
            if (state.isNotEmpty()) state += ", ";
            state += "next " + String(Pattern::label(queuedSlot));
        }
        if (state.isNotEmpty()) {
            if (offPage.isNotEmpty()) offPage += "   ";
            offPage += String(tracks[i]) + " " + state;
        }
        rates[i].setEnabled(!recording);
    }
    String pageText = "Pattern page " + String(panel.patternPageNumber() + 1) + " of " + String(Pattern::pages);
    if (offPage.isNotEmpty()) pageText += "   /   Other pattern pages: " + offPage;
    else pageText += "   /   Comma and full stop change pattern page";
    if (otherPages.getText() != pageText) {
        otherPages.setText(pageText, dontSendNotification);
        otherPages.setColour(Label::textColourId, offPage.isNotEmpty() ? amber : dim);
    }
    const int pos = running ? engine.cycle.load() : -1;
    const auto text = status.isNotEmpty() ? status : song ? String("Switch to Pattern to launch patterns")
        : !running ? String("Choose patterns, then press Play") : "Bar " + String(1 + pos / 16)
          + " of 4     /     Step " + String(pos % 16 + 1);
    if (text != report.getText()) {
        report.setColour(Label::textColourId, recording ? red : bright);
        report.setText(text, dontSendNotification);
    }
    if (pos != lastPos) { lastPos = pos; repaint(0, 50, 920, 12); }
}

void LiveView::paint(Graphics& g) {
    g.fillAll(graphite);
    auto label = [&](String s, int x, int y, int w, Colour colour, float size = 15) {
        g.setColour(colour);
        g.setFont(FontOptions(size, Font::bold));
        ui::drawText(g, s, x, y, w, 34, Justification::centredLeft);
    };
    label("LIVE", 19, 13, 60, amber, 20);
    label("Launch", 86, 13, 64, dim);
    const int pos = engine.playing() ? engine.cycle.load() : 0;
    for (int i = 0; i < 16; ++i) {
        g.setColour(i == pos % 16 && engine.playing() ? amber : i % 4 == 0 ? dim : rim);
        g.fillRoundedRectangle(float(18 + i * 55 + i / 4 * 2), 54.f, 51.f, 4.f, 2.f);
    }
    g.setColour(rim);
    g.drawHorizontalLine(350, 18, 901);
    label("HOLD", 21, 299, 95, amber);
    label(panel.isKit() ? String(panel.grid().rowName()) : String(tracks[panel.trackIndex()]), 20, 367, 102, mint, 16);
    label("Step " + String(selected() + 1), 121, 367, 74, bright);
    label("Shift", 204, 367, 55, dim);
    label("Odds", 519, 367, 45, dim);
}
}
