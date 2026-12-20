#include "project/Settings.h"
#include "Panel.h"
#include "TimelineView.h"
#include "midi/Presets.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, dim{0xffb8c2ce},
             ink{0xff101316}, surface{0xff202328}, rim{0xff373b42}, bright{0xfff0f3f5};

std::filesystem::path pathOf(const File& f) {
    const auto path = f.getFullPathName();
#ifdef _WIN32
    return path.toWideCharPointer();
#else
    return path.toStdString();
#endif
}

class RouteLibrary final : public ui::Group {
public:
    using Apply = std::function<bool(const midi::RoutePreset&)>;
    RouteLibrary(midi::RoutePreset live, Apply callback)
        : current(std::move(live)), apply(std::move(callback)) {
        setTitle("MIDI routing presets");
        setSize(680,414);
        addAndMakeVisible(choices);
        choices.setBounds(20,54,324,34);
        choices.setName("Saved MIDI routing preset");
        choices.setTitle(choices.getName());
        choices.setTextWhenNothingSelected("No saved presets");
        choices.setColour(ComboBox::backgroundColourId,ink);
        choices.setColour(ComboBox::outlineColourId,rim);
        choices.onChange = [this] { select(); };
        addAndMakeVisible(name);
        name.setBounds(20,226,324,34);
        name.setTitle("Name for Save new or Rename");
        name.setColour(TextEditor::backgroundColourId,ink);
        name.setColour(TextEditor::focusedOutlineColourId,mint);
        name.setTextToShowWhenEmpty("Enter a preset name",dim);
        name.setInputRestrictions(24);

        auto button = [this](TextButton& b,int x,int y,int w,Colour colour,String tip) {
            addAndMakeVisible(b);
            b.setBounds(x,y,w,34);
            b.setColour(TextButton::buttonColourId,colour);
            b.setColour(TextButton::textColourOffId,ink);
            b.setTooltip(tip);
            b.setTitle(b.getButtonText());
        };
        button(recall,356,54,99,mint,"Apply the selected preset and close");
        button(update,462,54,95,amber,"Replace the selected preset with the current routing");
        button(remove,564,54,96,amber,"Delete the selected preset");
        button(save,356,226,99,mint,"Save the current routing under a new name");
        button(rename,462,226,95,violet,"Rename the selected preset without changing its routing");
        button(readFile,20,318,128,violet,"Review a routing file before adding presets");
        button(writeOne,156,318,166,dim,"Export the selected saved preset");
        button(writeAll,330,318,144,dim,"Export every saved preset");
        button(done,564,318,96,dim,"Close without recalling a preset");
        button(accept,20,318,196,mint,"Add checked setups on all pages to this library");
        button(cancel,564,318,96,dim,"Discard this import");
        button(all,301,12,105,violet,"Select every setup on all pages");
        button(none,412,12,92,dim,"Clear the selection on all pages");
        button(back,235,318,88,dim,"Previous page of setups");
        button(forward,435,318,88,dim,"Next page of setups");
        all.onClick = [this] { plan.selectAll(true); updateReview(); };
        none.onClick = [this] { plan.selectAll(false); updateReview(); };
        back.onClick = [this] {
            if (page > 0) { --page; updateReview(); }
        };
        forward.onClick = [this] {
            if (page+1 < pages()) { ++page; updateReview(); }
        };
        for (size_t i = 0; i < checks.size(); ++i) {
            auto& box = checks[i];
            addChildComponent(box);
            box.setBounds(24,116+int(i)*32,246,30);
            box.setColour(ToggleButton::textColourId,bright);
            box.setColour(ToggleButton::tickColourId,mint);
            box.setColour(ToggleButton::tickDisabledColourId,dim);
            box.onClick = [this,i] {
                const auto index = page*checks.size()+i;
                if (index >= plan.additions.size()) return;
                plan.included.set(index,checks[i].getToggleState());
                updateReview();
            };
        }
        readFile.onClick = [this] { choose(Transfer::read); };
        writeOne.onClick = [this] { choose(Transfer::one); };
        writeAll.onClick = [this] { choose(Transfer::all); };
        accept.onClick = [this] { importRows(); };
        cancel.onClick = [this] { finishPreview(savedIndex); };
        save.onClick = [this] { edit(Action::add); };
        rename.onClick = [this] { edit(Action::rename); };
        update.onClick = [this] { confirm(Action::update); };
        remove.onClick = [this] { confirm(Action::remove); };
        done.onClick = [this] { close(); };
        recall.onClick = [this] {
            if (reviewing() || !selected()) return;
            try {
                if (apply(*selected())) close();
                else report("Stop playback and return to internal tempo before recalling a preset.",amber);
            } catch (const std::exception& e) {
                report(String::fromUTF8(e.what()),amber);
            }
        };
        addAndMakeVisible(status);
        status.setBounds(16,264,648,38);
        status.setFont(FontOptions(15.f));
    }

    void open() {
        if (!lock.enter(0)) throw std::runtime_error("MIDI presets are open in another Natterjack window.");
        locked = true;
        presets = midi::loadPresets(file);
        refresh(0);
    }
    ~RouteLibrary() override { if (locked) lock.exit(); }

    void paint(Graphics& g) override {
        g.fillAll(surface);
        auto text = [&](String s,int x,int y,int w,Colour colour,float size = 15.f) {
            g.setColour(colour);
            g.setFont(FontOptions(size,Font::bold));
            ui::drawText(g, s,x,y,w,26,Justification::centredLeft);
        };
        text(reviewing() ? "Review import" : "Routing presets",20,15,300,bright,22);
        text(String(int(presets.size())) + " / " + String(int(midi::presetLimit)) + " saved",560,15,104,dim);
        const char* labels[]{"Acid A","Acid B","D08","D09","Offset"};
        if (reviewing()) {
            text("Setup",30,51,200,dim);
            for (int i = 0; i < 5; ++i)
                text(labels[i],277+i*77,51,75,i < 2 ? mint : i < 4 ? violet : dim);
            auto values = [&](const midi::RoutePreset& p,int y,bool checked) {
                g.setColour(checked ? Colour(0xff18352f) : ink);
                g.fillRoundedRectangle(20.f,float(y),640.f,30.f,4.f);
                for (int i = 0; i < 4; ++i) {
                    const bool on = (p.tracks & (1u << i)) != 0;
                    text(String(on ? "On  " : "Off  ") + String(p.channels[i]),
                         277+i*77,y+2,74,on ? bright : dim);
                }
                text(String(p.offsetMs) + " ms",585,y+2,74,bright);
            };
            values(current,78,false);
            text("Current routing",30,80,224,amber);
            for (size_t i = 0; i < checks.size(); ++i) {
                const auto index = page*checks.size()+i;
                if (index >= plan.additions.size()) break;
                values(plan.additions[index],116+int(i)*32,plan.included.test(index));
            }
            if (pages() > 1)
                text("Page " + String(int(page+1)) + " / " + String(int(pages())),342,322,90,dim);
            text(String(int(plan.additions.size())) + " incoming     /     " + String(plan.renamed)
                 + " renamed     /     " + String(plan.skipped) + " already saved",20,365,635,dim);
            return;
        }
        for (int i = 0; i < 5; ++i)
            text(labels[i],146+i*104,98,94,i < 2 ? mint : i < 4 ? violet : dim);
        auto row = [&](const char* title,const midi::RoutePreset* p,int y) {
            g.setColour(ink);
            g.fillRoundedRectangle(20.f,float(y),640.f,34.f,5.f);
            text(title,32,y+4,110,dim);
            if (!p) return;
            for (int i = 0; i < 4; ++i) {
                const bool on = (p->tracks & (1u << i)) != 0;
                text(String(on ? "On   " : "Off   ") + String(p->channels[i]),
                     146+i*104,y+4,94,on ? bright : dim);
            }
            text(String(p->offsetMs) + " ms",562,y+4,95,bright);
        };
        row("Selected",selected(),128);
        row("Current",&current,168);
        g.setColour(rim);
        g.drawHorizontalLine(303,20,660);
        text("Recall leaves the output port and Clock switch unchanged.",20,364,640,dim);
    }
private:
    enum class Action { add, rename, update, remove };
    enum class Transfer { read, one, all };
    bool reviewing() const { return !plan.additions.empty(); }
    size_t pages() const { return (plan.additions.size()+checks.size()-1)/checks.size(); }
    const midi::RoutePreset* selected() const {
        const auto i = size_t(choices.getSelectedItemIndex());
        return i < presets.size() ? &presets[i] : nullptr;
    }
    void close() {
        if (auto* dialog = findParentComponentOfClass<DialogWindow>()) dialog->exitModalState(0);
    }
    void report(String message,Colour colour) {
        status.setColour(Label::textColourId,colour);
        status.setText(message,dontSendNotification);
    }
    void select() {
        if (reviewing()) return;
        const auto* p = selected();
        name.setText(p ? String::fromUTF8(p->name.c_str()) : String{},false);
        for (auto* b : {&rename,&remove,&update,&recall,&writeOne,&writeAll}) b->setEnabled(p != nullptr);
        report(p ? "Save new stores the current row. Rename changes only the selected name."
                 : "Name the current routing, then choose Save new.",dim);
        repaint();
    }
    void updateReview() {
        if (!reviewing()) return;
        for (size_t i = 0; i < checks.size(); ++i) {
            const auto idx = page*checks.size()+i;
            auto& box = checks[i];
            box.setVisible(idx < plan.additions.size());
            if (!box.isVisible()) continue;
            const auto& row = plan.additions[idx];
            auto title = String::fromUTF8(row.name.c_str());
            box.setButtonText(title);
            const char* labels[]{"Acid A","Acid B","D08","D09"};
            for (int track = 0; track < 4; ++track)
                title += String(", ") + labels[track] + ((row.tracks & (1u << track)) ? " on " : " off ")
                         + String(row.channels[track]);
            box.setTitle("Import setup " + String(int(idx) + 1) + " " + box.getButtonText());
            box.setDescription(title + ", offset " + String(row.offsetMs) + " ms");
            box.setToggleState(plan.included.test(idx),dontSendNotification);
        }
        const auto count = plan.included.count();
        const auto free = midi::presetLimit-presets.size();
        const bool valid = count > 0 && count <= free;
        accept.setEnabled(valid);
        accept.setButtonText("Add " + String(int(count)) + (count == 1 ? " preset" : " presets"));
        back.setEnabled(page > 0);
        forward.setEnabled(page+1 < pages());
        String message = String(int(count)) + " selected   /   " + String(int(free)) + " free";
        if (!free) message += "     Cancel and delete a saved setup to make room.";
        else if (count > free) message += "     Uncheck some setups to fit.";
        else if (!count) message += "     Check the setups you want to add.";
        else message += "     Live routing will stay unchanged.";
        report(message,valid ? mint : amber);
        repaint();
    }
    void refresh(int index) {
        const bool review = reviewing();
        name.setVisible(!review);
        choices.setVisible(!review);
        status.setBounds(16,review ? 277 : 264,648,38);
        for (auto* b : {&rename,&remove,&update,&recall,&save,&done,&readFile,&writeOne,&writeAll})
            b->setVisible(!review);
        for (auto* b : {&accept,&cancel,&all,&none}) b->setVisible(review);
        for (auto* b : {&back,&forward}) b->setVisible(pages() > 1);
        if (review) return updateReview();
        for (auto& box : checks) box.setVisible(false);
        choices.clear(dontSendNotification);
        for (int i = 0; i < int(presets.size()); ++i)
            choices.addItem(String::fromUTF8(presets[i].name.c_str()),i+1);
        choices.setSelectedItemIndex(jmin(index,int(presets.size())-1),dontSendNotification);
        select();
    }
    void choose(Transfer type) {
        const bool reading = type == Transfer::read;
        const auto folder = File::getSpecialLocation(File::userDocumentsDirectory);
        const auto initial = reading ? folder : folder.getChildFile(
            type == Transfer::one ? "Setup.fbroutes" : "Library.fbroutes");
        chooser = std::make_unique<FileChooser>(reading ? "Import routing" : "Export routing",
                                                initial,"*.fbroutes",false);
        const int browserFlags = (reading ? FileBrowserComponent::openMode : FileBrowserComponent::saveMode)
                        | FileBrowserComponent::canSelectFiles;
        chooser->launchAsync(browserFlags,[safe = SafePointer<RouteLibrary>(this),type](const FileChooser& fc) {
            auto target = fc.getResult();
            if (!safe || target == File{} || safe->reviewing()) return;
            if (type == Transfer::read) {
                safe->preview(target);
                return;
            }
            target = target.withFileExtension("fbroutes");
            if (!target.exists()) return safe->write(target,type,nullptr);
            try {
                auto previous = midi::loadPresets(pathOf(target));
                AlertWindow::showOkCancelBox(MessageBoxIconType::WarningIcon,"Replace routing file?",
                    target.getFullPathName() + "\nThe previous file will replace its .bak backup.",
                    "Replace","Cancel",safe.getComponent(),
                    ModalCallbackFunction::create([safe,target,type,previous = std::move(previous)](int ok) {
                        if (safe && ok) safe->write(target,type,&previous);
                    }));
            } catch (const std::exception& e) {
                safe->report(String::fromUTF8(e.what()),amber);
            }
        });
        ui::focusCurrentFileName();
    }
    void write(const File& target, Transfer type, const midi::Presets* previous) {
        if (reviewing() || !selected()) return;
        try {
            if (type == Transfer::one) midi::exportPresets(pathOf(target),{*selected()},previous);
            else midi::exportPresets(pathOf(target),presets,previous);
            report("Exported " + target.getFileName(),mint);
        } catch (const std::exception& e) {
            report(String::fromUTF8(e.what()),amber);
        }
    }
    void preview(const File& source) {
        try {
            plan = midi::previewPresets(pathOf(source),presets);
            if (!reviewing()) {
                report("All presets in this file are already saved.",dim);
                return;
            }
            savedIndex = choices.getSelectedItemIndex();
            page = 0;
            refresh(0);
            ui::focus(checks.front());
        } catch (const std::exception& e) {
            report(String::fromUTF8(e.what()),amber);
        }
    }
    void finishPreview(int index) {
        plan = {};
        refresh(index);
        ui::focus(choices);
    }
    void commit(midi::Presets next) {
        std::filesystem::create_directories(file.parent_path());
        midi::savePresets(file,presets,next);
        presets.swap(next);
    }
    void importRows() {
        if (!reviewing()) return;
        try {
            const int index = int(presets.size());
            commit(plan.mergedWith(presets));
            finishPreview(index);
            report("Import complete. Select a preset and choose Recall to use it.",mint);
        } catch (const std::exception& e) {
            report(String::fromUTF8(e.what()),amber);
        }
    }
    void confirm(Action action) {
        if (!selected()) return;
        const bool updating = action == Action::update;
        const auto prompt = updating ? "Replace this preset with the current routing?" : "Delete this preset?";
        AlertWindow::showOkCancelBox(MessageBoxIconType::WarningIcon,prompt,choices.getText(),
            updating ? "Update" : "Delete","Cancel",this,
            ModalCallbackFunction::create([safe = SafePointer<RouteLibrary>(this),action,
                                           id = choices.getSelectedId()](int ok) {
                if (ok && safe && safe->choices.getSelectedId() == id) safe->edit(action);
            }));
    }
    void edit(Action action) {
        if (reviewing() || (action != Action::add && !selected())) return;
        try {
            auto next = presets;
            int index = choices.getSelectedItemIndex();
            const auto title = name.getText().trim().toStdString();
            if (action == Action::add) {
                index = int(next.size());
                next.push_back(current);
                next.back().name = title;
            } else if (action == Action::rename) {
                next[index].name = title;
            } else if (action == Action::update) {
                next[index] = current;
                next[index].name = presets[index].name;
            } else {
                next.erase(next.begin()+index);
            }
            commit(std::move(next));
            refresh(index);
            report(action == Action::remove ? "Preset deleted. Current routing unchanged."
                                            : "Saved on this computer.",mint);
        } catch (const std::exception& e) {
            report(String::fromUTF8(e.what()),amber);
        }
    }
    const midi::RoutePreset current;
    Apply apply;
    const std::filesystem::path file = pathOf(File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile(settingsFolder).getChildFile("MidiRoutes.json"));
    InterProcessLock lock{"Natterjack-MidiRoutes-1"};
    bool locked{};
    midi::Presets presets;
    midi::PresetImport plan;
    std::array<ToggleButton,5> checks;
    size_t page{};
    int savedIndex{};
    std::unique_ptr<FileChooser> chooser;
    ComboBox choices;
    TextEditor name;
    TextButton save{"Save new"}, rename{"Rename"}, update{"Update"}, remove{"Delete"},
               recall{"Recall"}, done{"Close"};
    TextButton readFile{"Import..."}, writeOne{"Export selected..."}, writeAll{"Export all..."},
               accept{"Add"}, cancel{"Cancel"};
    TextButton all{"Select all"}, none{"Clear all"}, back{"Previous"}, forward{"Next"};
    Label status;
};
}

void TimelineView::showPresets() {
    if (!canRoute() || panel.hasDialog()) return;
    try {
        auto library = std::make_unique<RouteLibrary>(midi::RoutePreset::capture({},routing,selection),
            [safe = SafePointer<TimelineView>(this)](const midi::RoutePreset& p) {
                if (!safe || !safe->canRoute()) return false;
                p.recall(safe->routing,safe->selection);
                safe->updateRouting();
                return true;
            });
        library->open();
        DialogWindow::LaunchOptions options;
        options.content.setOwned(library.release());
        options.dialogTitle = "MIDI routing presets";
        options.dialogBackgroundColour = surface;
        options.componentToCentreAround = this;
        options.resizable = false;
        panel.launchDialog(options);
    } catch (const std::exception& e) {
        panel.showError(String::fromUTF8(e.what()));
    }
}
}
