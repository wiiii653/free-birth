#include "Panel.h"
#include "midi/SequenceFile.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, violet{0xffb7a4ff}, graphite{0xff202328},
             dim{0xffbac4cd}, bright{0xfff0f3f5}, rim{0xff414853}, ink{0xff101316}, red{0xffff8279};
constexpr char letters[] = "AWSEDFTGYHUJK";
String pitch(int n) { return MidiMessage::getMidiNoteName(n, true, true, 4); }
}

void Panel::showPlaying(bool visible) {
    if (!playingView || visible == playingView->isVisible()) return;
    if (visible) {
        showEffects(false);
        showChip(false);
        transportPanel().setMonitor(false);
    }
    else {
        playingView->finish();
        device.engine.player.select(-1);
    }
    transportPanel().setMonitorEnabled(!visible);
    if (visible) startView(*playingView);
    coverEditor(visible);
    transportPanel().setKeysActive(visible);
    if (!visible) endView(*playingView, transport->keysOpener());
    playingView->setVisible(visible);
    if (visible) {
        playingView->toFront(false);
        raiseSidePanel();
        playingView->sync();
        ui::focus(*playingView);
    } else refreshEditor();
    footerPanel().setHint(visible ? "1-4 choose track. Play the marked letters. Backspace stops all notes. R returns to steps." : String());
    viewChanged(*playingView, visible, &transport->keysOpener());
    repaint();
}

PlayView::PlayView(Panel& parent) : panel(parent), engine(parent.engine()), bank(engine) {
    setTitle("Keys");
    setOpaque(true);
    auto button = [&](TextButton& b, int x, int y, int w, Colour colour, String text, String hint) {
        ui::addButton(panel.style(), *this, b, {x, y, w, 34}, colour);
        addAndMakeVisible(b);
        b.setButtonText(text);
        b.setName(hint);
        b.setTitle(text);
        b.setTooltip(hint);
    };
    auto combo = [&](ComboBox& b, int x, int width, String hint, StringArray items, int selected) {
        addAndMakeVisible(b);
        b.setBounds(x, 86, width, 31);
        b.setName(hint);
        b.setTitle(hint);
        b.setTooltip(hint);
        b.setColour(ComboBox::backgroundColourId, ink);
        b.setColour(ComboBox::outlineColourId, rim);
        b.addItemList(items, 1);
        b.setSelectedId(selected, dontSendNotification);
    };
    auto slider = [&](Slider& s, Rectangle<int> rect, String name, int min, int max, int value) {
        ui::addSlider(panel.style(), *this, s, rect, name, min, max, value, "");
        addAndMakeVisible(s);
    };
    button(record, 177, 14, 122, red, "Record", "Record notes to this pattern. Press again to finish.");
    record.setColour(TextButton::buttonColourId, Colour{0xff973e44});
    record.onClick = [this] { recordPass(); };
    button(overdub, 305, 14, 103, mint, "Overdub", "Overdub keeps untouched steps. Replace clears the loop on the first new note.");
    overdub.setClickingTogglesState(true);
    overdub.setToggleState(true, dontSendNotification);
    overdub.onClick = [this] { overdub.setButtonText(overdub.getToggleState() ? "Overdub" : "Replace"); };
    button(count, 414, 14, 107, amber, "Count in", "Count four beats when recording from stopped.");
    count.setClickingTogglesState(true);
    count.setToggleState(true, dontSendNotification);
    button(mode, 527, 14, 97, mint, "Pattern", "Switch between Song playback and Pattern recording.");
    mode.onClick = [this] {
        auto song = engine.timeline.read();
        song.enabled = !song.enabled;
        engine.stop();
        engine.timeline.apply(song);
        panel.timelinePanel().refresh();
        sync();
    };
    button(undo, 646, 14, 76, amber, "Undo", "Undo one complete take or MIDI import.");
    button(redo, 726, 14, 76, amber, "Redo", "Redo one take or import.");
    undo.onClick = [this] { history(false); };
    redo.onClick = [this] { history(true); };
    button(panic, 818, 14, 84, red, "Panic", "Stop, disarm and silence all voices. Shortcut is Backspace.");
    panic.setColour(TextButton::buttonColourId, Colour{0xff79383f});
    panic.onClick = [this] { panicNow(); };
    StringArray portsList{"All channels"};
    for (int i = 1; i <= 16; ++i) portsList.add("Channel " + String(i));
    combo(channel, 18, 147, "Channel for notes and MIDI import", portsList, 1);
    channel.onChange = [this] {
        engine.player.inputChannel.store(channel.getSelectedId() - 1);
        engine.player.cancel();
    };
    combo(quantize, 180, 138, "Snap to the selected track grid. Loose timing is limited to 12% of a step.",
          {"Groove", "50%", "100%"}, 3);
    quantize.onChange = [this] { engine.player.quantize.store((quantize.getSelectedId() - 1) * 50); };
    slider(velocity, {334, 85, 165, 32}, "Computer keyboard velocity", 1, 127, 105);
    combo(click, 520, 152, "Metronome during transport. Count in always clicks.", {"Off", "Recording", "Always"}, 2);
    click.onChange = [this] { engine.player.clickMode.store(click.getSelectedId() - 1); };
    slider(volume, {691, 85, 211, 32}, "Metronome volume", 0, 100, 45);
    volume.onValueChange = [this] { engine.player.volume.store(roundToInt(volume.getValue())); };
    button(ports, 18, 145, 123, violet, "MIDI setup", "Select an input port in Song. Return with R.");
    ports.onClick = [this] { panel.showTimeline(true); };
    button(poly,602,145,120,violet,"Mono","Toggle four-voice playing, recording and MIDI import");
    poly.onClick = [this] { panel.togglePoly(); };
    button(down, 731, 145, 83, mint, "Oct -", "Lower keyboard one octave");
    button(up, 819, 145, 83, mint, "Oct +", "Raise keyboard one octave");
    down.onClick = [this] { base = jmax(24, base - 12); sync(); };
    up.onClick = [this] { base = jmin(60, base + 12); sync(); };
    for (auto& k : keys) {
        addChildComponent(k);
        k.owner = this;
        k.setWantsKeyboardFocus(true);
    }
    poly.setTitle("Keys polyphony");
    mode.setTitle("Keys song mode");
    record.setToggleable(true);
    poly.setToggleable(true);
    mode.setToggleable(true);
    addAndMakeVisible(report);
    report.setBounds(152, 144, 570, 34);
    report.setFont(FontOptions(16.f, Font::bold));
    report.setColour(Label::textColourId, bright);
    report.setName("Live notes and recorder status");
    report.setTitle(report.getName());
    report.setAccessible(false);
    slider(bar, {415, 442, 159, 32}, "First MIDI bar to import", 1, 128, 1);
    button(read, 602, 441, 145, violet, "Import MIDI", "Read notes into this pattern from the selected bar, using the current channel and mode.");
    button(write, 753, 441, 149, mint, "Export MIDI", "Export four tracks for the chosen WAV duration or one complete song.");
    read.onClick = [this] { panel.chooseFile(Panel::Action::readMidi); };
    write.onClick = [this] { panel.chooseFile(Panel::Action::writeMidi); };
}

void PlayView::Key::paintButton(Graphics& g, bool hover, bool downNow) {
    const bool active = lit || downNow;
    auto colour = active ? (pad ? violet : mint) : pad ? Colour{0xff353b44} : black ? ink : Colour{0xffe6eceb};
    if (hover) colour = colour.brighter(0.13f);
    const Colour label = active || (!pad && !black) ? ink : bright;
    const auto box = getLocalBounds().toFloat().reduced(1);
    g.setColour(colour);
    g.fillRoundedRectangle(box, pad ? 7.f : 4.f);
    g.setColour(black ? rim : pad ? violet : dim);
    g.drawRoundedRectangle(box, pad ? 7.f : 4.f, 1);
    g.setColour(label);
    g.setFont(FontOptions(pad ? 16.f : 14.f, Font::bold));
    ui::drawText(g, name, 0, getHeight() - (pad ? 49 : 28), getWidth(), 22, Justification::centred);
    g.setFont(FontOptions(14.f, Font::bold));
    if (pad) ui::drawText(g, letter + "   /   " + String(note), 0, 10, getWidth(), 21, Justification::centred);
    else ui::drawText(g, letter, 0, getHeight() - 52, getWidth(), 21, Justification::centred);
    if (pad) {
        g.setColour(active ? ink : violet);
        g.fillRoundedRectangle(14, float(getHeight() - 14), float(getWidth() - 28), 4, 2);
    }
}

void PlayView::Key::mouseDown(const MouseEvent& e) {
    strike = jlimit(1, 127, 127 - e.y * 110 / getHeight());
    Button::mouseDown(e);
}

void PlayView::Key::mouseUp(const MouseEvent& e) {
    Button::mouseUp(e);
    strike = 0;
}

void PlayView::Key::buttonStateChanged() {
    if (pressed == isDown() || !owner) return;
    pressed = isDown();
    const int v = strike ? strike : roundToInt(owner->velocity.getValue());
    owner->send(note, pressed ? v : 0);
}

bool PlayView::Key::isInterestedInFileDrag(const StringArray& paths) {
    return pad && owner && owner->panel.samplerPanel().isInterestedInFileDrag(paths);
}
void PlayView::Key::filesDropped(const StringArray& paths, int, int) {
    if (isInterestedInFileDrag(paths)) owner->panel.samplerPanel().drop(File(paths[0]), row);
}

void PlayView::sync() {
    if (!isVisible()) return;
    releaseKeys();
    engine.player.select(panel.trackIndex());
    flash = last = 0;
    engine.player.activity.store(0);
    status.clear();
    paintState = 0;
    const bool kit = panel.isKit();
    int white = 0;
    for (int i = 0; i < int(keys.size()); ++i) {
        auto& k = keys[i];
        k.pad = kit;
        k.row = i;
        k.black = !kit && MidiMessage::isMidiNoteBlack(i);
        k.letter = i < 13 ? String::charToString(letters[i]) : "";
        k.setVisible(!kit || i < engine.kits[panel.trackIndex() - 2].size());
        if (!k.isVisible()) continue;
        k.note = kit ? midi::notes[i] : base + i;
        k.name = kit ? String(engine.kits[panel.trackIndex() - 2].sound(i).name) : pitch(k.note);
        if (kit) {
            const auto& s = engine.kits[panel.trackIndex() - 2].custom()[i];
            if (s.assigned()) k.name = (s.missing() ? "! " : "") + String::fromUTF8(s.name.c_str()).upToLastOccurrenceOf(".", false, false);
        }
        k.setName(k.name + "   " + k.letter);
        k.setButtonText(k.getName());
        k.setTitle(ui::trackName(panel.trackIndex()) + (kit ? " pad " : " key ")
                   + (kit ? String(engine.kits[panel.trackIndex() - 2].sound(i).name) : pitch(k.note)));
        k.setTooltip(k.letter.isEmpty() ? String("Press Enter to audition") : "Play with " + k.letter);
        if (kit) {
            const int columns = i < 7 ? 7 : engine.kits[panel.trackIndex() - 2].size() - 7;
            const int width = 885 / columns;
            k.setBounds(18 + i % 7 * width, 189 + i / 7 * 95, width - 5, 90);
        } else if (k.black) {
            k.setBounds(18 + white * 59 - 19, 189, 38, 112);
            k.toFront(false);
        } else {
            k.setBounds(18 + white++ * 59, 189, 59, 185);
            k.toBack();
        }
    }
    poly.setVisible(!kit);
    const bool expanded = !kit && panel.bass().voices() > 1;
    poly.setButtonText(expanded ? "Poly   /   4" : "Mono");
    poly.setToggleState(expanded,dontSendNotification);
    report.setSize(kit ? 570 : 446,34);
    down.setVisible(!kit);
    up.setVisible(!kit);
    down.setEnabled(base > 24);
    up.setEnabled(base < 60);
    poll();
}

void PlayView::send(int note, int value) {
    if (isVisible() && panel.audioDevice().ready())
        engine.player.post(note, value, std::uint64_t(Time::getMillisecondCounterHiRes() * 1000));
}

bool PlayView::shortcut(int code) {
    if (code == KeyPress::backspaceKey) { panicNow(); return true; }
    for (int i = 0; i < 13; ++i)
        if (letters[i] == code && keys[i].isVisible()) {
            if (!typing[i]) send(keys[i].note, roundToInt(velocity.getValue()));
            typing[i] = true;
            return true;
        }
    return false;
}

void PlayView::releaseKeys() {
    for (int i = 0; i < 13; ++i) {
        if (typing[i]) send(keys[i].note, 0);
        typing[i] = false;
    }
}

void PlayView::recordPass() {
    if (bank.recording()) { finish(); return; }
    if (!panel.audioDevice().ready()) { status = "Check Audio first"; return; }
    if (!bank.begin(panel.trackIndex(), overdub.getToggleState(), count.getToggleState()))
        status = "Select Pattern and internal clock";
    else status.clear();
    panel.announce(status.isEmpty() ? "Pattern recording started" : status);
    poll();
}

void PlayView::finish() {
    if (!bank.recording()) return;
    if (engine.player.counting.load()) engine.stop();
    bank.finish();
    status = "Take finished";
    panel.announce("Pattern recording stopped");
    panel.refreshEditor();
    poll();
}

void PlayView::panicNow() {
    releaseKeys();
    engine.stop();
    finish();
    status = "Stopped   /   All notes off";
}

void PlayView::history(bool forward) {
    finish();
    const int t = bank.move(forward);
    if (t >= 0) {
        panel.refreshEditor();
        status = String(forward ? "Redid   /   " : "Undid   /   ") + ui::trackName(t);
        panel.announce(String(forward ? "Redid " : "Undid ") + ui::trackName(t) + " take");
    } else if (t == -2) status = "Bank edited since take. Undo those edits first.";
    poll();
}

void PlayView::importFile(const std::filesystem::path& path) {
    const auto& t = engine.tracks[panel.trackIndex()];
    const auto part = midi::importPart(path, panel.trackIndex(), channel.getSelectedId() - 1, roundToInt(bar.getValue()),
                                      t.steps(), t.resolution.load(), engine.swing.load(), engine.player.quantize.load(),
                                      !panel.isKit() && panel.bass().voices() > 1);
    if (!bank.replace(panel.trackIndex(), part.bank, overdub.getToggleState())) {
        status = "Bank changed. Import again.";
        poll();
        return;
    }
    const bool multi = !panel.isKit() && panel.bass().voices() > 1;
    status = "Imported " + String(part.hits) + " hits   /   " + String(part.collisions)
           + (multi ? " skipped" : " overlaps");
    panel.refreshEditor();
    poll();
}

void PlayView::exportFile(const std::filesystem::path& path) {
    midi::exportSequence(path, Project::capture(engine), panel.projectPanel().exportBars());
    status = "Exported four MIDI tracks";
    poll();
}

void PlayView::checkKeys() {
    for (int i = 0; i < 13; ++i)
        if (typing[i] && (!KeyPress::isKeyCurrentlyDown(letters[i]) || !panel.hasKeyboardFocus(true))) {
            send(keys[i].note, 0);
            typing[i] = false;
        }
}

void PlayView::poll() {
    if (!isVisible()) return;
    if (bank.recording() && (!engine.player.recording() || !panel.audioDevice().ready())) { finish(); return; }
    bank.poll();
    checkKeys();
    const bool capturing = bank.recording();
    const bool song = engine.timeline.read().enabled;
    record.setButtonText(capturing ? "Finish" : "Record");
    record.setToggleState(capturing, dontSendNotification);
    record.setEnabled(panel.audioDevice().ready() && !song && !engine.midiIn.external());
    mode.setButtonText(song ? "Song on" : "Pattern");
    mode.setToggleState(song, dontSendNotification);
    for (auto* b : {&poly, &mode, &overdub, &count, &read, &write}) b->setEnabled(!capturing);
    undo.setEnabled(!capturing && bank.available(false));
    redo.setEnabled(!capturing && bank.available(true));
    if (auto hit = engine.player.activity.exchange(0)) {
        flash = 6;
        last = hit;
        status.clear();
    }
    if (engine.player.overflow.exchange(false)) {
        status = "Too many notes. Input reset.";
        panel.announce(status);
    }
    const int note = last & 127;
    std::array<int,Poly::count> held;
    for (int i = 0; i < Poly::count; ++i) held[i] = engine.player.heldNotes[i].load();
    for (auto& k : keys) {
        const bool active = std::find(held.begin(),held.end(),k.note) != held.end() || (flash && k.note == note);
        if (k.lit != active) { k.lit = active; k.repaint(); }
    }
    const int left = engine.player.counting.load();
    String line = left ? "Count in   /   " + String(left) : capturing ? "Recording" : song ? "Song   /   Select Pattern to record" : "Ready";
    if (status.isNotEmpty()) line = status;
    else if (last && !left) line += String(last >> 16 ? "   /   MIDI " + String(last >> 16) : "   /   Keys")
                               + "   /   " + pitch(note) + "   /   Vel " + String(last >> 8 & 127);
    if (line != report.getText()) {
        report.setText(line, dontSendNotification);
        if (auto* handler = report.getAccessibilityHandler())
            handler->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
    }
    if (flash) --flash;
    const auto& track = engine.tracks[panel.trackIndex()];
    const int position = engine.playing() && !engine.player.counting.load()
                             && track.sounding.load() == track.selected()
                         ? track.position.load() : -1;
    unsigned long long fingerprint = 1469598103934665603ull;
    auto mix = [&](unsigned long long value) {
        fingerprint ^= value;
        fingerprint *= 1099511628211ull;
    };
    mix(unsigned(panel.trackIndex()));
    mix(unsigned(panel.isKit()));
    mix(unsigned(track.selected()));
    mix(unsigned(track.steps()));
    mix(unsigned(position + 1));
    const int start = jmax(0, position / 16) * 16;
    for (int i = 0; i < 16; ++i) {
        const int col = i + start;
        bool active = false;
        if (panel.isKit()) {
            for (int r = 0; r < engine.kits[panel.trackIndex() - 2].size(); ++r)
                active |= engine.kits[panel.trackIndex() - 2].lanes[r].pattern.get(col).enabled;
        } else for (int r = 0; r < panel.bass().voices(); ++r)
            active |= panel.bass().lane(r).get(col).enabled;
        mix(active ? 1u : 0u);
    }
    if (fingerprint != paintState) {
        paintState = fingerprint;
        repaint();
    }
}

void PlayView::paint(Graphics& g) {
    g.fillAll(ink);
    g.setColour(graphite);
    g.fillRoundedRectangle(0, 0, 920, 132, 10);
    g.fillRoundedRectangle(0, 137, 920, 351, 10);
    auto text = [&](String s, int x, int y, int w, Colour colour, float size = 15) {
        g.setFont(FontOptions(size, Font::bold));
        g.setColour(colour);
        ui::drawText(g, s, x, y, w, 24, Justification::centredLeft);
    };
    text("PLAY  +  REC", 18, 19, 152, mint, 19);
    text("MIDI channel", 18, 57, 145, dim);
    text("Quantize", 180, 57, 130, violet);
    text("Key velocity", 334, 57, 150, dim);
    text("Metronome", 520, 57, 150, amber);
    text("Click level", 691, 57, 168, dim);
    const auto& track = engine.tracks[panel.trackIndex()];
    const int position = engine.playing() && !engine.player.counting.load() && track.sounding.load() == track.selected()
        ? track.position.load() : -1;
    const int start = jmax(0, position / 16) * 16;
    const String slot = String(Pattern::label(track.selected()));
    text(ui::trackName(panel.trackIndex()) + "   /   " + slot, 18, 397, 140, mint, 17);
    for (int i = 0; i < 16; ++i) {
        const int col = i + start;
        bool active = false;
        if (panel.isKit()) {
            for (int r = 0; r < engine.kits[panel.trackIndex() - 2].size(); ++r)
                active |= engine.kits[panel.trackIndex() - 2].lanes[r].pattern.get(col).enabled;
        } else for (int r = 0; r < panel.bass().voices(); ++r)
            active |= panel.bass().lane(r).get(col).enabled;
        g.setColour(col == position ? amber : col >= track.steps() ? ink : active ? mint : rim);
        g.fillRoundedRectangle(float(156 + i * 41 + i / 4 * 5), 398, 36, 22, 4);
        g.setColour(col == position || (active && col < track.steps()) ? ink : dim);
        g.setFont(FontOptions(14.f, Font::bold));
        ui::drawText(g, String(col + 1), 156 + i * 41 + i / 4 * 5, 397, 36, 24, Justification::centred);
    }
    text("/ " + String(track.steps()), 850, 397, 54, dim);
    text("Higher on a key or pad plays louder", 18, 446, 280, dim, 14);
    text("From bar", 333, 446, 80, violet);
}
}
