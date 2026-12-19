#include "Panel.h"
#include "sequencer/Harmony.h"
#include <algorithm>
#include <vector>

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, violet{0xffb7a4ff}, graphite{0xff202328},
    dim{0xffbac4cd}, bright{0xfff0f3f5}, rim{0xff414853}, ink{0xff101316};
constexpr int left = 80, width = 800, top = 24, rows = 16, height = 13, lane = top + rows * height;
constexpr int baseline = lane + 43;
const Colour colours[]{mint,Colour{0xff77caff},Colour{0xffffbb72},Colour{0xffed91c3}};
constexpr const char* names[]{"Velocity", "End gate", "Chance", "Shift", "Ratchets"};
String noteName(int n) { return MidiMessage::getMidiNoteName(n, true, true, 4); }
int yOf(int n, int bottom) { return lane - (n - bottom + 1) * height; }
int low(int n) { return std::clamp(n, Pattern::minNote, Pattern::maxNote - rows + 1); }
}

void Panel::showRoll(bool visible) {
    if (!roll || visible == roll->isVisible()) return;
    if (visible) {
        showEffects(false);
        showChip(false);
        if (isKit()) selectTrack(0, true);
        transportPanel().setMonitor(false);
    } else roll->leave();
    transportPanel().setMonitorEnabled(!visible);
    if (visible) startView(*roll);
    coverEditor(visible);
    if (!visible) endView(*roll, voiceUi->rollOpener());
    roll->setVisible(visible);
    if (visible) {
        roll->toFront(false);
        raiseSidePanel();
        roll->sync();
    } else refreshEditor();
    footerPanel().setHint(visible ? "Drag notes or resize at the right edge. Shift selects. J / K switch voices. Right-click erases." : String());
    viewChanged(*roll, visible, &voiceUi->rollOpener());
    if (visible && !sidePanelOpen) roll->focusEditor();
    repaint();
}

RollView::RollView(Panel& parent) : panel(parent) {
    setTitle("Piano roll");
    for (auto* toggle : {&poly, &accent, &slide}) toggle->setToggleable(true);
    setOpaque(true);
    addAndMakeVisible(grid);
    grid.setBounds(12, 86, 896, baseline+5);
    grid.setWantsKeyboardFocus(true);
    grid.setTitle("Piano roll grid");
    grid.setDescription("Brackets navigate. Q toggles selection. G clears selection. Enter draws. "
                        "Arrows move. Shift and left or right resize. Delete erases.");
    auto button = [&](TextButton& b, int x, int y, int w, String title, String help, Colour c = mint) {
        b.setButtonText(title);
        ui::addButton(panel.style(), *this, b, {x, y,w,30}, c);
        addAndMakeVisible(b);
        b.setName(help);
        b.setTitle(title);
        b.setTooltip(help);
    };
    auto combo = [&](ComboBox& b, int x, int y, int w, String title, int id) {
        addAndMakeVisible(b);
        b.setBounds(x,y,w,30);
        b.setName(title);
        b.setTitle(title);
        b.setTooltip(title);
        b.setColour(ComboBox::backgroundColourId, ink);
        b.setSelectedId(id, dontSendNotification);
    };
    root.addItemList({"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"},1);
    scale.addItemList({"Chromatic","Major","Minor","Dorian","Minor pent."},1);
    for (int n : {16,32,64}) zoom.addItem(String(n) + " wide",n);
    for (int i = 1; i <= 64; ++i) length.addItem(String(i) + (i == 1 ? " step" : " steps"),i);
    combo(root,136,10,61,"Scale root",1);
    combo(scale,201,10,123,"Highlight scale and constrain new notes",1);
    combo(zoom,488,10,100,"Visible steps",16);
    combo(length,781,446,124,"Pattern length in steps",16);
    root.onChange = scale.onChange = [this] { grid.repaint(); };
    zoom.onChange = [this] { focus(cursor,pencil); update(); };
    length.onChange = [this] {
        panel.engine().tracks[panel.trackIndex()].setLength(length.getSelectedId());
        panel.trackControls().setLengthValue(length.getSelectedId());
        sync();
    };
    button(tune,328,10,68,"Snap","Snap selected pitches to the closest scale tones");
    button(ghost,404,10,76,"Ghost","Show the other acid track's selected pattern",violet);
    button(follow,592,10,76,"Follow","Follow the playhead across pages",amber);
    button(undo,682,10,66,"Undo","Undo this pattern's last edit");
    button(redo,752,10,66,"Redo","Redo this pattern's last edit");
    button(close,826,10,80,"Back","Return to steps (P or Escape)");
    ghost.setClickingTogglesState(true);
    ghost.onClick = [this] { grid.repaint(); };
    follow.setClickingTogglesState(true);
    tune.onClick = [this] { data.tune(key(),mode()); publish(); };
    undo.onClick = [this] { history(false); };
    redo.onClick = [this] { history(true); };
    close.onClick = [this] { panel.showRoll(false); };
    button(poly,12,48,107,"Mono","Toggle four-voice mode. Mono keeps voices two to four stored.",violet);
    poly.onClick = [this] {
        const auto mask = data.selected;
        const int previous = voice;
        panel.togglePoly();
        if (previous == voice) { data.selected = mask; update(); }
    };
    for (int i = 0; i < Poly::count; ++i) {
        button(voices[i],129+80*i,48,76,"Voice " + String(i+1),
               "Edit voice " + String(i+1) + " (J / K to cycle)",colours[i]);
        voices[i].setChoice();
        voices[i].onClick = [this,i] { selectVoice(i); focusEditor(); };
    }
    for (auto& chord : Harmony::shapes) shape.addItem(chord.name,shape.getNumItems()+1);
    combo(shape,459,48,156,"Chord shape above selected notes",2);
    inversion.addItemList({"Root","1st inv.","2nd inv."},1);
    combo(inversion,620,48,115,"Chord inversion",1);
    shape.onChange = [this] {
        const bool available = shape.getSelectedId() <= 9;
        if (!available) inversion.setSelectedId(1,dontSendNotification);
        inversion.setEnabled(available);
    };
    button(build,741,48,165,"Build chord","Harmonize selected notes in free voices. Enables Poly.",mint);
    build.setColour(TextButton::buttonColourId,Colour{0xff246457});
    build.onClick = [this] { harmonize(); };
    button(down,12,86,39,"-8","Scroll down one octave");
    button(up,52,86,39,"+8","Scroll up one octave");
    down.setTitle("Scroll down an octave");
    up.setTitle("Scroll up an octave");
    poly.setTitle("Piano roll polyphony");
    down.setSize(39,23);
    up.setSize(39,23);
    down.onClick = [this] { bottom = low(bottom - 12); grid.repaint(); };
    up.onClick = [this] { bottom = low(bottom + 12); grid.repaint(); };
    button(all,12,380,54,"All","Select the active phrase (Ctrl/Cmd+A)");
    button(copy,70,380,66,"Copy","Copy the selection (Ctrl/Cmd+C)");
    button(paste,140,380,68,"Paste","Paste at cursor (Ctrl/Cmd+V)");
    button(duplicate,212,380,80,"Repeat","Duplicate immediately after selection (Ctrl/Cmd+D)");
    button(erase,296,380,73,"Delete","Delete selected notes");
    button(accent,381,380,80,"Accent","Toggle accent (A)",amber);
    button(slide,465,380,67,"Slide","Toggle outgoing slide (S)",violet);
    button(quantize,536,380,88,"Quantize","Reset selected step shifts to the grid");
    button(hear,628,380,61,"Hear","Hear the notes at this step while stopped");
    all.onClick = [this] { data.range(0,data.length-1); update(); };
    copy.setTitle("Copy selected notes");
    copy.onClick = [this] { clipboard = data; update(); report("Selection copied"); };
    paste.onClick = [this] { insert(false); };
    duplicate.onClick = [this] { insert(true); };
    erase.onClick = [this] { data.erase(); publish(); };
    accent.onClick = [this] { data.toggle(false); publish(); };
    slide.onClick = [this] { data.toggle(true); publish(); };
    quantize.onClick = [this] { data.change(Roll::Field::shift,0); publish(); };
    hear.onClick = [this] { preview(pencil,true); };
    addAndMakeVisible(status);
    status.setBounds(693,378,218,34);
    status.setName("Piano roll selection and edit status");
    status.setJustificationType(Justification::centredRight);
    status.setColour(Label::textColourId,mint);
    constexpr int mins[]{1,1,0,-12,1}, maxes[]{127,100,100,12,4};
    for (int i = 0; i < 5; ++i) {
        auto& control = controls[i];
        ui::addSlider(panel.style(), *this, control,{12+i*153,444,148,34},names[i],mins[i],maxes[i],mins[i],i>0 && i<4 ? "%" : "");
        addAndMakeVisible(control);
        control.onDragStart = [this] { drag = Drag::slider; };
        control.onValueChange = [this,i] {
            data.change(Roll::Field(i),roundToInt(controls[i].getValue()));
            if (drag == Drag::slider) grid.repaint();
            else publish();
        };
        control.onDragEnd = [this] { if (drag == Drag::slider) { drag = Drag::none; publish(); } };
    }
}

void RollView::paint(Graphics& g) {
    g.fillAll(graphite);
    g.setColour(mint);
    g.setFont(FontOptions(17.0f, Font::bold));
    ui::drawText(g, "PIANO ROLL",16,10,119,30,Justification::centredLeft);
    g.setColour(dim);
    g.setFont(14.f);
    for (int i = 0; i < 6; ++i)
        ui::drawText(g, i < 5 ? names[i] : "Loop length",17+153*i,420,145,22,Justification::centredLeft);
}

void RollView::report(String text) {
    if (status.getText() == text) return;
    status.setText(text,dontSendNotification);
    if (auto* handler = status.getAccessibilityHandler())
        handler->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
}

void RollView::focus(int step, int note) {
    cursor = std::clamp(step,0,data.length-1);
    pencil = std::clamp(note,Pattern::minNote,Pattern::maxNote);
    if (pencil < bottom || pencil >= bottom+rows) bottom = low(pencil-7);
    offset = cursor / columns() * columns();
}

void RollView::selectVoice(int row) {
    if (row < 0 || row >= panel.bass().voices() || drag != Drag::none) return;
    voice = row;
    data.steps = panel.editor().copyVoice(row);
    data.select(cursor);
    if (data.on(cursor)) focus(cursor,data.steps[cursor].note);
    update();
}

void RollView::harmonize() {
    auto parts = panel.editor().parts();
    const auto result = Harmony::build(parts,data,voice,shape.getSelectedId()-1,inversion.getSelectedId()-1);
    if (result == Harmony::empty) return report("Select notes first");
    if (result == Harmony::outside) return report("Outside pitch range");
    if (result == Harmony::occupied) return report("Voice already in use");
    const auto mask = data.selected;
    if (panel.bass().voices() == 1) panel.togglePoly();
    panel.editor().pasteParts(parts);
    sync();
    data.selected = mask;
    update();
    report(shape.getText() + " added");
    focusEditor();
}

void RollView::sync() {
    drag = Drag::none;
    if (track != panel.trackIndex() || voice >= panel.bass().voices()) voice = 0;
    track = panel.trackIndex();
    data.steps = panel.editor().copyVoice(voice);
    data.length = panel.engine().tracks[panel.trackIndex()].steps();
    length.setSelectedId(data.length,dontSendNotification);
    const int i = std::min(panel.selectedStep(),data.length-1);
    int lowest = data.steps[i].note, highest = lowest;
    for (int r = 0; r < panel.bass().voices(); ++r) {
        auto steps = panel.editor().copyVoice(r);
        for (int j = 0; j < data.length; ++j) if (steps[j].enabled) {
            lowest = std::min(lowest,steps[j].note);
            highest = std::max(highest,steps[j].note);
        }
    }
    if (highest-lowest < rows) bottom = low(lowest-(rows-1-highest+lowest)/2);
    focus(i,data.steps[i].note);
    data.select(cursor);
    panel.selectStep(cursor);
    playing = -1;
    update();
}

void RollView::page(int i) {
    panel.selectStep(i*16);
    sync();
}

void RollView::leave() {
    drag = Drag::none;
    panel.engine().listen.stop();
}

void RollView::update() {
    int i = data.first();
    const bool any = i >= 0;
    const bool expanded = panel.bass().voices() > 1;
    poly.setToggleState(expanded,dontSendNotification);
    poly.setButtonText(expanded ? "Poly   /   4" : "Mono");
    for (int r = 0; r < Poly::count; ++r) {
        voices[r].setEnabled(expanded || r == 0);
        voices[r].setToggleState(voice == r,dontSendNotification);
    }
    build.setEnabled(any);
    for (auto* b : {&copy,&duplicate,&erase,&accent,&slide,&quantize,&tune}) b->setEnabled(any);
    paste.setEnabled(clipboard.selected.any());
    undo.setEnabled(panel.editor().canUndo());
    redo.setEnabled(panel.editor().canRedo());
    if (!any) i = cursor;
    const auto& s = data.steps[i];
    accent.setToggleState(any && s.accent,dontSendNotification);
    slide.setToggleState(any && data.steps[data.tail(i)].slide,dontSendNotification);
    const int values[]{s.velocity,data.steps[data.tail(i)].gate,s.probability,s.shift,s.ratchets};
    for (int j = 0; j < 5; ++j) {
        controls[j].setEnabled(any);
        controls[j].setValue(values[j],dontSendNotification);
    }
    const auto info = "V" + String(voice+1) + "  Step " + String(cursor+1) + "  " + noteName(pencil)
        + (any ? "   /   " + String(int(data.selected.count())) + " selected" : "   /   cursor");
    report(info);
    grid.repaint();
}

void RollView::publish() {
    panel.editor().pasteVoice(voice,data.steps);
    if (data.selected[cursor]) {
        pencil = data.steps[cursor].note;
        if (pencil < bottom || pencil >= bottom+rows) bottom = low(pencil-7);
    }
    panel.selectStep(cursor);
    update();
}

void RollView::history(bool forward) {
    panel.patternHistory(forward);
    sync();
}

void RollView::insert(bool repeat) {
    if (!(repeat ? data.duplicate() : data.paste(clipboard,cursor))) return report("Needs empty steps");
    focus(data.first(),data.steps[data.first()].note);
    publish();
}

void RollView::applyMove(int dx, int dy) {
    if (data.selected.none()) {
        focus(cursor+dx,pencil+dy);
        panel.selectStep(cursor);
        update();
    } else if (data.move(dx,dy)) {
        const int i = data.first();
        focus(i,data.steps[i].note);
        publish();
    } else report("Blocked or out of range");
}

void RollView::crop(int delta) {
    int i = data.first();
    if (i < 0 || data.tail(i) != data.last() || !data.resize(i,data.last()+delta,100))
        return report("Resize one note into space");
    focus(i,data.steps[i].note);
    publish();
}

void RollView::poll() {
    auto& engine = panel.engine();
    auto& mixer = engine.tracks[panel.trackIndex()];
    int step = engine.playing() && mixer.sounding.load() == mixer.selected() ? mixer.position.load() : -1;
    if (step != playing) {
        playing = step;
        if (follow.getToggleState() && step >= 0 && drag == Drag::none) offset = step/columns()*columns();
        grid.repaint();
    }
}

void RollView::preview(int note, bool chord) {
    auto& engine = panel.engine();
    if (engine.playing() || !panel.audioDevice().ready()) return report("Stop with audio ready");
    std::vector<float> pcm(12000);
    auto render = [&](Step step, float gain) {
        acid::Voice synth;
        synth.prepare(48000,panel.bass().synth.read());
        synth.trigger(step);
        for (int i = 0; i < 12000; ++i) {
            if (i == 8800) synth.release();
            pcm[i] += gain*synth.next()*std::min(1.f,(12000-i)/200.f);
        }
    };
    bool played = false;
    if (chord) for (int r = 0; r < panel.bass().voices(); ++r) {
        const auto step = panel.bass().lane(r).get(cursor);
        if (!step.enabled) continue;
        render(step,panel.bass().voices() > 1 ? 0.5f : 1.f);
        played = true;
    }
    if (!played) render({note,105,100,true},1.f);
    for (auto& sample : pcm) sample = std::clamp(sample,-1.f,1.f);
    engine.listen.play(drums::Sample::create("Roll",48000,std::move(pcm)));
}

String RollView::Grid::cursorValue() const {
    return ui::trackName(view.panel.trackIndex()) + " voice " + String(view.voice + 1)
        + ", step " + String(view.cursor + 1) + ", " + noteName(view.pencil)
        + (view.data.on(view.cursor) ? ", note" : ", rest")
        + ", " + String(int(view.data.selected.count())) + " selected";
}

void RollView::Grid::paint(Graphics& g) {
    auto& v = view;
    auto& roll = v.data;
    const auto xOf = [&](int i) { return left + (i-v.offset)*width/v.columns(); };
    g.fillAll(ink);
    g.setFont(12.f);
    for (int n = v.bottom; n < v.bottom+rows; ++n) {
        const int y = yOf(n,v.bottom);
        const bool black = !Roll::inScale(n,0,Roll::Scale::major);
        const bool tonic = n%12 == v.key();
        const bool allowed = Roll::inScale(n,v.key(),v.mode());
        g.setColour(tonic ? Colour{0xff213c39} : !allowed ? ink : black ? Colour{0xff1a1e23} : Colour{0xff24292f});
        g.fillRect(left,y,width,height-1);
        g.setColour(tonic ? mint : black ? rim : dim);
        g.fillRect(1,y,black ? 58 : left-3,height-1);
        g.setColour(black && !tonic ? bright : ink);
        ui::drawText(g, noteName(n),6,y,48,height-1,Justification::centredLeft);
    }
    const auto& engine = v.panel.engine();
    const int other = 1-v.panel.trackIndex();
    auto draw = [&](const Roll& source, int row) {
        const bool ghost = row < 0;
        for (int i = 0; i < source.length; ++i) {
            if (!source.on(i)) continue;
            const auto& s = source.steps[i];
            const int end = source.tail(i);
            const int y = yOf(s.note,v.bottom);
            const int x = xOf(i)+1;
            const int w = xOf(end)-x + std::max(5,(xOf(end+1)-xOf(end))*source.steps[end].gate/100)-1;
            const auto colour = source.selected[i] ? violet : colours[ghost ? 0 : row];
            if (y >= top && y < lane) {
                Rectangle<int> rect{x,y+1,w,height-2};
                if (ghost) {
                    g.setColour(violet.withAlpha(0.55f));
                    g.drawRect(rect);
                } else {
                    g.setColour(colour.withAlpha(row == v.voice ? 0.58f+s.velocity/310.f : 0.68f));
                    g.fillRoundedRectangle(rect.toFloat(),2.f);
                    g.setColour(ink);
                    if (w >= 27) ui::drawText(g, noteName(s.note),x+3,y,w-3,height,Justification::centredLeft);
                    if (source.steps[end].slide)
                        g.drawLine(float(x+w-6),float(y+10),float(x+w-1),float(y+3),2.f);
                    if (s.accent) {
                        g.setColour(amber);
                        g.fillRect(x,y+1,3,height-2);
                    }
                }
            }
            if (row == v.voice) {
                g.setColour(colour);
                for (int j = i; j <= end; ++j) {
                    int h = std::max(2,source.steps[j].velocity*39/127);
                    g.fillRect(xOf(j)+3,baseline-h,xOf(j+1)-xOf(j)-6,h);
                }
            }
            i = end;
        }
    };
    g.setColour(dim);
    ui::drawText(g, "VELOCITY",7,lane,71,44,Justification::centredLeft);
    g.reduceClipRegion(left,0,width,getHeight());
    for (int i = v.offset; i < v.offset+v.columns(); ++i) {
        const int x = xOf(i), w = xOf(i+1)-x;
        if (i >= roll.length) {
            g.setColour(ink.withAlpha(.82f));
            g.fillRect(x,top,w,lane-top);
        }
        g.setColour(i%4 == 0 ? rim.brighter(.22f) : rim.withAlpha(.48f));
        g.drawVerticalLine(x,0,baseline+1);
        if (i == v.playing) {
            g.setColour(amber.withAlpha(.23f));
            g.fillRect(x,0,w,baseline+1);
            g.setColour(amber);
            g.fillRect(x,0,w,3);
        }
        g.setColour(i == v.playing ? amber : i == v.cursor ? violet : i >= roll.length ? rim : dim);
        if (v.columns() < 64 || i%4 == 0)
            ui::drawText(g, String(i+1),x,1,std::max(19,w),22,Justification::centred);
    }
    if (v.ghost.getToggleState()) {
        Roll guide;
        guide.length = engine.tracks[other].steps();
        for (int r = 0; r < engine.bass[other].voices(); ++r) {
            for (int i = 0; i < guide.length; ++i) guide.steps[i] = engine.bass[other].lane(r).get(i);
            draw(guide,-1);
        }
    }
    for (int r = 0; r < v.panel.bass().voices(); ++r) if (r != v.voice) {
        Roll part;
        part.length = roll.length;
        part.steps = v.panel.editor().copyVoice(r);
        draw(part,r);
    }
    draw(roll,v.voice);
    g.setColour(bright);
    g.drawRect(xOf(v.cursor),yOf(v.pencil,v.bottom),xOf(v.cursor+1)-xOf(v.cursor),height);
}

void RollView::Grid::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& wheel) {
    if (wheel.deltaY != 0 && view.drag == Drag::none) {
        view.bottom = low(view.bottom + (wheel.deltaY > 0 ? 2 : -2));
        repaint();
    }
}

void RollView::Grid::mouseDown(const MouseEvent& e) {
    ui::focus(*this);
    auto& v = view;
    auto& d = v.data;
    const int n = v.bottom+(lane-1-e.y)/height;
    if (e.x < left) {
        if (e.y >= top && e.y < lane) v.preview(n);
        return;
    }
    const int i = v.offset+(e.x-left)*v.columns()/width;
    if (e.x >= left+width || !d.valid(i)) return v.report("Outside loop length");
    const int oldCursor = v.cursor;
    v.origin = i;
    v.pitch = n;
    v.cursor = i;
    v.validDrag = true;
    if (e.y < top) {
        d.selected.reset();
        v.panel.selectStep(i);
        return v.update();
    }
    if (e.y >= lane) {
        v.drag = Drag::velocity;
        d.selected.reset();
        return v.point(e.x,e.y);
    }
    if (v.panel.bass().voices() > 1 && !e.mods.isShiftDown() && (!d.on(i) || d.steps[i].note != n)) {
        int hit = -1, available = d.on(i) ? -1 : v.voice;
        for (int r = 0; r < Poly::count; ++r) {
            const auto s = v.panel.bass().lane(r).get(i);
            if (s.enabled && s.note == n) hit = r;
            if (!s.enabled && available < 0) available = r;
        }
        if (hit >= 0) {
            v.selectVoice(hit);
            if (e.mods.isCommandDown()) { v.panel.selectStep(i); return; }
        } else if (e.mods.isPopupMenu() || e.mods.isCommandDown() || available < 0) {
            v.cursor = oldCursor;
            if (available < 0) v.report("All four voices in use");
            return;
        }
        else if (available != v.voice) v.selectVoice(available);
    }
    if (e.mods.isPopupMenu()) {
        if (d.on(i) && d.steps[i].note == n) { d.select(i); d.erase(); v.publish(); }
        else v.update();
        return;
    }
    if (e.mods.isShiftDown()) {
        v.drag = Drag::range;
        d.range(i,i);
    } else if (d.on(i)) {
        v.pencil = d.steps[i].note;
        if (e.mods.isCommandDown()) d.select(i,true);
        else if (v.pencil != n) {
            d.select(i);
            if (d.move(0,Roll::nearest(n,v.key(),v.mode())-v.pencil)) {
                v.publish();
                v.preview(v.pencil);
                return;
            }
        } else {
            if (!d.selected[i]) d.select(i);
            int edge = left + (i+1-v.offset)*width/v.columns();
            int gap = (100-d.steps[i].gate)*width/(100*v.columns());
            if (d.tail(i) == i && edge-gap-e.x <= 5 && e.x >= edge-width/v.columns()+3) {
                d.select(i);
                v.drag = Drag::resize;
            } else v.drag = Drag::move;
        }
    } else {
        v.pencil = Roll::nearest(n,v.key(),v.mode());
        d.draw(i,v.pencil);
        v.drag = Drag::draw;
        v.preview(v.pencil);
    }
    v.before = d;
    v.panel.selectStep(i);
    v.update();
}

void RollView::point(int x, int y) {
    const int px = std::clamp(x-left,0,width-1);
    const int i = std::min(data.length-1,offset+px*columns()/width);
    int note = bottom+(lane-1-std::clamp(y,top,lane-1))/height;
    if (drag == Drag::velocity) {
        if (data.on(i)) {
            data.steps[i].velocity = std::clamp((baseline-y)*127/39,1,127);
            data.select(i);
            cursor = i;
            pencil = data.steps[i].note;
        }
    } else if (drag == Drag::range) {
        data.range(origin,i);
        cursor = i;
    } else {
        data = before;
        if (drag == Drag::move) {
            validDrag = data.move(i-origin,note-pitch);
            cursor = validDrag ? i : origin;
        } else {
            const int gate = (px*columns()%width)*100/width;
            validDrag = data.resize(origin,i,gate);
            cursor = validDrag ? i : origin;
        }
        if (!validDrag && drag == Drag::draw) {
            data = before;
            data.steps[origin] = panel.editor().copyVoice(voice)[origin];
            data.selected.reset();
        }
        if (data.on(cursor)) pencil = data.steps[cursor].note;
    }
    update();
    if (!validDrag) report("Blocked or out of range");
}

void RollView::Grid::mouseDrag(const MouseEvent& e) {
    if (view.drag != Drag::none && e.mouseWasDraggedSinceMouseDown()) view.point(e.x,e.y);
}

void RollView::Grid::mouseUp(const MouseEvent&) {
    if (view.drag == Drag::none) return;
    view.drag = Drag::none;
    view.publish();
    if (!view.validDrag) view.report("Stopped at occupied step");
}

bool RollView::shortcut(const KeyPress& k) {
    const auto mods = k.getModifiers();
    const auto letter = CharacterFunctions::toUpperCase(juce_wchar(k.getKeyCode()));
    if (mods.isAltDown()) {
        if (!grid.hasKeyboardFocus(false) || mods.isCommandDown()) return false;
        if (k.isKeyCode(KeyPress::upKey) || k.isKeyCode(KeyPress::downKey)) {
            bottom = low(bottom + (k.isKeyCode(KeyPress::upKey) ? 2 : -2));
            grid.repaint();
            return true;
        }
        if (k.isKeyCode(KeyPress::returnKey)) {
            preview(pencil);
            return true;
        }
        return false;
    }
    if (!mods.isCommandDown() && !grid.hasKeyboardFocus(false)) return false;
    if (!mods.isAnyModifierKeyDown() && (letter == 'J' || letter == 'K')) {
        const int count = panel.bass().voices();
        selectVoice((voice + (letter == 'J' ? count-1 : 1)) % count);
        focusEditor();
        return true;
    }
    if (mods.isCommandDown()) {
        if (letter == 'Z') history(mods.isShiftDown());
        else if (letter == 'A') all.onClick();
        else if (letter == 'C') { if (data.selected.any()) copy.onClick(); }
        else if (letter == 'D') insert(true);
        else if (letter == 'V') insert(false);
        else return false;
        return true;
    }
    if (letter == 'A') accent.onClick();
    else if (letter == 'S') slide.onClick();
    else if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) erase.onClick();
    else if (k.isKeyCode('[') || k.isKeyCode(']')) {
        const int i = std::clamp(cursor+(k.isKeyCode('[') ? -1 : 1),0,data.length-1);
        focus(i,data.on(i) ? data.steps[i].note : pencil);
        panel.selectStep(i);
        update();
    } else if (letter == 'Q') { data.select(cursor,true); update(); }
    else if (k.isKeyCode(KeyPress::leftKey) || k.isKeyCode(KeyPress::rightKey)) {
        const int dx = k.isKeyCode(KeyPress::leftKey) ? -1 : 1;
        if (mods.isShiftDown()) crop(dx);
        else applyMove(dx,0);
    } else if (k.isKeyCode(KeyPress::upKey) || k.isKeyCode(KeyPress::downKey))
        applyMove(0,(k.isKeyCode(KeyPress::upKey) ? 1 : -1)*(mods.isShiftDown() ? 12 : 1));
    else if (k == KeyPress::returnKey) {
        if (data.on(cursor)) { data.select(cursor); pencil = data.steps[cursor].note; update(); }
        else { data.draw(cursor,Roll::nearest(pencil,key(),mode())); publish(); }
        preview(pencil);
    } else if (letter == 'G') { data.selected.reset(); update(); }
    else return false;
    return true;
}
}
