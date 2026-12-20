#include "project/Settings.h"
#include "Panel.h"
#include <algorithm>
#include <chrono>

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, violet{0xffb7a4ff}, graphite{0xff202328},
    dim{0xffbac4cd}, bright{0xfff0f3f5}, rim{0xff414853}, ink{0xff101316}, red{0xffff8279};
constexpr int origin = 268, width = 636;
constexpr const char* labels[]{"Start", "End", "Attack", "Fade out", "Pitch", "Decay", "Gain", "Level"};
std::filesystem::path pathOf(const File& f) {
#ifdef _WIN32
    return f.getFullPathName().toWideCharPointer();
#else
    return f.getFullPathName().toStdString();
#endif
}
String title(const drums::Sample& s) { return String::fromUTF8(s.name.c_str()); }
}

void Panel::showSampler(bool visible) {
    if (!sampler || sampler->isVisible() == visible) return;
    if (visible) {
        showEffects(false);
        showChip(false);
        if (!isKit()) selectTrack(2, true);
        transportPanel().setMonitor(false);
    } else sampler->leave();
    transportPanel().setMonitorEnabled(!visible);
    if (visible) startView(*sampler);
    coverEditor(visible);
    if (!visible) endView(*sampler, trackControlsUi->sampleOpener());
    sampler->setVisible(visible);
    if (visible) {
        sampler->toFront(false);
        raiseSidePanel();
        sampler->sync(grid().selectedRow());
    } else refreshEditor();
    footerPanel().setHint(visible ? "Drop a WAV on a pad. Drag the trim markers. Scroll the waveform to pan. B returns to steps." : String());
    viewChanged(*sampler, visible, &trackControlsUi->sampleOpener());
    repaint();
}

Sampler::Sampler(Panel& parent) : panel(parent), engine(parent.engine()) {
    setTitle("Sampler");
    setOpaque(true);
    favoriteFile = File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile(settingsFolder).getChildFile("Favorites.txt");
    if (favoriteFile.getSize() < 1024 * 1024) favoriteFile.readLines(stars);
    banks[0] = drums::factory(0);
    banks[1] = drums::factory(1);
    banks[2] = drums::factory(2);
    auto button = [&](Button& b, int x, int y, int w, String text, String hint, Colour c = mint) {
        ui::addButton(panel.style(), *this, b, {x, y,w,32}, c);
        addAndMakeVisible(b);
        b.setButtonText(text);
        b.setName(hint);
        b.setTitle(text);
        b.setTooltip(hint);
    };
    button(library, 14, 53, 78, "Factory", "Browse Ember, Prism and Pixel one-shots");
    button(folder, 94, 53, 83, "Folder", "Browse WAV files in a folder");
    button(favorites, 179, 53, 67, "Stars", "Show favorites from all folders", amber);
    library.onClick = [this] { factory = true; favorites.setToggleState(false, dontSendNotification); filter(); };
    folder.onClick = [this] { choose(Job::folder); };
    favorites.setClickingTogglesState(true);
    favorites.onClick = [this] { filter(); };
    addAndMakeVisible(search);
    search.setBounds(15, 91, 230, 29);
    search.setTitle("Filter sample names");
    search.setTextToShowWhenEmpty("Search samples", dim);
    search.setColour(TextEditor::backgroundColourId, ink);
    search.setColour(TextEditor::focusedOutlineColourId, mint);
    search.onTextChange = [this] { filter(); };
    search.onEscapeKey = [this] { search.clear(); ui::focus(*this); };
    search.onReturnKey = [this] { if (!items.empty()) { list.selectRow(0); ui::focus(list); } };
    addAndMakeVisible(list);
    list.setTitle("Sample browser");
    list.setBounds(15, 126, 230, 252);
    list.setColour(ListBox::backgroundColourId, ink);
    list.setRowHeight(28);
    button(mark, 14, 384, 65, "Star", "Add or remove selected favorite", amber);
    button(preview, 81, 384, 86, "Preview", "Listen to the selected file without replacing a pad");
    button(use, 169, 384, 78, "Assign", "Load selection onto the selected pad");
    use.setColour(TextButton::buttonColourId, Colour{0xff246457});
    mark.onClick = [this] {
        const int i = list.getSelectedRow();
        if (!isPositiveAndBelow(i, getNumRows())) return;
        const auto key = items[i].key;
        if (stars.contains(key)) stars.removeString(key);
        else if (stars.size() < 512 && !key.containsAnyOf("\r\n")) stars.add(key);
        else { report("Favorite limit or invalid name"); return; }
        if (favoriteFile.getParentDirectory().createDirectory().failed() ||
            !favoriteFile.replaceWithText(stars.joinIntoString("\n"))) report("Could not save favorites");
        if (favorites.getToggleState()) filter();
        else mark.setButtonText(stars.contains(key) ? "Unstar" : "Star");
        list.repaint();
    };
    preview.onClick = [this] { browse(false); };
    use.onClick = [this] { browse(true); };
    addAndMakeVisible(status);
    status.setTitle("Sampler status");
    status.setBounds(10, 419, 240, 60);
    status.setMinimumHorizontalScale(0.8f);
    status.setColour(Label::textColourId, dim);
    status.setFont(FontOptions(14.f));
    addAndMakeVisible(packs);
    packs.setBounds(origin, 14, 159, 32);
    packs.setName("Apply a factory kit");
    packs.setTitle(packs.getName());
    packs.setColour(ComboBox::backgroundColourId, ink);
    packs.setTextWhenNothingSelected("Factory kits...");
    packs.addItemList({"Ember", "Prism", "Pixel", "Built-in drums"}, 1);
    packs.onChange = [this] {
        const int index = packs.getSelectedId() - 1;
        if (index < 0) return;
        auto p = DrumPreset::capture(machine());
        p.samples = {};
        for (int i = 0; i < machine().size(); ++i) {
            if (index < 3) p.samples[i] = banks[index][i];
            p.tones[i] = {0, 100, machine().sound(i).level};
        }
        commit(std::move(p));
        report(packs.getText() + " loaded");
        packs.setSelectedId(0, dontSendNotification);
    };
    button(open, 434, 14, 94, "Load kit", "Load matching .fbkit without changing patterns");
    button(save, 530, 14, 94, "Save kit", "Collect tones and samples in a reusable kit");
    button(undo, 646, 14, 77, "Undo", "Undo sampler edit", amber);
    button(redo, 725, 14, 77, "Redo", "Redo sampler edit", amber);
    button(close, 819, 14, 86, "Back", "Close Sampler (B)");
    open.onClick = [this] { choose(Job::kit); };
    save.onClick = [this] { choose(Job::save); };
    undo.onClick = [this] { history(false); };
    redo.onClick = [this] { history(true); };
    close.onClick = [this] { panel.showSampler(false); };
    for (int i = 0; i < drums::rows; ++i) {
        button(pads[i], 0, 0, 80, "", "Select drum");
        pads[i].setChoice();
        pads[i].onClick = [this,i] { pad(i); };
    }
    button(minus, 822, 139, 40, "-", "Zoom out");
    button(plus, 864, 139, 40, "+", "Zoom into the selected start marker");
    minus.setTitle("Waveform zoom out");
    plus.setTitle("Waveform zoom in");
    minus.onClick = [this] { waveform.magnify(-1); };
    plus.onClick = [this] { waveform.magnify(1); };
    addAndMakeVisible(waveform);
    waveform.setWantsKeyboardFocus(true);
    waveform.setTitle("Sample waveform");
    waveform.setDescription("Pan with Left and Right when zoomed. Edit trim with the Start and End controls.");
    waveform.setBounds(origin, 176, width, 121);
    for (int i = 0; i < 8; ++i) {
        auto& control = controls[i];
        const int lo[]{0, 1, 1, 1, -12, 20, -36, 0}, hi[]{9999,10000,500,1000,12,200,12,100};
        const int initial[]{0,10000,1,5,0,100,0,80};
        const char* units[]{"",""," ms"," ms"," st","%"," dB","%"};
        ui::addSlider(panel.style(), *this, control, {origin + (i % 4) * 161, 324 + 59 * (i / 4), 153, 30},
                        labels[i], lo[i], hi[i], initial[i], units[i]);
        addAndMakeVisible(control);
        if (i < 2) {
            control.setTextBoxStyle(Slider::TextBoxRight, false, 70, 26);
            control.textFromValueFunction = [](double x) { return String(x / 100, 2) + "%"; };
            control.valueFromTextFunction = [](const String& x) { return x.getDoubleValue() * 100; };
            control.setTooltip(String(labels[i]) + " position as a percentage of the WAV");
            control.updateText();
        } else if (i == 2 || i == 3) control.setSkewFactorFromMidPoint(35);
        if (i >= 4) control.setColour(Slider::thumbColourId, violet);
        control.onDragStart = [this] { begin(); };
        control.onValueChange = [this,i] { edit(i); };
        control.onDragEnd = [this] { finish(); };
    }
    button(loadWav, 267, 434, 114, "Load WAV", "Choose a WAV or relink a missing source");
    button(listen, 384, 434, 80, "Hear", "Audition this edited sample through master gain");
    button(reverse, 471, 434, 97, "Reverse", "Reverse playback inside the trim markers");
    button(normal, 571, 434, 111, "Normalize", "Scale the full source to peak before applying gain");
    button(clear, 690, 434, 215, "Restore built-in", "Restore the built-in voice and its original tone", amber);
    for (auto* toggle : {&reverse, &normal}) toggle->setToggleable(true);
    for (auto* choice : {&folder, &library, &favorites}) choice->setChoice();
    loadWav.setColour(TextButton::buttonColourId, Colour{0xff246457});
    listen.setColour(TextButton::buttonColourId, Colour{0xff554b7d});
    loadWav.onClick = [this] { choose(current().missing() ? Job::relink : Job::load); };
    listen.onClick = [this] { engine.listen.play(current(), machine().lanes[row].tone()); };
    normal.onClick = [this] { edit(8); };
    reverse.onClick = [this] { edit(9); };
    clear.onClick = [this] {
        auto p = DrumPreset::capture(machine());
        p.samples[row] = {};
        p.tones[row] = {0, 100, machine().sound(row).level};
        commit(std::move(p));
        report("Restored " + String(machine().sound(row).name));
    };
    filter();
}

Sampler::~Sampler() { list.setModel(nullptr); }
void Sampler::report(String text) {
    status.setText(text, dontSendNotification);
    status.setTooltip(text);
    if (isShowing()) AccessibilityHandler::postAnnouncement(text, AccessibilityHandler::AnnouncementPriority::low);
}

void Sampler::sync(int index) {
    cancelPreview();
    kit = panel.trackIndex() - 2;
    row = index;
    waveform.magnify(0);
    update();
    report(current().missing() ? "Missing WAV. Relink the original or assign a new sound." :
        "Select a sound to preview. Double-click to assign.");
}

void Sampler::leave() {
    finish();
    queued = {};
    accept = {};
    engine.listen.stop();
}
void Sampler::reset() { leave(); past.clear(); future.clear(); }

void Sampler::pad(int index) {
    finish();
    cancelPreview();
    row = index;
    panel.grid().selectRow(row);
    waveform.magnify(0);
    update();
    if (current().audio) engine.listen.play(current(), machine().lanes[row].tone());
    else if (current().missing()) report("Missing WAV. Choose Relink.");
    else report("Built-in drum. Choose a sample or drop a WAV onto this pad.");
}

void Sampler::update() {
    for (int i = 0; i < drums::rows; ++i) {
        auto& b = pads[i];
        b.setVisible(i < machine().size());
        if (!b.isVisible()) continue;
        const auto& s = machine().custom()[i];
        const int w = width / (i < 7 ? 7 : machine().size() - 7);
        b.setBounds(origin + i % 7 * w, 57 + 39 * (i / 7), w - 2, 37);
        b.setButtonText(machine().sound(i).name);
        b.setName(b.getButtonText() + "  " + (s.missing() ? "Missing " : "") + (s.assigned() ? title(s) : "Built-in"));
        b.setTooltip(b.getName());
        b.setTitle(ui::trackName(kit + 2) + " " + machine().sound(i).name + " sample pad");
        b.readValue = [this, i] { return pads[i].getName(); };
        b.setColour(TextButton::buttonColourId, s.missing() ? Colour{0xff8f4042} :
                    s.assigned() ? Colour{0xff3f3962} : Colour{0xff343941});
        b.setToggleState(i == row, dontSendNotification);
    }
    const auto& s = current();
    const auto t = machine().lanes[row].tone();
    const int values[]{s.start,s.end,s.attack,s.fade,t.pitch,t.decay,s.gain,t.level};
    for (int i = 0; i < 8; ++i) {
        controls[i].setEnabled(bool(s.audio));
        controls[i].setValue(values[i], dontSendNotification);
    }
    for (auto* b : {&normal,&reverse,&listen,&plus,&minus}) b->setEnabled(bool(s.audio));
    clear.setEnabled(s.assigned());
    loadWav.setButtonText(s.missing() ? "Relink" : "Load WAV");
    reverse.setToggleState(t.reverse, dontSendNotification);
    normal.setToggleState(s.normalize, dontSendNotification);
    undo.setEnabled(!past.empty());
    redo.setEnabled(!future.empty());
    repaint();
}

void Sampler::begin() {
    drag = Edit{kit, row, DrumPreset::capture(machine()), {}};
}

void Sampler::finish() {
    if (!drag) return;
    drag->after = DrumPreset::capture(engine.kits[drag->kit]);
    if (drag->before != drag->after) {
        if (past.size() == 24) past.pop_front();
        past.push_back(std::move(*drag));
        future.clear();
    }
    drag.reset();
    update();
}

void Sampler::commit(DrumPreset p) {
    const bool single = !drag;
    if (single) begin();
    const bool changed = current().id != p.samples[row].id;
    p.apply(machine());
    if (changed) waveform.magnify(0);
    if (single) finish();
    else update();
}

void Sampler::history(bool forward) {
    finish();
    auto& from = forward ? future : past;
    auto& to = forward ? past : future;
    if (from.empty()) return;
    auto& change = from.back();
    auto& target = engine.kits[change.kit];
    if (DrumPreset::capture(target) != (forward ? change.before : change.after)) {
        report("Kit changed elsewhere. Undo those edits first.");
        return;
    }
    (forward ? change.after : change.before).apply(target);
    const int next = change.kit, index = change.row;
    to.push_back(std::move(change));
    from.pop_back();
    panel.selectTrack(next + 2);
    pad(index);
    report(forward ? "Redid sampler edit" : "Undid sampler edit");
    panel.announce(forward ? "Redid sampler edit" : "Undid sampler edit");
}

void Sampler::edit(int i) {
    auto p = DrumPreset::capture(machine());
    auto& s = p.samples[row];
    auto& t = p.tones[row];
    int* data[]{&s.start,&s.end,&s.attack,&s.fade,&t.pitch,&t.decay,&s.gain,&t.level};
    if (i < 8) *data[i] = roundToInt(controls[i].getValue());
    if (i == 0) s.start = std::min(s.start, s.end - 1);
    if (i == 1) s.end = std::max(s.end, s.start + 1);
    if (i == 8) s.normalize = !s.normalize;
    if (i == 9) t.reverse = !t.reverse;
    commit(std::move(p));
}

String Sampler::getNameForRow(int i) {
    return isPositiveAndBelow(i, getNumRows()) ? items[i].name : String{};
}
void Sampler::paintListBoxItem(int i, Graphics& g, int w, int h, bool selected) {
    if (!isPositiveAndBelow(i, getNumRows())) return;
    if (selected) g.fillAll(Colour{0xff28554e});
    const auto& item = items[i];
    g.setColour(stars.contains(item.key) ? amber : selected ? mint : dim);
    g.setFont(FontOptions(14.f, Font::bold));
    if (stars.contains(item.key)) ui::drawText(g, "*", 4, 0, 18, h, Justification::centred);
    else g.fillEllipse(10, float(h / 2 - 2), 4, 4);
    g.setColour(selected ? mint : bright);
    ui::drawText(g, item.name, 24, 0, w - 29, h, Justification::centredLeft);
}
void Sampler::filter() {
    items.clear();
    list.deselectAllRows();
    const auto query = search.getText().trim();
    const bool starred = favorites.getToggleState();
    library.setToggleState(factory && !starred, dontSendNotification);
    folder.setToggleState(!factory && !starred, dontSendNotification);
    auto add = [&](Item item) {
        if (item.name.containsIgnoreCase(query) && (!starred || stars.contains(item.key)))
            items.push_back(std::move(item));
    };
    if (factory || starred)
        for (int i = 0; i < drums::rows * 3; ++i) {
            const auto name = title(banks[i / drums::rows][i % drums::rows]);
            add({"factory/" + name, name, i});
        }
    if (starred) {
        for (const auto& path : stars)
            if (File::isAbsolutePath(path)) add({path, File(path).getFileName()});
    } else if (!factory)
        for (const auto& f : files) add({f.getFullPathName(), f.getFileName()});
    list.updateContent();
    list.repaint();
    selectedRowsChanged(-1);
    report(String(getNumRows()) + (starred ? " favorites" : factory ? " factory sounds" : " WAV files  /  " + directory.getFileName()));
}
void Sampler::selectedRowsChanged(int index) {
    const bool valid = isPositiveAndBelow(index, getNumRows());
    for (auto* b : {&mark, &preview, &use}) b->setEnabled(valid);
    mark.setButtonText(valid && stars.contains(items[index].key) ? "Unstar" : "Star");
    if (valid && isShowing()) browse(false);
}
void Sampler::listBoxItemDoubleClicked(int, const MouseEvent&) { browse(true); }
void Sampler::returnKeyPressed(int) { browse(true); }
void Sampler::browse(bool assign) {
    const int i = list.getSelectedRow();
    if (!isPositiveAndBelow(i, getNumRows())) return;
    const auto& item = items[i];
    if (item.factoryIndex < 0) {
        run(assign ? Job::load : Job::preview, File(item.key));
        return;
    }
    cancelPreview();
    const auto& sample = banks[item.factoryIndex / drums::rows][item.factoryIndex % drums::rows];
    if (assign) replace(sample, false);
    else {
        engine.listen.play(sample);
        report("Preview  /  " + item.name);
    }
}

void Sampler::replace(drums::Sample sample, bool relink) {
    auto p = DrumPreset::capture(machine());
    if (relink) {
        if (current().id != sample.id) {
            report("Different audio. Use Assign to replace this pad.");
            return;
        }
        for (auto& s : p.samples) if (s.id == sample.id) s.audio = sample.audio;
    } else {
        p.samples[row] = std::move(sample);
        p.tones[row].trim = 0;
    }
    commit(std::move(p));
    report((relink ? "Relinked  /  " : "Assigned  /  ") + title(current()));
}

void Sampler::choose(Job job) {
    const bool saveKit = job == Job::save, kitFile = saveKit || job == Job::kit;
    const auto initial = directory == File{} ? File::getSpecialLocation(File::userDocumentsDirectory) : directory;
    chooser = std::make_unique<FileChooser>(saveKit ? "Save kit" : kitFile ? "Load kit" :
        job == Job::folder ? "Browse samples" : job == Job::relink ? "Relink sample" : "Load sample",
        saveKit ? initial.getChildFile("Custom.fbkit") : initial,
        kitFile ? "*.fbkit" : job == Job::folder ? "*" : "*.wav;*.WAV", false);
    const int browserFlags = (saveKit ? FileBrowserComponent::saveMode : FileBrowserComponent::openMode)
        | (job == Job::folder ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles);
    chooser->launchAsync(browserFlags, [safe = SafePointer<Sampler>(this), job, saveKit](const FileChooser& fc) {
        auto file = fc.getResult();
        if (!safe || file == File{}) return;
        if (saveKit) {
            file = file.withFileExtension("fbkit");
            if (file.exists()) {
                AlertWindow::showOkCancelBox(MessageBoxIconType::WarningIcon, "Replace existing kit?",
                    file.getFullPathName(), "Replace", "Cancel", safe.getComponent(),
                    ModalCallbackFunction::create([safe, job, file](int ok) {
                        if (safe && ok) safe->run(job, file);
                    }));
                return;
            }
        }
        safe->run(job, file);
    });
    ui::focusCurrentFileName();
}

void Sampler::run(Job job, File file) {
    poll();
    if (pending.valid()) {
        if (previewing) {
            accept = {};
            queued = [this,job,file,k = kit,r = row] {
                if (kit == k && row == r) run(job, file);
            };
        } else report("Finishing previous request. Try again.");
        return;
    }
    previewing = job == Job::preview;
    const auto before = DrumPreset::capture(machine());
    report("Working  /  " + file.getFileName());
    accept = [this, job, file, before, k = kit, r = row](Result data) {
        if (job == Job::folder) {
            files = std::move(data.files);
            directory = file;
            factory = false;
            favorites.setToggleState(false, dontSendNotification);
            search.clear();
            filter();
        } else if (job == Job::save) {
            report(before == DrumPreset::capture(engine.kits[k]) ? "Saved  /  " + file.getFileName()
                : "Saved kit snapshot. Later changes are unsaved.");
        }
        else if (job == Job::preview) {
            engine.listen.play(data.sample);
            report("Preview  /  " + title(data.sample));
        } else if (k != kit || r != row || before != DrumPreset::capture(machine()) || drag)
            report("Pad changed. Load cancelled.");
        else if (job == Job::kit) {
            commit(std::move(data.preset));
            bool missing = false;
            for (const auto& s : machine().custom()) missing |= s.missing();
            report(missing ? "Missing audio. Relink red pads." : "Loaded  /  " + file.getFileName());
        } else replace(std::move(data.sample), job == Job::relink);
    };
    try {
        pending = std::async(std::launch::async, [job, file, before] {
            Result result;
            if (job == Job::folder) {
                for (const auto& entry : RangedDirectoryIterator(file, false, "*", File::findFiles)) {
                    if (entry.getFile().hasFileExtension("wav")) result.files.add(entry.getFile());
                    if (result.files.size() >= 4096) break;
                }
                result.files.sort();
            } else if (job == Job::kit) result.preset = DrumPreset::load(pathOf(file), int(before.tones.size()));
            else if (job == Job::save) before.save(pathOf(file));
            else result.sample = drums::Sample::load(pathOf(file));
            return result;
        });
    } catch (const std::exception& e) {
        accept = {};
        report(String::fromUTF8(e.what()));
    }
}

void Sampler::cancelPreview() {
    if (previewing) {
        queued = {};
        accept = {};
    }
    engine.listen.stop();
}

void Sampler::poll() {
    if (!pending.valid() || pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    auto done = std::move(accept);
    auto next = std::move(queued);
    queued = {};
    const bool silent = previewing;
    previewing = false;
    try {
        auto data = pending.get();
        if (done) done(std::move(data));
    } catch (const std::exception& e) {
        if (done) report(String::fromUTF8(e.what()));
        else if (!silent) panel.showError(String::fromUTF8(e.what()));
    }
    if (next) next();
}

bool Sampler::isInterestedInFileDrag(const StringArray& paths) {
    return paths.size() == 1 && paths[0].endsWithIgnoreCase(".wav");
}
void Sampler::filesDropped(const StringArray& paths, int x, int y) {
    if (!isInterestedInFileDrag(paths)) return;
    for (int i = 0; i < machine().size(); ++i)
        if (pads[i].getBounds().contains(x,y)) { drop(File(paths[0]), i); return; }
    drop(File(paths[0]), row);
}
void Sampler::drop(const File& file, int index) {
    if (!panel.isKit()) return;
    panel.showSampler(true);
    if (!isPositiveAndBelow(index, machine().size())) return;
    cancelPreview();
    row = index;
    panel.grid().selectRow(row);
    update();
    run(Job::load, file);
}

void Sampler::paint(Graphics& g) {
    g.fillAll(graphite);
    g.setColour(rim);
    g.drawVerticalLine(256, 12, 476);
    g.setFont(FontOptions(20.f, Font::bold));
    g.setColour(mint);
    ui::drawText(g, "SAMPLER", 16, 13, 135, 32, Justification::centredLeft);
    g.setFont(FontOptions(15.f, Font::bold));
    g.setColour(dim);
    ui::drawText(g, kit ? "DRUM 09" : "DRUM 08", 141, 13, 103, 32, Justification::centredRight);
    const auto& s = current();
    g.setColour(s.missing() ? red : bright);
    ui::drawText(g, s.missing() ? "Missing  /  " + title(s) : s.assigned() ? title(s) :
               String(machine().sound(row).name) + "  /  Built-in", origin, 139, 310, 32, Justification::centredLeft);
    if (s.audio) {
        g.setColour(dim);
        const auto& a = *s.audio;
        ui::drawText(g, String(1000. * a.pcm.size() / a.rate, 1) + " ms    " + String(a.rate) + " Hz    " +
                   String(waveform.zoom) + "x", 578, 139, 232, 32, Justification::centredRight);
    }
    for (int i = 0; i < 8; ++i) {
        g.setColour(i < 4 ? mint : violet);
        ui::drawText(g, labels[i], controls[i].getX() + 4, controls[i].getY() - 20, 140, 21, Justification::centredLeft);
    }
}

String Sampler::Waveform::cursorValue() const {
    const auto& sample = view.current();
    if (!sample.audio) return sample.missing() ? "Sample source missing" : "No sample assigned";
    return view.controls[0].getTextFromValue(sample.start) + " start, "
        + view.controls[1].getTextFromValue(sample.end) + " end, "
        + String(left / 100., 2) + "% left edge, " + String(zoom) + " times zoom";
}

void Sampler::Waveform::magnify(int direction) {
    zoom = direction == 0 ? 1 : jlimit(1, 16, direction > 0 ? zoom * 2 : zoom / 2);
    left = jlimit(0, 10000 - 10000 / zoom, view.current().start - 1000 / zoom);
    view.repaint();
}
bool Sampler::Waveform::keyPressed(const KeyPress& key) {
    if (key != KeyPress::leftKey && key != KeyPress::rightKey) return false;
    left = jlimit(0, 10000 - 10000 / zoom, left + (key == KeyPress::leftKey ? -2000 : 2000) / zoom);
    cursorChanged();
    repaint();
    return true;
}
void Sampler::Waveform::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& wheel) {
    const int shift = roundToInt((wheel.deltaX - wheel.deltaY) * 5000 / zoom);
    left = jlimit(0, 10000 - 10000 / zoom, left + shift);
    repaint();
}
void Sampler::Waveform::mouseDown(const MouseEvent& e) {
    const auto& s = view.current();
    if (!s.audio) return;
    start = left + e.x * 10000 / (width * zoom) < (s.start + s.end) / 2;
    view.begin();
    mouseDrag(e);
}
void Sampler::Waveform::mouseDrag(const MouseEvent& e) {
    if (view.drag) view.controls[start ? 0 : 1].setValue(left + e.x * 10000 / (width * zoom), sendNotificationSync);
}
void Sampler::Waveform::mouseUp(const MouseEvent&) { view.finish(); }
void Sampler::Waveform::paint(Graphics& g) {
    g.fillAll(ink);
    const auto& s = view.current();
    if (!s.audio) {
        g.setColour(s.missing() ? red : mint);
        g.setFont(FontOptions(18.f, Font::bold));
        ui::drawText(g, s.missing() ? "Relink the original WAV or assign another sound" :
                   "Drop a WAV here or double-click a browser sound", getLocalBounds(), Justification::centred);
        return;
    }
    auto xOf = [&](int pos) { return roundToInt((pos - left) * zoom * width / 10000.0); };
    const int x0 = xOf(s.start), x1 = xOf(s.end);
    g.setColour(Colour{0xff162e2c});
    g.fillRect(x0, 0, x1 - x0, getHeight());
    g.setColour(rim);
    for (int i = 1; i < 8; ++i) g.drawVerticalLine(i * width / 8, 0, 121);
    g.drawHorizontalLine(60, 0, width);
    const auto& pcm = s.audio->pcm;
    auto* display = Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
    const float desktopScale = display ? display->scale : 1.f;
    const float pixelScale = desktopScale > 1.01f ? jmax(1.f, float(g.getInternalContext().getPhysicalPixelScaleFactor())) : 1.f;
    const bool physical = pixelScale > 1.01f;
    const int columns = physical ? jmax(1, roundToInt(width * pixelScale)) : width;
    auto frame = [&](double localX) { return int((left + localX * 10000. / (width * zoom)) * pcm.size() / 10000.); };
    for (int p = 0; p < columns; ++p) {
        const double x = p / double(pixelScale);
        const int from = jlimit(0, int(pcm.size()) - 1, frame(x));
        const int to = jlimit(from + 1, int(pcm.size()), frame(x + 1.0 / pixelScale));
        const auto [low, high] = std::minmax_element(pcm.begin() + from, pcm.begin() + to);
        const bool inTrim = x >= x0 && x < x1;
        g.setColour(inTrim ? mint : dim.withAlpha(0.5f));
        if (physical) {
            g.fillRect(float(x), 60 - 54 * *high, 1.f / pixelScale, 54 * (*high - *low) + 1.f);
        } else {
            g.drawVerticalLine(p, 59 - 54 * *high, 61 - 54 * *low);
        }
    }
    g.setColour(amber);
    for (const int x : {x0, x1}) g.fillRect(x-1, 0, 2, getHeight());
    g.fillRect(x0, 0, 10, 9);
    g.fillRect(x1 - 10, getHeight() - 9, 10, 9);
}
}
