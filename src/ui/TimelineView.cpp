#include "Panel.h"
#include <algorithm>
#include "TimelineView.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, dim{0xffa9b1bd}, bright{0xfff0f3f5},
             violet{0xffb7a4ff}, ink{0xff101316}, rim{0xff373b42}, surface{0xff202328};
int xOf(int i) { return 101 + i * 49 + (i / 4) * 6; }
const char* tracks[]{"Acid A", "Acid B", "Drum 08", "Drum 09"};
}

TimelineView::TimelineView(Panel& parent) : panel(parent), engine(parent.engine()) {
    setTitle("Song");
    setOpaque(true);
    auto button = [&](TextButton& b, int x, int y, int width, Colour c, String help) {
        ui::addButton(panel.style(), *this, b, {x, y, width, 33}, c);
        addAndMakeVisible(b);
        b.setTooltip(help);
        b.setTitle(b.getButtonText());
    };
    auto combo = [&](ComboBox& b, int x, int y, int width, String name) {
        addAndMakeVisible(b);
        b.setBounds(x, y, width, 32);
        b.setName(name);
        b.setTitle(name);
        b.setTooltip(name);
        b.setColour(ComboBox::backgroundColourId, ink);
        b.setColour(ComboBox::outlineColourId, rim);
    };
    button(mode, 101, 14, 108, mint, "Switch between the pattern loop and the song at the next bar.");
    mode.setTitle("Song mode");
    mode.setToggleable(true);
    carry.setToggleable(true);
    clockOut.setToggleable(true);
    sync.setToggleable(true);
    learn.setToggleable(true);
    mode.onClick = [this] {
        auto song = engine.timeline.read();
        song.enabled = !song.enabled;
        engine.timeline.apply(song);
        refresh();
    };
    combo(length, 218, 14, 128, "Number of scenes in the song");
    for (int i = 1; i <= Song::capacity; ++i)
        length.addItem(String(i) + (i == 1 ? " scene" : " scenes"), i);
    length.onChange = [this] {
        auto song = engine.timeline.read();
        song.length = length.getSelectedId();
        engine.timeline.apply(song);
        refresh();
    };
    button(undo, 582, 14, 72, mint, "Undo a song, mapping or mixer change");
    button(redo, 656, 14, 72, mint, "Redo a song, mapping or mixer change");
    undo.onClick = [this] { history(false); };
    redo.onClick = [this] { history(true); };
    button(stems, 741, 14, 159, violet, "Save four dry stereo float WAVs to a new folder, before master processing and sends. Tail never changes stems.");
    stems.onClick = [this] { if (!panel.exportRunning()) panel.chooseFile(Panel::Action::stems); };
    button(sceneRange, 17, 65, 82, mint, "Scene range: scenes 1-16. Page Up and Page Down change the visible range.");
    sceneRange.setName("Scene range");
    sceneRange.onClick = [this] { showRangeMenu(); };
    for (int i = 0; i < visibleColumns; ++i) {
        for (int r = 0; r < 6; ++r) {
            auto& cell = cells[i][r];
            cell.view = this;
            cell.column = i;
            cell.row = r;
            if (r == 0) cell.setChoice();
            String help = r == 0 ? "Select this scene. Drag its number to move it."
                        : r == 5 ? "Length in bars or recorded sixteenths (s). Shift-click to decrease."
                        : String(tracks[r - 1]) + " pattern on the visible pattern page or rest. Shift-click to go back. Ctrl/Cmd-click to edit its pattern and show its pattern page.";
            button(cell, xOf(i), 65 + r * 39, 45, r == 0 ? amber : r < 3 ? mint : violet,
                   "Scene " + String(i + 1) + ". " + help);
            cell.help = help;
            cell.readValue = [this, i, r] {
                const auto song = engine.timeline.read();
                const int index = rangeStart + i;
                const auto& scene = song.scenes[index];
                if (r == 0) return String(index == selected ? "Selected, " : "")
                    + (scene.carry ? "carry" : "restart") + (index == position ? ", playing" : "");
                if (r == 5) return String(scene.steps()) + " sixteenths";
                const int clip = scene.clips[r - 1];
                return clip == Scene::rest ? String("Rest") : "Pattern " + String(Pattern::label(clip));
            };
            cell.onClick = [this, i, r] { edit(rangeStart + i, r); };
        }
    }
    combo(sceneNumber, 17, 303, 115, "Selected scene");
    sceneNumber.onChange = [this] { pick(sceneNumber.getSelectedId() - 1); };
    button(capture, 138, 302, 87, mint, "Capture the four selected patterns into this scene");
    button(duplicate, 228, 302, 99, mint, "Insert a copy after this scene using the first inactive slot");
    button(earlier, 331, 302, 59, mint, "Move the selected scene one place earlier");
    button(later, 392, 302, 62, mint, "Move the selected scene one place later");
    button(remove, 459, 302, 78, amber, "Remove this scene and close the gap");
    button(carry, 549, 302, 79, violet, "Keep unchanged tracks running on entry. The first scene always restarts.");
    ui::addSlider(panel.style(), *this, duration, {703, 303, 198, 31}, "Scene length in sixteenth notes", 1, 128, 16, "");
    addAndMakeVisible(duration);
    duration.setChangeNotificationOnlyOnRelease(true);
    duration.onValueChange = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (a.duration(roundToInt(duration.getValue()))) arrange(a);
    };
    duplicate.onClick = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (a.duplicate()) arrange(a);
    };
    remove.onClick = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (a.remove()) arrange(a);
    };
    earlier.onClick = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (a.moveTo(selected - 1)) arrange(a);
    };
    later.onClick = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (a.moveTo(selected + 1)) arrange(a);
    };
    carry.onClick = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (!a.valid()) return;
        auto& scene = a.song.scenes[selected];
        scene.carry = !scene.carry;
        arrange(a);
    };
    capture.onClick = [this] {
        Arrangement a{engine.timeline.read(), selected};
        if (!a.valid()) return;
        for (int t = 0; t < 4; ++t) a.song.scenes[selected].clips[t] = engine.tracks[t].selected();
        arrange(a);
    };
    combo(ports, 101, 347, 241, "MIDI input port");
    ports.onChange = [this] { connect(); };
    button(refreshPorts, 347, 346, 67, mint, "Disconnect and scan for MIDI inputs");
    refreshPorts.onClick = [this] { scan(); };
    button(sync, 428, 346, 134, amber, "Arm external MIDI Start, Stop, Continue and 24 PPQN clock. Local Stop disarms.");
    sync.onClick = [this] {
        if (output.connected()) return;
        const bool arm = !engine.midiIn.external();
        engine.stop();
        engine.midiIn.arm(arm);
    };
    combo(destinations, 101, 385, 241, "Map a MIDI controller to this parameter");
    for (int i = 0; i < 8; ++i)
        destinations.addItem(String(tracks[i % 4]) + (i < 4 ? " gain" : " pan"), i + 1);
    for (int i = 0; i < fx::count; ++i) destinations.addItem(String("FX   /   ") + fx::ranges[i].name, i + 9);
    destinations.setSelectedId(1, dontSendNotification);
    destinations.onChange = [this] { learning = false; showMapping(); };
    button(learn, 347, 384, 86, violet, "Learn the next controller and channel from the input port.");
    learn.onClick = [this] {
        engine.midiIn.lastKey();
        learning = !learning;
        showMapping();
    };
    button(unbind, 436, 384, 74, amber, "Remove this mapping.");
    unbind.onClick = [this] {
        learning = false;
        engine.mapping.bind(destination(), -1);
        refresh();
    };
    button(splitButton,735,346,165,violet,"Choose a second MIDI output and assign tracks and clock while stopped");
    splitButton.onClick = [this] { showSplit(); };
    button(timing,570,346,159,mint,"Compare two MIDI clock returns through loopback cables while stopped");
    timing.onClick = [this] { showTiming(); };
    button(presets,735,384,165,violet,"Save or recall MIDI channels, track switches and offset while stopped");
    presets.onClick = [this] { showPresets(); };
    combo(outPorts,101,423,241,"MIDI output port for sequenced notes. Stop before changing routes.");
    outPorts.setComponentID("MidiOutputPort");
    outPorts.setTitle("MIDI output port");
    outPorts.addItem("Output off",1);
    outPorts.onChange = [this] { connectOutput(); };
    button(outScan,347,422,67,mint,"Disconnect both outputs immediately, even while playing, and scan again");
    outScan.setName("Scan for MIDI outputs");
    outScan.setTitle(outScan.getName());
    refreshPorts.setName("Scan for MIDI inputs");
    refreshPorts.setTitle(refreshPorts.getName());
    learn.setTitle("Learn MIDI mapping");
    unbind.setTitle("Clear MIDI mapping");
    defaults.setTitle("Reset MIDI routing");
    outScan.onClick = [this] { scanOutputs(); };
    const char* names[]{"Acid A","Acid B","D08","D09"};
    for (int i = 0; i < 4; ++i) {
        auto& b = routes[i];
        b.setButtonText(names[i]);
        const auto title = String("Send ") + tracks[i] + " on the channel below";
        button(b,422+i*77,422,74,i < 2 ? mint : violet,title);
        b.setName(title);
        b.setTitle(String(tracks[i]) + " MIDI output");
        b.setToggleable(true);
        b.onClick = [this,i] {
            if (engine.playing() || engine.midiIn.external()) return;
            selection ^= 1u << i;
            updateRouting();
        };
        auto& box = channelBoxes[i];
        combo(box,423+i*77,457,72,String(tracks[i]) + " output channel");
        box.setSize(72,27);
        box.setTooltip("Choose a MIDI channel. Choosing another track's channel swaps the two.");
        for (int n = 1; n <= 16; ++n) box.addItem(String(n),n);
        box.onChange = [this,i] {
            if (!canRoute()) return showRouting();
            routing.assign(i,channelBoxes[i].getSelectedId());
            updateRouting();
        };
    }
    ui::addSlider(panel.style(), *this, offset,{101,457,237,27},"MIDI output offset",
                    midi::Routing::earliest,midi::Routing::latest,0," ms");
    addAndMakeVisible(offset);
    offset.setTooltip("Shift output 1 and any linked output. Negative sends earlier. Minimum lead 1 ms.");
    offset.onValueChange = [this] {
        if (!canRoute()) return showRouting();
        routing.setOffset(roundToInt(offset.getValue()));
        updateRouting();
    };
    button(defaults,347,457,67,amber,"Reset channels, zero both offsets and link them. Keep track and clock destinations.");
    defaults.setSize(67,27);
    defaults.onClick = [this] {
        if (!canRoute()) return;
        routing = {};
        output.linkOffsets();
        updateRouting();
    };
    showRouting();
    button(clockOut,735,422,78,amber,"Send MIDI Start, 24 clocks per quarter and Stop");
    clockOut.onClick = [this] {
        if (engine.playing() || engine.midiIn.external()) return;
        selection ^= midi::Output::clockBit;
        updateRouting();
    };
    button(panic,818,422,82,amber,"Stop playback and release outgoing notes");
    panic.onClick = [this] { engine.stop(); };
    ports.addItem("MIDI off", 1);
    ports.setSelectedId(1, dontSendNotification);
    reset();
}

TimelineView::~TimelineView() { input.reset(); }

bool TimelineView::Cell::keyPressed(const KeyPress& key) {
    if (!isEnabled() || !view || !key.isKeyCode(KeyPress::returnKey)) return ui::Button::keyPressed(key);
    const auto mods = key.getModifiers();
    if (row > 0 && row < 5 && mods.isCommandDown()) {
        view->openClip(view->rangeStart + column, row);
        return true;
    }
    if (row > 0 && mods.isShiftDown()) {
        view->edit(view->rangeStart + column, row, true);
        return true;
    }
    return ui::Button::keyPressed(key);
}

void TimelineView::Cell::mouseUp(const MouseEvent& event) {
    if (view && row == 0 && event.mouseWasDraggedSinceMouseDown()) {
        const auto point = event.getEventRelativeTo(view).getPosition();
        Arrangement a{view->engine.timeline.read(), view->rangeStart + column};
        for (int slot = 0; slot < visibleColumns; ++slot) {
            const int target = view->rangeStart + slot;
            if (target < a.song.length && view->cells[slot][0].getBounds().contains(point)
                && a.moveTo(target)) {
                view->arrange(a);
                break;
            }
        }
    }
    TextButton::mouseUp(event);
}

void TimelineView::pick(int column) {
    if (column < 0 || column >= engine.timeline.read().length) return;
    selected = column;
    rangeStart = (selected / visibleColumns) * visibleColumns;
    refresh();
}

void TimelineView::arrange(Arrangement a) {
    if (!a.valid()) return;
    changes.record(engine);
    engine.timeline.apply(a.song);
    pick(a.index);
}

void TimelineView::changeRange(int delta) {
    const int next = std::clamp(rangeStart + delta * visibleColumns, 0, Song::capacity - visibleColumns);
    if (next == rangeStart) return;
    rangeStart = next;
    refresh();
}

void TimelineView::showRangeMenu() {
    PopupMenu menu;
    for (int r = 0; r < Song::capacity / visibleColumns; ++r) {
        const int first = r * visibleColumns;
        menu.addItem(r + 1, "Scenes " + String(first + 1) + "-" + String(first + visibleColumns),
                     true, first == rangeStart);
    }
    const int current = rangeStart / visibleColumns + 1;
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&sceneRange)
                                      .withItemThatMustBeVisible(current)
                                      .withInitiallySelectedItem(current),
        [safe = SafePointer<TimelineView>(this)](int result) {
            if (!safe || result <= 0) return;
            const int next = (result - 1) * visibleColumns;
            if (next == safe->rangeStart) return;
            safe->rangeStart = next;
            safe->refresh();
        });
}

void TimelineView::updateRangeControl() {
    const String visible = "Scenes " + String(rangeStart + 1) + "-" + String(rangeStart + visibleColumns);
    String playing;
    const int active = engine.playing() ? engine.timeline.position.load() : -1;
    if (active >= 0) {
        const int start = (active / visibleColumns) * visibleColumns;
        if (start != rangeStart)
            playing = "Playing " + String(start + 1) + "-" + String(start + visibleColumns);
    }
    sceneRange.setButtonText(visible);
    sceneRange.getProperties().set("playing", playing);
    sceneRange.setName("Scene range");
    const String detail = "Scene range: " + visible + (playing.isEmpty() ? String() : ", " + playing)
                        + ". Page Up and Page Down change the visible range.";
    sceneRange.setTitle("Scene range");
    sceneRange.setTooltip(detail);
    sceneRange.repaint();
}

void TimelineView::openClip(int column, int row) {
    const auto scene = engine.timeline.read().scenes[column];
    const int track = row - 1;
    const int pattern = scene.clips[track];
    if (pattern == Scene::rest) return;
    panel.showTimeline(false);
    engine.selectSlot(track, pattern);
    panel.selectTrack(track);
    panel.selectPage(0);
    if (track < 2) panel.showRoll(true);
}

void TimelineView::edit(int column, int row, bool reverse) {
    auto song = engine.timeline.read();
    if (column >= song.length) return;
    pick(column);
    if (!row) return;
    if (row <= 4 && ModifierKeys::getCurrentModifiers().isCommandDown()) {
        openClip(column, row);
        return;
    }
    auto& scene = song.scenes[column];
    const int delta = (reverse || ModifierKeys::getCurrentModifiers().isShiftDown()) ? -1 : 1;
    if (row == 5) {
        if (scene.duration) {
            scene.duration = (scene.duration - 1 + delta + 128) % 128 + 1;
            scene.bars = (scene.duration + 15) / 16;
        } else scene.bars = (scene.bars - 1 + delta + 8) % 8 + 1;
    } else {
        const int current = scene.clips[row - 1];
        const int base = panel.patternPageNumber() * Pattern::pageSize;
        if (current != Scene::rest && current / Pattern::pageSize != panel.patternPageNumber())
            scene.clips[row - 1] = base;
        else {
            const int letter = current == Scene::rest ? Pattern::pageSize : current - base;
            const int next = (letter + delta + Pattern::pageSize + 1) % (Pattern::pageSize + 1);
            scene.clips[row - 1] = next == Pattern::pageSize ? Scene::rest : base + next;
        }
    }
    engine.timeline.apply(song);
    refresh();
}

void TimelineView::showMapping() {
    learn.setToggleState(learning, dontSendNotification);
    learn.setButtonText(learning ? "Cancel" : "Learn");
    learn.setEnabled(input != nullptr);
    unbind.setEnabled(engine.mapping.keys[destination()] >= 0);
    repaint();
}

void TimelineView::reset() {
    disconnectOutput();
    selected = 0;
    rangeStart = 0;
    learning = false;
    idle = 0;
    engine.midiIn.clear();
    changes.reset(engine);
    refresh();
}

void TimelineView::refresh() {
    changes.record(engine);
    const auto song = engine.timeline.read();
    mode.setButtonText(song.enabled ? "Song on" : "Pattern");
    mode.setToggleState(song.enabled, dontSendNotification);
    length.setSelectedId(song.length, dontSendNotification);
    const int clamped = jlimit(0, song.length - 1, selected);
    if (clamped != selected) {
        selected = clamped;
        rangeStart = (selected / visibleColumns) * visibleColumns;
    }
    if (sceneNumber.getNumItems() != song.length) {
        sceneNumber.clear(dontSendNotification);
        for (int i = 1; i <= song.length; ++i) sceneNumber.addItem("Scene " + String(i), i);
    }
    sceneNumber.setSelectedId(selected + 1, dontSendNotification);
    const auto& active = song.scenes[selected];
    duration.setValue(active.steps(), dontSendNotification);
    duplicate.setEnabled(song.length < Song::capacity);
    earlier.setEnabled(selected > 0);
    later.setEnabled(selected + 1 < song.length);
    remove.setEnabled(song.length > 1);
    carry.setEnabled(selected > 0);
    carry.setToggleState(selected > 0 && active.carry, dontSendNotification);
    const auto text = song.steps() % 16 ? String(song.steps()) + " steps"
        : String(song.bars()) + (song.bars() == 1 ? " bar" : " bars");
    panel.projectPanel().updateSongBars(song.enabled, text, patternBars);
    panel.footerPanel().setSongEnabled(song.enabled);
    for (int slot = 0; slot < visibleColumns; ++slot) {
        const int sceneIndex = rangeStart + slot;
        auto& col = cells[slot];
        col[0].setButtonText(String(sceneIndex + 1).paddedLeft('0', 2));
        const auto& scene = song.scenes[sceneIndex];
        col[0].setColour(TextButton::buttonColourId, Colour{0xff343941});
        col[0].setColour(TextButton::buttonOnColourId, Colour{0xff366456});
        col[0].setTitle("Scene " + String(sceneIndex + 1));
        col[0].setToggleState(sceneIndex == selected, dontSendNotification);
        col[0].getProperties().set("scenePlaying", sceneIndex == position);
        col[5].setButtonText(scene.duration ? String(scene.duration) + "s" : String(scene.bars));
        col[5].setTitle("Scene " + String(sceneIndex + 1) + " length");
        for (int t = 0; t < 4; ++t) {
            const int clip = song.scenes[sceneIndex].clips[t];
            auto& b = col[t + 1];
            const auto patternName = clip == Scene::rest ? String("-") : String(Pattern::label(clip));
            b.setButtonText(patternName);
            b.setTitle("Scene " + String(sceneIndex + 1) + " " + tracks[t] + " pattern");
            b.setToggleState(clip != Scene::rest && sceneIndex < song.length, dontSendNotification);
            const auto c = t < 2 ? mint : violet;
            const float shade = clip == Scene::rest ? 0.f
                : clip / Pattern::pageSize == 0
                    ? float(clip) * 0.18f
                    : std::min(0.54f, (clip % Pattern::pageSize) * 0.18f
                                      + (clip / Pattern::pageSize) * 0.02f);
            b.setColour(TextButton::buttonOnColourId, c.darker(shade));
        }
        for (auto& b : col) {
            b.setTooltip("Scene " + String(sceneIndex + 1) + ". " + b.help);
            b.setEnabled(sceneIndex < song.length);
        }
    }
    updateRangeControl();
    repaint();
    showMapping();
}

void TimelineView::applyControls() {
    panel.syncControlsFromEngine();
}

void TimelineView::history(bool forward) {
    changes.record(engine);
    if (forward ? !changes.canRedo() : !changes.canUndo()) return;
    const auto before = Session::read(engine);
    changes.move(engine, forward);
    const auto after = Session::read(engine);
    const char* edit = "mixer or effect edit";
    if (before.song != after.song) edit = "song edit";
    else if (before.mapping != after.mapping) edit = "MIDI mapping";
    else if (before.synths != after.synths || before.chips != after.chips || before.sound != after.sound)
        edit = "sound edit";
    panel.announce(String(forward ? "Redid " : "Undid ") + edit);
    idle = 0;
    applyControls();
    panel.syncVoice();
    panel.soundPanel().sync();
    const auto song = engine.timeline.read();
    selected = jlimit(0, song.length - 1, selected);
    rangeStart = (selected / visibleColumns) * visibleColumns;
    refresh();
}

void TimelineView::visibilityChanged() {
    if (!isVisible() && learning) {
        learning = false;
        showMapping();
    }
}

bool TimelineView::canRoute() const {
    return !engine.playing() && !engine.midiIn.external() && panel.audioDevice().ready();
}

void TimelineView::showRouting() {
    for (int i = 0; i < 4; ++i)
        channelBoxes[i].setSelectedId(routing.channel(i),dontSendNotification);
    offset.setValue(routing.offsetMs(),dontSendNotification);
}

void TimelineView::showSplitLabels() {
    splitButton.setToggleState(output.dual(),dontSendNotification);
    const char* names[]{"Acid A","Acid B","D08","D09"};
    for (int i = 0; i < 4; ++i) {
        const auto target = (output.split().second & (1u<<i)) ? "2" : "1";
        routes[i].setButtonText(String(names[i]) + (output.dual() ? String(" / ")+target : String{}));
    }
    const auto clock = output.split().clock;
    clockOut.setTooltip(!output.dual() ? "Send Start, clock and Stop to the selected device"
        : clock == 3 ? "Send Start, clock and Stop to both outputs"
        : clock == 2 ? "Send Start, clock and Stop to output 2" : "Send Start, clock and Stop to output 1");
    clockOut.setButtonText(!output.dual() ? "Clock" : clock == 3 ? "Clk 1+2" : clock == 2 ? "Clk 2" : "Clk 1");
}

void TimelineView::outputControls() {
    const bool ready = canRoute();
    defaults.setEnabled(ready);
    presets.setEnabled(ready);
    splitButton.setEnabled(ready && output.connected());
    timing.setVisible(ready && output.dual());
    offset.setEnabled(ready);
    outPorts.setEnabled(ready);
    outScan.setEnabled(!engine.playing() || output.connected());
    clockOut.setEnabled(ready);
    clockOut.setToggleState(selection & midi::Output::clockBit,dontSendNotification);
    for (int i = 0; i < 4; ++i) {
        channelBoxes[i].setEnabled(ready);
        routes[i].setEnabled(ready);
        routes[i].setToggleState(selection & (1u << i),dontSendNotification);
    }
    panic.setEnabled(output.connected());
    sync.setEnabled(input != nullptr && panel.audioDevice().ready() && !output.connected());
}

void TimelineView::updateRouting() {
    showRouting();
    if (output.connected() && !output.route(selection,routing)) {
        disconnectOutput();
        const auto problem = output.takeError();
        panel.showError(problem.isNotEmpty() ? problem : "MIDI outputs closed. Stop and reconnect the devices.");
        return;
    }
    outputControls();
    repaint();
}

void TimelineView::disconnectOutput() {
    selection &= midi::Output::all; // Never carry Clock over a disconnect.
    output.close();
    showSplitLabels();
    outPorts.setSelectedId(1,dontSendNotification);
    outputControls();
    repaint();
}

void TimelineView::scanOutputs() {
    disconnectOutput();
    outputs = MidiOutput::getAvailableDevices();
    outPorts.clear(dontSendNotification);
    outPorts.addItem("Output off",1);
    for (int i = 0; i < outputs.size(); ++i)
        outPorts.addItem(outputs[i].name,i+2);
    outPorts.setSelectedId(1,dontSendNotification);
}

void TimelineView::connectOutput() {
    const int i = outPorts.getSelectedId()-2;
    if (i < 0 || i >= outputs.size() || !canRoute()) {
        disconnectOutput();
        return;
    }
    if (output.dual()) disconnectOutput();
    outPorts.setSelectedId(i+2,dontSendNotification);
    if (!output.open(outputs[i],selection,routing) || !output.available()) {
        disconnectOutput();
        const auto problem = output.takeError();
        panel.showError(problem.isNotEmpty() ? problem : "Cannot open the MIDI output. Check the connection and scan again.");
    }
    outputControls();
    repaint();
}

void TimelineView::scan() {
    ports.clear(dontSendNotification);
    ports.addItem("MIDI off", 1);
    ports.setSelectedId(1, dontSendNotification);
    connect();
    devices = MidiInput::getAvailableDevices();
    for (int i = 0; i < devices.size(); ++i) ports.addItem(devices[i].name, i + 2);
}

void TimelineView::connect() {
    input.reset();
    engine.player.cancel();
    if (engine.midiIn.external()) engine.stop();
    engine.midiIn.clear();
    learning = false;
    const int index = ports.getSelectedId() - 2;
    if (index >= 0 && index < devices.size()) {
        input = MidiInput::openDevice(devices[index].identifier, this);
        if (input) input->start();
        else {
            ports.setSelectedId(1, dontSendNotification);
            panel.showError("Cannot open the MIDI input. Check the connection and scan again.");
        }
    }
    showMapping();
}

void TimelineView::handleIncomingMidiMessage(MidiInput*, const MidiMessage& msg) {
    if (msg.isNoteOnOrOff()) {
        engine.player.post(msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0,
                           std::uint64_t(Time::getMillisecondCounterHiRes() * 1000), msg.getChannel());
        return;
    }
    if (msg.isAllNotesOff() || msg.isAllSoundOff()) engine.player.cancel();
    if (msg.isController())
        engine.midiIn.receive(0xb0 + msg.getChannel() - 1, msg.getControllerNumber(), msg.getControllerValue());
    else if (msg.getRawDataSize() == 1) engine.midiIn.receive(msg.getRawData()[0]);
}

void TimelineView::poll() {
    if (output.connected()) {
        const int full = output.takeOverload();
        const bool check = ++checkOutput >= 30;
        if (check) checkOutput = 0;
        if (full) {
            const auto name = output.deviceName(unsigned(full-1));
            if (output.dual()) {
                const int other = full == 1 ? 2 : 1;
                panel.showError("MIDI output " + String(full) + " (" + name
                                + ") overloaded. Output " + String(other)
                                + " keeps playing. Stop, then apply the routing again or Scan and reconnect output "
                                + String(full) + ".");
            } else {
                disconnectOutput();
                panel.showError("MIDI output " + String(full) + " (" + name
                                + ") overloaded. Output closed. Select a port again after stopping.");
            }
        } else if (check && !output.available()) {
            disconnectOutput();
            panel.showError("MIDI output disconnected. Check the receiving device and scan again.");
        }
    }
    const auto problem = output.takeError();
    if (problem.isNotEmpty()) panel.showError(problem);
    if (input && ++checkPort >= 30) {
        checkPort = 0;
        const auto id = input->getIdentifier();
        const auto available = MidiInput::getAvailableDevices();
        if (std::none_of(available.begin(), available.end(), [&](const auto& port) { return port.identifier == id; })) {
            scan();
            panel.announce("MIDI input disconnected");
        }
    }
    if (input) {
        auto& in = engine.midiIn;
        const int key = in.lastKey();
        if (learning && key >= 0) {
            engine.mapping.bind(destination(), key);
            learning = false;
            showMapping();
        }
        bool moved = false;
        for (int i = 0; i < midi::Mapping::targets; ++i) {
            const int value = in.take(engine.mapping.keys[i]);
            if (value >= 0) {
                Session::control(engine, i, value);
                moved = true;
            }
        }
        if (moved) {
            applyControls();
            idle = 8;
        }
    }
    if (idle) --idle;
    if (!idle && !ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()) changes.record(engine);
    if (!isVisible()) return;
    if (!scanned) {
        scanned = true;
        scan();
        scanOutputs();
    }
    outputControls();
    sync.setToggleState(engine.midiIn.external(), dontSendNotification);
    undo.setEnabled(changes.canUndo() || idle);
    redo.setEnabled(changes.canRedo());
    stems.setEnabled(!panel.exportRunning());
    const int now = engine.playing() ? engine.timeline.position.load() : -1;
    if (now != position) {
        position = now;
        for (int slot = 0; slot < visibleColumns; ++slot)
            if (auto& cell = cells[slot][0]; bool(cell.getProperties()["scenePlaying"]) != (rangeStart + slot == position)) {
                cell.getProperties().set("scenePlaying", rangeStart + slot == position);
                cell.repaint();
            }
        updateRangeControl();
    }
    bar = engine.timeline.bar.load();
    repaint(350, 8, 226, 44);
    repaint(565, 345, 338, 40);
    baseLead = 0;
    if (panel.audioDevice().ready()) {
        if (auto* device = panel.audioDevice().manager.getCurrentAudioDevice()) {
            const int rate = roundToInt(device->getCurrentSampleRate());
            if (rate > 0) baseLead = midi::Routing::baseLead(device->getCurrentBufferSizeSamples(),rate);
        }
    }
    repaint(733,456,168,31);
}

void TimelineView::paint(Graphics& g) {
    g.fillAll(surface);
    auto label = [&](String text, int x, int y, int w, Colour c, float size = 15) {
        g.setColour(c);
        g.setFont(FontOptions(size, Font::bold));
        ui::drawText(g, text, x, y, w, 33, Justification::centredLeft);
    };
    label("SONG", 19, 14, 80, bright, 18);
    const auto song = engine.timeline.read();
    String time = song.steps() % 16 ? String(song.steps()) + " steps" : String(song.bars()) + " bars";
    if (position >= 0) time += "    /    Scene " + String(position + 1) + "  /  Bar " + String(bar + 1);
    g.setColour(position >= 0 ? amber : dim);
    g.setFont(FontOptions(15.f, Font::bold));
    ui::drawFittedText(g, time, 360, 14, 219, 33, Justification::centredLeft, 1);
    for (int i = 0; i < 4; ++i) label(tracks[i], 19, 104 + i * 39, 80, i < 2 ? mint : violet);
    label("Length", 19, 260, 80, dim);
    label("Steps", 648, 302, 55, dim);
    if (selected >= rangeStart && selected < rangeStart + visibleColumns) {
        g.setColour(mint);
        g.drawRoundedRectangle(float(xOf(selected - rangeStart) - 1), 62.f, 47.f, 234.f, 5.f, 1.5f);
    }
    g.setColour(violet);
    for (int slot = 0; slot < visibleColumns; ++slot) {
        const int sceneIndex = rangeStart + slot;
        if (sceneIndex > 0 && sceneIndex < song.length && song.scenes[sceneIndex].carry)
            g.fillRoundedRectangle(float(xOf(slot) + 10), 56.f, 25.f, 3.f, 1.f);
    }
    g.setColour(rim);
    g.drawHorizontalLine(342, 19, 901);
    label("MIDI in", 19, 346, 80, bright, 16);
    label(output.dual() ? "Out 1" : "MIDI out",19,422,80,output.connected() ? mint : bright,16);
    label("Map to", 19, 384, 80, dim);
    const auto bpm = engine.clockBpm.load();
    const auto state = engine.midiIn.read();
    const auto internal = !output.connected() ? "Internal tempo" : !selection ? "No MIDI routes"
        : engine.playing() ? "Sending MIDI" : "MIDI ready";
    if (!timing.isVisible()) label(!state.enabled ? internal : !state.playing ? "Waiting for Start"
          : bpm ? "External   /   " + String(bpm) + " BPM" : String("Waiting for clock"),
          574, 346, 156, state.enabled ? amber : output.connected() ? mint : dim);
    const int key = engine.mapping.keys[destination()];
    label(learning ? "Move a MIDI controller..." : key < 0 ? String("Unassigned")
          : "Channel " + String(key / 128 + 1) + "    /    CC " + String(key % 128),
          528, 384, 203, key < 0 ? dim : violet);
    const auto secondOffset = output.split().offsetMs;
    label(secondOffset ? "Offset 1" : "Offset",19,454,80,dim);
    if (baseLead) {
        const auto lead = routing.leadMicros(baseLead);
        const bool limited = lead > baseLead + 1000*routing.offsetMs();
        if (secondOffset) {
            midi::Routing other;
            other.setOffset(*secondOffset);
            const auto next = other.leadMicros(baseLead);
            const bool floor = next > baseLead + 1000 * *secondOffset;
            label("Lead " + String(lead/1000.0,1) + " / " + String(next/1000.0,1) + " ms",
                  737,454,168,limited || floor ? amber : mint,14);
        } else label(String(limited ? "Min lead   " : "Lead   ") + String(lead/1000.0,1) + " ms",
              744,454,157,limited ? amber : output.connected() ? mint : dim,15);
    }
}
}
