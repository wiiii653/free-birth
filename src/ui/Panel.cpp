#include "Panel.h"
#include <array>
#include <cmath>

namespace fb {
using namespace juce;
namespace {
const Colour base{0xff121417}, surface{0xff202328}, rim{0xff373b42}, ink{0xff090c0e},
             bright{0xfff0f3f5}, dim{0xffa9b1bd}, mint{0xff63ebc1}, amber{0xffffb24f},
             lilac{0xffb7a4ff}, keyFill{0xff343941};

int columnX(int i) { return 116 + 50 * i + 6 * (i / 4); }
String noteName(int n) { return MidiMessage::getMidiNoteName(n, true, true, 4); }

void label(Graphics& g, String text, int x, int y, int w, int h, float size, Colour colour,
           Justification align = Justification::centredLeft) {
    g.setColour(colour);
    g.setFont(FontOptions(size, Font::bold));
    g.drawText(text, x, y, w, h, align);
}

void box(Graphics& g, Rectangle<float> bounds, Colour fill, Colour stroke, float corner = 10) {
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, corner);
    g.setColour(stroke);
    g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1);
}
}

void Panel::Style::drawButtonBackground(Graphics& g, Button& b, const Colour& colour,
                                        bool hover, bool down) {
    const auto fill = down ? colour.darker(0.2f) : hover ? colour.brighter(0.13f) : colour;
    box(g, b.getLocalBounds().toFloat().reduced(1), fill,
        b.hasKeyboardFocus(true) ? bright : fill.brighter(0.12f), 6);
}

void Panel::Style::drawButtonText(Graphics& g, TextButton& b, bool, bool) {
    const auto text = b.getButtonText();
    if (b.getName() == "Scene range") {
        const auto playing = b.getProperties()["playing"].toString();
        if (playing.isEmpty()) {
            g.setColour(b.isEnabled() ? bright : dim);
            g.setFont(FontOptions(12.f, Font::bold));
            g.drawFittedText(text, 4, 0, b.getWidth() - 8, b.getHeight(), Justification::centred, 1);
        } else {
            g.setColour(bright);
            g.setFont(FontOptions(11.f, Font::bold));
            g.drawFittedText(text, 1, 1, b.getWidth() - 2, 15, Justification::centred, 1);
            g.setColour(amber);
            g.setFont(FontOptions(10.f, Font::bold));
            g.drawFittedText(playing, 1, 15, b.getWidth() - 2, 16, Justification::centred, 1);
        }
        return;
    }
    if (b.getName() == "Lock selector") {
        g.setColour(b.isEnabled() ? bright : dim);
        g.setFont(FontOptions(12.f, Font::bold));
        g.drawText(text, 0, 0, b.getWidth(), b.getHeight(), Justification::centred);
        if (bool(b.getProperties()["hiddenLock"])) {
            g.setColour(lilac);
            g.fillEllipse(float(b.getWidth() - 9), 3.f, 5.f, 5.f);
        }
        return;
    }
    if (b.getName() == "Mixer view") {
        g.setColour(b.getToggleState() ? ink : b.isEnabled() ? bright : dim);
        g.setFont(FontOptions(15.f, Font::bold));
        g.drawText(text, 0, 0, b.getWidth(), b.getHeight(), Justification::centred);
        if (bool(b.getProperties()["sendDot"])) {
            g.setColour(lilac);
            g.fillEllipse(float(b.getWidth() - 10), 4.f, 5.f, 5.f);
        }
        return;
    }
    const bool isPlay = text == "Play";
    const bool icon = isPlay || text == "Stop";
    const auto colour = isPlay || b.getToggleState() ? ink : b.isEnabled() ? bright : dim;
    const float x = b.getWidth() * 0.5f - 32, y = b.getHeight() * 0.5f;
    g.setColour(colour);
    if (isPlay) {
        Path p;
        p.addTriangle(x, y - 7, x + 12, y, x, y + 7);
        g.fillPath(p);
    } else if (icon) {
        g.fillRoundedRectangle(x, y - 6, 12, 12, 1.5f);
    }
    label(g, text, icon ? 20 : 0, 0, b.getWidth() - (icon ? 20 : 0), b.getHeight(),
          icon ? 18.f : 15.f, colour, Justification::centred);
}

Font Panel::Style::getComboBoxFont(ComboBox& box) {
    auto font = LookAndFeel_V4::getComboBoxFont(box);
    if (box.getName() != "Duration in 4/4 bars") return font;
    const auto text = box.getText();
    if (text.isEmpty()) return font;
    const float available = float(jmax(1, box.getWidth() - 30));
    const float width = GlyphArrangement::getStringWidth(font, text);
    if (width <= available * 1.17f) return font;
    return font.withHeight(jmax(9.f, font.getHeight() * available / width));
}

Label* Panel::Style::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(FontOptions(s.getName() == "Tempo" ? 23.f : 15.f, Font::bold));
    return l;
}

void Panel::Style::drawRotarySlider(Graphics& g, int x, int y, int w, int h,
                                    float position, float start, float end, Slider& slider) {
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, radius = jmin(w, h) * 0.5f - 5;
    const float angle = start + position * (end - start);
    auto arc = [&](float finish, Colour colour) {
        Path path;
        path.addCentredArc(cx, cy, radius, radius, 0, start, finish, true);
        g.setColour(colour);
        g.strokePath(path, PathStrokeType(3.5f, PathStrokeType::curved, PathStrokeType::rounded));
    };
    arc(end, ink);
    arc(angle, slider.isEnabled() ? slider.findColour(Slider::thumbColourId) : rim);
    const auto face = Rectangle<float>(cx - radius, cy - radius, 2 * radius, 2 * radius).reduced(5);
    g.setGradientFill(ColourGradient(Colour{0xff454b55}, cx, face.getY(), base,
                                     cx, face.getBottom(), false));
    g.fillEllipse(face);
    g.setColour(slider.hasKeyboardFocus(true) ? bright : rim);
    g.drawEllipse(face, 1);
    g.setColour(bright);
    const auto centre = face.getCentre();
    g.drawLine({centre.getPointOnCircumference(radius * 0.32f, angle),
                centre.getPointOnCircumference(radius - 7, angle)}, 2.5f);
}

void Panel::addButton(TextButton& b, Rectangle<int> bounds, Colour on) {
    addAndMakeVisible(b);
    b.setLookAndFeel(&style);
    b.setBounds(bounds);
    b.setColour(TextButton::buttonColourId, &b == &play ? mint : keyFill);
    b.setColour(TextButton::buttonOnColourId, on);
    b.setWantsKeyboardFocus(true);
}

void Panel::addSlider(Slider& s, Rectangle<int> bounds, const String& name,
                      int low, int high, int initial, const String& unit, bool rotary,
                      const String& tooltipText) {
    addAndMakeVisible(s);
    s.setName(name);
    s.setTitle(name);
    s.setTooltip(tooltipText.isNotEmpty() ? tooltipText
        : name + "   " + String(low) + " to " + String(high) + unit
          + ". Type a value or double-click the control to reset.");
    s.setLookAndFeel(&style);
    s.setSliderStyle(rotary ? Slider::RotaryHorizontalVerticalDrag : Slider::LinearHorizontal);
    s.setWantsKeyboardFocus(true);
    s.setColour(Slider::thumbColourId, mint);
    s.setColour(Slider::trackColourId, mint.darker(0.2f));
    s.setColour(Slider::backgroundColourId, ink);
    s.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    s.setColour(Slider::textBoxTextColourId, bright);
    s.setRange(low, high, 1);
    s.setTextBoxStyle(rotary ? Slider::TextBoxBelow : Slider::TextBoxRight,
                      false, rotary ? 90 : unit.isEmpty() ? 52 : 64, 26);
    s.setTextValueSuffix(unit);
    s.setDoubleClickReturnValue(true, initial);
    s.setValue(initial, dontSendNotification);
    s.setBounds(bounds);
}

Panel::Panel(Device& d) : device(d),
    editors{PatternEditor(d.engine.bass[0]), PatternEditor(d.engine.bass[1])} {
    setTitle("FreeBirth groovebox");
    setSize(1260, 726);
    setOpaque(true);
    setWantsKeyboardFocus(true);
    addButton(liveButton, {795, 14, 65, 38}, amber);
    liveButton.setColour(TextButton::buttonColourId, Colour{0xff815126});
    liveButton.setTooltip("Launch patterns, record a song and edit groove (L)");
    liveButton.onClick = [this] { showLive(!live->isVisible()); };
    settings.setButtonText("Audio");
    addButton(settings, {862, 14, 78, 38}, mint);
    addButton(play, {36, 83, 106, 48}, mint);
    addButton(stop, {147, 83, 100, 48}, mint);
    addButton(monitor, {470, 77, 85, 29}, amber);
    addButton(keysButton, {470, 108, 85, 32}, mint);
    keysButton.setColour(TextButton::buttonColourId, Colour{0xff246457});
    keysButton.setTooltip("Play notes and record patterns (R)");
    keysButton.onClick = [this] { showPlaying(!playingView->isVisible()); };
    addButton(mute, {846, 88, 78, 38}, amber);
    mute.setClickingTogglesState(true);
    monitor.setClickingTogglesState(true);
    play.onClick = [this] { if (device.ready() && !device.engine.midiIn.external()) device.engine.play(); };
    stop.onClick = [this] { sampler->cancelPreview(); device.engine.stop(); live->finish(); };
    mute.onClick = [this] { device.engine.mute(mute.getToggleState()); };
    monitor.onClick = [this] { device.engine.monitor(monitor.getToggleState()); repaint(); };
    settings.onClick = [this] { showSettings(); };
    play.setTooltip("Start playback. Space toggles transport.");
    stop.setTooltip("Stop and rewind to step 01.");
    mute.setTooltip("Silence the output without stopping the clock (M).");
    monitor.setTooltip("Replace the mix with a 440 Hz reference tone. Press again to return.");
    addSlider(tempo, {262, 87, 144, 40}, "Tempo", Clock::minBpm, Clock::maxBpm,
              Engine::defaultTempo, "");
    tempo.onValueChange = [this] { device.engine.setTempo(roundToInt(tempo.getValue())); };
    addSlider(gain, {578, 101, 250, 32}, "Master gain", Engine::minGain, Engine::maxGain,
              Engine::defaultGain, " dB");
    gain.onValueChange = [this] { device.engine.setGain(roundToInt(gain.getValue())); };
    addButton(help, {767, 685, 83, 27}, mint);
    help.setTooltip("Keyboard shortcuts and audio diagnostics (F1)");
    help.onClick = [this] { showGuide(); };
    addButton(license, {852, 685, 85, 27}, mint);
    license.onClick = [] {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon, "FreeBirth " FREEBIRTH_VERSION,
            "Copyright (c) 2026 Ognjen. Original FreeBirth source is MIT licensed.\n\n"
            "This application includes JUCE and is distributed under GNU AGPL version 3, "
            "without warranty. You may redistribute and modify it under those terms. "
            "See AGPL-3.0.txt, NOTICE.md and the source directory in the download.\n\n"
            "https://github.com/wiiii653/free-birth");
    };
    setupVoice();
    setupPattern();
    addButton(sampleButton, {163, 168, 139, 33}, mint);
    sampleButton.setColour(TextButton::buttonColourId, Colour{0xff246457});
    sampleButton.setTooltip("Browse, edit and save one-shot samples (B)");
    sampleButton.onClick = [this] { showSampler(true); };
    addButton(rollButton, {332, 168, 139, 33}, mint);
    rollButton.setColour(TextButton::buttonColourId, Colour{0xff246457});
    rollButton.setTooltip("Edit notes in the piano roll (P)");
    rollButton.onClick = [this] { showRoll(true); };
    addButton(polyButton,{478,168,127,33},lilac);
    polyButton.setTooltip("Enable four independent voices. Mono keeps the other voices stored.");
    polyButton.onClick = [this] { togglePoly(); };
    setupTracks();
    setupWorkspace();
    setupStepTools();
    setupRecovery();
    timerCallback();
    Desktop::getInstance().addFocusChangeListener(this);
    startTimerHz(30);
}

void Panel::setupTracks() {
    const char* labels[]{"Acid A", "Acid B", "Drum 08", "Drum 09"};
    for (int i = 0; i < 4; ++i) {
        auto& tab = tabs[i];
        auto& button = trackMutes[i];
        const int x = 225 + i * 143;
        addButton(tab, {x, 14, 99, 38}, mint);
        addButton(button, {x + 101, 14, 34, 38}, amber);
        tab.setButtonText(labels[i]);
        button.setButtonText("M");
        button.setTitle("Mute " + tab.getButtonText());
        button.setTooltip(button.getTitle() + " without stopping the track.");
        button.setClickingTogglesState(true);
        tab.onClick = [this, i] { selectTrack(i); };
        button.onClick = [this, i] {
            device.engine.tracks[i].muted.store(trackMutes[i].getToggleState());
        };
    }
    for (int i = 0; i < 2; ++i) {
        grids[i] = std::make_unique<DrumGrid>(device.engine.kits[i]);
        auto& g = *grids[i];
        addChildComponent(g);
        g.setLookAndFeel(&style);
        g.setBounds(20, 205, 920, 438);
        g.changed = [this] { updateHistory(); syncPages(); syncStepTools(); };
    }
    addSlider(length, {753, 168, 169, 32}, "Track length", 1, Pattern::capacity, 16, "");
    length.onValueChange = [this] {
        device.engine.tracks[track].setLength(roundToInt(length.getValue()));
        refreshEditor();
    };
    selectTrack(0);
}

void Panel::togglePoly() {
    if (isKit() || playingView->inTake()) return;
    device.engine.player.cancel();
    bass().toggle();
    syncPoly();
    syncWorkspace();
    if (roll->isVisible()) roll->sync();
    if (playingView->isVisible()) playingView->sync();
    refreshEditor();
}

void Panel::syncPoly() {
    polyButton.setVisible(!isKit());
    if (isKit()) return;
    const bool expanded = bass().voices() > 1;
    polyButton.setToggleState(expanded,dontSendNotification);
    polyButton.setButtonText(expanded ? "Poly   /   4" : "Mono");
}

void Panel::selectTrack(int i, bool stay) {
    const bool rolling = roll && roll->isVisible() && i < 2;
    const bool sampling = sampler && sampler->isVisible() && i >= 2;
    const bool editingSound = sound && sound->isVisible() && i < 2;
    const bool editingChip = chip && chip->isVisible();
    const bool playing = playingView && playingView->isVisible();
    if (playing) playingView->finish();
    if (!stay && !rolling && !sampling && !editingSound && !editingChip && !playing) showEffects(false);
    editor().endDrag();
    if (!isKit())
        selections[track] = selected;
    track = i;
    patternPage = device.engine.tracks[track].selected() / Pattern::pageSize;
    group = -1;
    for (int j = 0; j < 4; ++j)
        tabs[j].setToggleState(track == j, dontSendNotification);
    for (int j = 0; j < 2; ++j)
        grids[j]->setVisible(track == j + 2);
    for (auto& knob : knobs)
        knob.setVisible(!isKit());
    for (auto& c : columns)
        for (auto* b : {&c.pitch, &c.on, &c.accent, &c.slide})
            b->setVisible(!isKit());
    for (auto* s : {&note, &gate, &velocity})
        s->setVisible(!isKit());
    syncPoly();
    rollButton.setVisible(!isKit());
    sampleButton.setVisible(isKit());
    saw.setVisible(!isKit());
    square.setVisible(!isKit());
    if (isKit()) {
        undo.setBounds(314, 169, 68, 30);
        redo.setBounds(385, 169, 68, 30);
        clear.setBounds(456, 169, 70, 30);
        restore.setBounds(529, 169, 79, 30);
    } else {
        undo.setBounds(314, 363, 74, 30);
        redo.setBounds(391, 363, 74, 30);
        clear.setBounds(480, 363, 76, 30);
        restore.setBounds(559, 363, 84, 30);
    }
    length.setValue(device.engine.tracks[track].steps(), dontSendNotification);
    clear.setTooltip(isKit() ? "Clear the selected drum row." : "Clear voice one. Use the piano roll to edit the other voices.");
    restore.setTooltip(isKit() ? "Restore the starter rhythm for this drum." : "Restore this starter bassline.");
    if (!isKit()) {
        selected = selections[track];
        syncVoice();
    }
    syncWorkspace();
    refreshEditor();
    if (rolling) roll->sync();
    if (sampling) sampler->sync(grid().selectedRow());
    if (editingSound) sound->sync();
    if (editingChip) chip->sync();
    if (playing) playingView->sync();
    if (live && live->isVisible()) live->poll();
}

void Panel::refreshEditor() {
    if (isKit())
        grid().refresh();
    else
        selectStep(selected);
    repaint();
}

void Panel::syncVoice() {
    if (isKit()) return;
    const auto patch = bass().synth.read();
    const auto chips = bass().chip.read().values;
    const bool chipIgnored = chips[chip::on] != 0 && chips[chip::filter] == 0;
    for (int j = 0; j < acid::square; ++j) {
        const auto& spec = acid::ranges[j];
        const bool matters = j == acid::cutoff || j == acid::resonance || j == acid::depth
                             || j == acid::drive;
        knobs[j].setTooltip(matters && chipIgnored
            ? String(spec.name) + " has no effect while the chip source is on with Filter off. "
              + String(spec.low) + " to " + String(spec.high) + spec.unit
              + ". Type a value or double-click to reset."
            : String(spec.name) + "   " + String(spec.low) + " to " + String(spec.high) + spec.unit
              + ". Type a value or double-click the control to reset.");
    }
    repaint(20, 320, 900, 20);
    for (int j = 0; j < acid::square; ++j)
        knobs[j].setValue(patch[j], dontSendNotification);
    saw.setToggleState(!patch[acid::square], dontSendNotification);
    square.setToggleState(patch[acid::square] != 0, dontSendNotification);
    square.setButtonText(patch[acid::width] == 50 ? "Square" : "Pulse");
}

void Panel::setupVoice() {
    addButton(saw, {156, 169, 74, 32}, mint);
    addButton(square, {233, 169, 84, 32}, mint);
    saw.setToggleState(true, dontSendNotification);
    for (auto* b : {&saw, &square}) {
        b->setTooltip("Select the oscillator waveform.");
        b->onClick = [this, b] {
            if (isKit()) return;
            const bool pulse = b == &square;
            saw.setToggleState(!pulse, dontSendNotification);
            square.setToggleState(pulse, dontSendNotification);
            bass().synth.set(acid::square, pulse);
        };
    }
    for (int i = 0; i < acid::square; ++i) {
        const auto& spec = acid::ranges[i];
        auto& knob = knobs[i];
        addSlider(knob, {34 + i * 100, 228, 92, 102}, spec.name,
                  spec.low, spec.high, spec.initial, spec.unit, true);
        if (i == acid::cutoff || i == acid::decay || i == acid::slideTime)
            knob.setSkewFactorFromMidPoint(spec.initial * 2);
        knob.onValueChange = [this, i] {
            if (isKit()) return;
            bass().synth.set(acid::Param(i), roundToInt(knobs[i].getValue()));
        };
    }
}

void Panel::updateHistory() {
    undo.setEnabled(editor().canUndo());
    redo.setEnabled(editor().canRedo());
}

void Panel::setupPattern() {
    addButton(undo, {314, 363, 74, 30}, mint);
    addButton(redo, {391, 363, 74, 30}, mint);
    addButton(clear, {480, 363, 76, 30}, mint);
    addButton(restore, {559, 363, 84, 30}, mint);
    undo.setTooltip("Undo the last pattern edit (Ctrl/Cmd + Z).");
    redo.setTooltip("Redo a pattern edit (Ctrl/Cmd + Shift + Z).");
    clear.setTooltip("Reset this pattern row to rests. Undo restores your pattern.");
    restore.setTooltip("Load the starter pattern. Keep current synth settings.");
    undo.onClick = [this] { editor().undo(); refreshEditor(); };
    redo.onClick = [this] { editor().redo(); refreshEditor(); };
    clear.onClick = [this] { editor().clear(); refreshEditor(); };
    restore.onClick = [this] { editor().restore(); refreshEditor(); };
    for (int i = 0; i < Clock::steps; ++i) {
        const int x = columnX(i);
        auto& c = columns[i];
        addButton(c.pitch, {x, 422, 46, 38}, mint);
        addButton(c.on, {x, 463, 46, 24}, mint);
        addButton(c.accent, {x, 490, 46, 24}, amber);
        addButton(c.slide, {x, 517, 46, 24}, lilac);
        const auto id = "Page column " + String(i + 1);
        c.pitch.setTooltip(id + " - select to edit pitch, velocity and gate.");
        c.on.setTooltip(id + " - play or rest (G).");
        c.accent.setTooltip(id + " - accent (A).");
        c.slide.setTooltip(id + " - hold into the next step (S).");
        for (auto* b : {&c.pitch, &c.on, &c.accent, &c.slide}) {
            b->setTitle(b->getTooltip());
            b->onClick = [this, i, b] {
                if (isKit()) return;
                auto& col = columns[i];
                auto step = bass().pattern.get(page() * Clock::steps + i);
                if (b == &col.on) step.enabled = !step.enabled;
                if (b == &col.accent) step.accent = !step.accent;
                if (b == &col.slide) step.slide = !step.slide;
                selectStep(page() * Clock::steps + i);
                if (b != &col.pitch)
                    editStep(step);
            };
        }
    }
    addSlider(note, {160, 593, 236, 36}, "MIDI note", Pattern::minNote, Pattern::maxNote, 36, "");
    addSlider(velocity, {420, 593, 232, 36}, "Velocity", 1, 127, 100, "");
    addSlider(gate, {676, 593, 240, 36}, "Gate", 1, 100, 60, "%");
    for (auto* s : {&note, &velocity, &gate}) {
        s->onDragStart = [this] { editor().beginDrag(); };
        s->onDragEnd = [this] { editor().endDrag(); };
        s->onValueChange = [this, s] {
            if (isKit()) return;
            auto step = bass().pattern.get(selected);
            const auto value = roundToInt(s->getValue());
            if (s == &note) step.note = value;
            if (s == &velocity) step.velocity = value;
            if (s == &gate) step.gate = value;
            editor().edit(selected, step);
            updateHistory();
            columns[selected % Clock::steps].pitch.setButtonText(noteName(step.note));
            repaint();
        };
    }
    selectStep(0);
}

void Panel::selectStep(int i) {
    updateHistory();
    selected = i;
    syncPages();
    syncStepTools();
    const auto step = bass().pattern.get(i);
    note.setValue(step.note, dontSendNotification);
    velocity.setValue(step.velocity, dontSendNotification);
    gate.setValue(step.gate, dontSendNotification);
    for (int j = 0; j < Clock::steps; ++j) {
        auto& c = columns[j];
        const int index = page() * Clock::steps + j;
        const auto data = bass().pattern.get(index);
        for (auto* b : {&c.pitch, &c.on, &c.accent, &c.slide})
            b->setAlpha(index < device.engine.tracks[track].steps() ? 1.f : 0.4f);
        const auto prefix = tabs[track].getButtonText() + " step " + String(index + 1) + ", ";
        c.pitch.setTitle(prefix + noteName(data.note) + (data.customized() ? ", custom settings" : "")
                         + (index < device.engine.tracks[track].steps() ? "" : ", outside loop"));
        c.on.setTitle(prefix + (data.enabled ? "on" : "rest"));
        c.accent.setTitle(prefix + (data.accent ? "accent on" : "accent off"));
        c.slide.setTitle(prefix + (data.slide ? "slide on" : "slide off"));
        c.on.setButtonText(data.enabled ? "On" : "");
        c.accent.setButtonText(data.accent ? "A" : "");
        c.slide.setButtonText(data.slide ? "S" : "");
        c.pitch.setButtonText(noteName(data.note));
        c.pitch.setToggleState(index == i, dontSendNotification);
        c.on.setToggleState(data.enabled, dontSendNotification);
        c.accent.setToggleState(data.accent, dontSendNotification);
        c.slide.setToggleState(data.slide, dontSendNotification);
    }
    repaint();
}

void Panel::editStep(Step step) {
    editor().edit(selected, step);
    selectStep(selected);
}

Panel::~Panel() {
    Desktop::getInstance().removeFocusChangeListener(this);
    stopTimer();
    roll.reset();
    sampler.reset();
    playingView.reset();
    sound.reset();
    live.reset();
    timelineView.reset();
    if (recovery != File{}) recoveryLock.exit();
    cancel.store(true);
    if (worker.joinable()) worker.join();
    chooser.reset();
    if (dialog != nullptr)
        delete dialog.getComponent();
    for (Component* c : getChildren())
        c->setLookAndFeel(nullptr);
}

void Panel::togglePlayback() {
    sampler->cancelPreview();
    if (device.engine.playing() || device.engine.midiIn.external()) {
        device.engine.stop();
        live->finish();
    }
    else if (device.ready())
        device.engine.play();
}

bool Panel::keyPressed(const KeyPress& key) {
    if (key.isKeyCode(KeyPress::F1Key)) {
        // Finish dispatch before closing the slider's modal text editor.
        MessageManager::callAsync([safe = SafePointer<Panel>(this)] {
            if (!safe) return;
            auto* focus = Component::getCurrentlyFocusedComponent();
            if (focus && safe->isParentOf(focus))
                if (auto* slider = focus->findParentComponentOfClass<Slider>())
                    slider->hideTextBox(false);
            if (safe) safe->showGuide();
        });
        return true;
    }
    if (dynamic_cast<TextEditor*>(Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;
    if (key.isKeyCode(KeyPress::F6Key)) { jump(key.getModifiers().isShiftDown()); return true; }
    if (auto* slider = dynamic_cast<Slider*>(Component::getCurrentlyFocusedComponent())) {
        if (key == KeyPress::returnKey && slider->isTextBoxEditable()) {
            slider->showTextBox();
            return true;
        }
        if (key == KeyPress::backspaceKey && slider->isDoubleClickReturnEnabled()) {
            slider->setValue(slider->getDoubleClickReturnValue(), sendNotificationSync);
            return true;
        }
    }
    const auto letter = CharacterFunctions::toUpperCase(juce_wchar(key.getKeyCode()));
    if (ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        return false;
    if (roll->isVisible() && roll->shortcut(key)) return true;
    if (key.getModifiers().isCommandDown() && letter == 'Z') {
        if (sampler->isVisible() && !key.getModifiers().isAltDown()) {
            sampler->history(key.getModifiers().isShiftDown());
            return true;
        }
        if (playingView->inTake()) playingView->finish();
        if (playingView->isVisible() && !key.getModifiers().isAltDown()) {
            playingView->history(key.getModifiers().isShiftDown());
            return true;
        }
        if (sound->isVisible() || chip->isVisible() || timelineView->isVisible()
            || key.getModifiers().isAltDown()) {
            live->finish();
            timelineView->history(key.getModifiers().isShiftDown());
            if (chip && chip->isVisible()) chip->sync();
            return true;
        }
        if (performance->isVisible()) {
            performance->history(key.getModifiers().isShiftDown());
            return true;
        }
        if (key.getModifiers().isShiftDown()) editor().redo();
        else editor().undo();
        refreshEditor();
        if (live->isVisible()) live->sync();
        return true;
    }
    if (key.getModifiers().isCommandDown()) {
        if (letter == 'O') open.triggerClick();
        else if (letter == 'S') (key.getModifiers().isShiftDown() ? saveAs : save).triggerClick();
        else if (letter == 'N') empty.triggerClick();
        else if (letter == 'E') bounce.triggerClick();
        else return false;
        return true;
    }
    if (key.getModifiers().isAnyModifierKeyDown())
        return false;
    if (playingView->isVisible() && playingView->shortcut(int(letter))) return true;
    if (key == KeyPress::spaceKey)
        togglePlayback();
    else if (letter == 'P' || (key == KeyPress::escapeKey && roll->isVisible()))
        showRoll(!roll->isVisible());
    else if ((letter == 'B' && !live->isVisible() && !playingView->isVisible())
             || (key == KeyPress::escapeKey && sampler->isVisible())) showSampler(!sampler->isVisible());
    else if (letter == 'R' || (key == KeyPress::escapeKey && playingView->isVisible()))
        showPlaying(!playingView->isVisible());
    else if (letter == 'V' || (key == KeyPress::escapeKey && sound->isVisible()))
        showSound(!sound->isVisible());
    else if (letter == 'C' || (key == KeyPress::escapeKey && chip->isVisible()))
        showChip(!chip->isVisible());
    else if (letter == 'L' || (key == KeyPress::escapeKey && live->isVisible()))
        showLive(!live->isVisible());
    else if (letter == 'T' || (key == KeyPress::escapeKey && timelineView->isVisible()))
        showTimeline(!timelineView->isVisible());
    else if (letter == 'F' || (key == KeyPress::escapeKey && performance->isVisible()))
        showEffects(!performance->isVisible());
    else if (letter == 'M')
        mute.triggerClick();
    else if (live->isVisible()) return live->shortcut(key);
    else if (timelineView->isVisible() && (key == KeyPress::pageUpKey || key == KeyPress::pageDownKey)) {
        timelineView->changeRange(key == KeyPress::pageUpKey ? -1 : 1);
        return true;
    }
    else if (key.isKeyCode(',') || key.isKeyCode('.')) {
        if (roll->isVisible() || sampler->isVisible() || playingView->isVisible()
            || sound->isVisible() || chip->isVisible() || performance->isVisible()
            || timelineView->isVisible()) return false;
        changePatternPage(key.isKeyCode(',') ? -1 : 1);
        return true;
    }
    else if (letter >= '1' && letter <= '4')
        selectTrack(int(letter - '1'));
    else if (roll->isVisible() || sampler->isVisible() || playingView->isVisible()
             || sound->isVisible() || chip->isVisible() || performance->isVisible()
             || timelineView->isVisible()) return false;
    else if (isKit()) {
        if (letter == 'A' || letter == 'G') grid().toggle(letter == 'A');
        else if (key == KeyPress::upKey || key == KeyPress::downKey) {
            grid().moveRow(key == KeyPress::upKey ? -1 : 1);
            grid().focusHit();
        }
        else if (key.isKeyCode('[') || key.isKeyCode(']')) { grid().moveStep(key.isKeyCode('[') ? -1 : 1); grid().focusHit(); }
        else return false;
    } else if (letter == 'Z' || letter == 'X') {
        auto step = bass().pattern.get(selected);
        step.note = jlimit(Pattern::minNote, Pattern::maxNote, step.note + (letter == 'X' ? 1 : -1));
        editStep(step);
    } else if (letter == 'A' || letter == 'S' || letter == 'G') {
        auto step = bass().pattern.get(selected);
        if (letter == 'A') step.accent = !step.accent;
        if (letter == 'S') step.slide = !step.slide;
        if (letter == 'G') step.enabled = !step.enabled;
        editStep(step);
    } else if (key.isKeyCode('[') || key.isKeyCode(']'))
        selectStep((selected + (key.isKeyCode('[') ? Pattern::capacity - 1 : 1)) % Pattern::capacity);
    else
        return false;
    return true;
}

bool Panel::keyStateChanged(bool down) {
    if (!down && playingView && playingView->isVisible()) playingView->checkKeys();
    return false;
}

void Panel::showSettings() {
    if (dialog != nullptr) {
        dialog->setVisible(true);
        dialog->toFront(true);
        return;
    }
    DialogWindow::LaunchOptions options;
    auto* selector = new AudioDeviceSelectorComponent(device.manager, 0, 0, 1, 2,
                                                       false, false, false, false);
    selector->setSize(510, 340);
    options.content.setOwned(selector);
    options.dialogTitle = "Audio setup";
    options.dialogBackgroundColour = surface;
    options.componentToCentreAround = this;
    options.resizable = false;
    dialog = options.launchAsync();
}

void Panel::timerCallback() {
    playingView->poll();
    live->poll();
    timelineView->poll();
    sampler->poll();
    if (roll->isVisible()) roll->poll();
    if (sound->isVisible()) sound->poll();
    if (chip && chip->isVisible()) chip->poll();
    pollWorkspace();
    if (performance->isVisible()) performance->poll();
    const bool ready = device.ready();
    play.setEnabled(ready && !device.engine.midiIn.external());
    tempo.setEnabled(!device.engine.midiIn.external());
    if (device.updateStatus(status)) {
        settings.setTooltip(status + "\nChoose output device, sample rate and buffer size.");
        repaint(20, 681, 500, 35);
    }
    if (isKit()) {
        const auto& t = device.engine.tracks[track];
        grid().setPosition(device.engine.playing() && t.sounding.load() == t.selected() ? t.position.load() : -1, t.steps());
    }
    meter = ready ? jmax(device.engine.takePeak(), meter * 0.85f) : 0.f;
    if (meter < 0.00001f)
        meter = 0;
    repaint(580, 80, 252, 19);
    if (!isKit())
        repaint(116, 356, 818, 66);
}

void Panel::paint(Graphics& g) {
    const bool running = device.engine.playing();
    const auto& current = device.engine.tracks[track];
    const int step = !running ? 0 : current.sounding.load() == current.selected() ? current.position.load() : -1;
    g.fillAll(base);
    paintWorkspace(g);
    for (int i = 0; i < 5; ++i) {
        const float h = std::array{12.f, 24.f, 34.f, 20.f, 10.f}[i];
        g.setColour(mint);
        g.fillRoundedRectangle(26.f + 7 * i, 39 - h / 2, 4.f, h, 2.f);
    }
    label(g, "FreeBirth", 70, 18, 188, 42, 30, bright);
    label(g, status, 24, 682, 320, 34, 14, device.ready() ? dim : amber);
    label(g, "Vibecoded by Ognjen. December 2026.", 345, 682, 265, 34, 14, dim, Justification::centred);
    label(g, FREEBIRTH_VERSION "  /  AGPLv3", 611, 682, 143, 34, 14, dim, Justification::centredRight);
    if (roll->isVisible()) {
        label(g, "Drag notes or resize at the right edge. Shift selects. J / K switch voices. Right-click erases.", 24, 653, 676, 32, 15, dim);
    } else if (sampler->isVisible()) {
        label(g, "Drop a WAV on a pad. Drag the trim markers. Scroll the waveform to pan. B returns to steps.", 24, 653, 676, 32, 15, dim);
    } else if (playingView->isVisible()) {
        label(g, "1-4 choose track. Play the marked letters. Backspace stops all notes. R returns to steps.", 24, 653, 676, 32, 15, dim);
    } else if (sound->isVisible()) {
        label(g, "Raise the mix for each effect to hear it. Pulse width needs Pulse. V returns to steps.", 24, 653, 676, 32, 15, dim);
    } else if (chip->isVisible()) {
        label(g, "Crunch shapes each track before its fader. Stems include it. C or Esc returns to steps.", 24, 653, 676, 32, 15, dim);
    } else if (live->isVisible()) {
        label(g, "1-4 select track     A-D launch     [ ] step     Up / Down drum row     L return to editor", 24, 653, 676, 32, 15, dim);
    } else if (timelineView->isVisible()) {
        label(g, "Drag scenes to reorder. MIDI channels swap when occupied. Negative offsets send earlier.", 24, 653, 676, 32, 15, dim);
    } else if (performance->isVisible()) {
        label(g, "Master FX    /    Select a parameter below its knob to edit the 16-step automation lane.", 24, 653, 676, 32, 15, dim);
    } else {
        const char* names[]{"Chance", "Ratchet"};
        for (int i = 0; i < 2; ++i)
            label(g, names[i], 24 + 172 * i, 652, 68, 32, 14, dim);
    }
    box(g, {20, 66, 920, 82}, surface, rim);
    label(g, "BPM", 410, 88, 48, 38, 14, dim);
    const float db = Decibels::gainToDecibels(meter);
    for (int i = 0; i < 30; ++i) {
        g.setColour(db >= -65 + i * 2.1f ? mint : ink);
        g.fillRoundedRectangle(586 + i * 8.f, 85, 6, 9, 1);
    }

    box(g, {20, 160, 920, isKit() ? 488.f : 182.f}, surface, rim);
    label(g, "Length", 683, 169, 70, 32, 15, dim);
    if (isKit()) {
        label(g, track == 2 ? "DRUM / 08" : "DRUM / 09", 40, 169, 120, 32, 18, mint);
        return;
    }
    label(g, track == 0 ? "ACID   /   A" : "ACID   /   B", 40, 169, 106, 32, 18, mint);
    if (monitor.getToggleState())
        label(g, "440 Hz", 610, 170, 64, 30, 15, amber, Justification::centred);
    for (int i = 0; i < acid::square; ++i)
        label(g, acid::ranges[i].name, 32 + 100 * i, 205, 96, 24, 15, dim, Justification::centred);
    const auto chipVoice = bass().chip.read().values;
    if (chipVoice[chip::on] != 0 && chipVoice[chip::filter] == 0) {
        g.setColour(amber);
        g.setFont(FontOptions(12.f, Font::bold));
        g.drawText("Chip on, Filter off: Cutoff, Resonance, Env mod and Drive have no effect.",
                   34, 322, 880, 16, Justification::centredLeft);
    }

    box(g, {20, 354, 920, 294}, surface, rim);
    label(g, bass().voices() > 1 ? "VOICE 1" : "PATTERN", 40, 364, 95, 30, 17, bright);
    constexpr const char* divisions[]{"1/16", "1/8", "1/16T", "1/32"};
    label(g, String(current.steps()) + " steps   /   " + divisions[jlimit(0, 3, current.resolution.load())], 142, 364, 210, 30, 15, dim);
    label(g, running ? "Playing" : "Stopped", 700, 364, 115, 30, 15, running ? mint : dim, Justification::centredRight);
    label(g, step < 0 ? String("--") : String(step + 1).paddedLeft('0', 2), 820, 360, 50, 38, 25, amber, Justification::centredRight);
    label(g, "/ " + String(current.steps()), 877, 364, 50, 30, 18, dim);
    label(g, "Note", 40, 422, 70, 38, 15, dim);
    label(g, "On", 40, 463, 70, 24, 15, mint);
    label(g, "Accent", 40, 490, 70, 24, 15, amber);
    label(g, "Slide", 40, 517, 70, 24, 15, lilac);
    for (int i = 0; i < Clock::steps; ++i) {
        const int x = columnX(i);
        if (bass().pattern.get(page() * Clock::steps + i).customized()) {
            g.setColour(lilac);
            g.fillRoundedRectangle(float(x + 11), 419, 24, 3, 1);
        }
        if (running && page() * Clock::steps + i == step)
            box(g, {float(x + 2), 396, 42, 23}, amber, amber, 4);
        label(g, String(page() * Clock::steps + i + 1).paddedLeft('0', 2), x, 396, 46, 23, 15,
              running && page() * Clock::steps + i == step ? ink : i % 4 == 0 ? bright : dim, Justification::centred);
    }
    g.setColour(rim);
    g.drawHorizontalLine(555, 40, 920);
    label(g, "STEP  " + String(selected + 1).paddedLeft('0', 2), 42, 569, 100, 24, 15, dim);
    label(g, noteName(roundToInt(note.getValue())), 42, 594, 110, 32, 26, mint);
    label(g, "MIDI note", 166, 569, 200, 24, 15, dim);
    label(g, "Velocity", 426, 569, 200, 24, 15, dim);
    label(g, "Gate", 682, 569, 200, 24, 15, dim);
}
}
