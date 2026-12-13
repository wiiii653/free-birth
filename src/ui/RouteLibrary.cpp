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

class RouteLibrary final : public Component {
public:
    using Apply = std::function<bool(const midi::RoutePreset&)>;
    RouteLibrary(midi::RoutePreset live, Apply callback)
        : current(std::move(live)), apply(std::move(callback)) {
        setSize(680,414);
        addAndMakeVisible(choices);
        choices.setBounds(20,54,324,34);
        choices.setName("Saved MIDI routing preset");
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
            b.setTitle(tip);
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
        button(accept,20,318,196,mint,"Add all previewed setups to this library");
        button(cancel,564,318,96,dim,"Discard this import");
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
        if (!lock.enter(0)) throw std::runtime_error("MIDI presets are open in another FreeBirth window.");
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
            g.drawText(s,x,y,w,26,Justification::centredLeft);
        };
        text(reviewing() ? "Review import" : "Routing presets",20,15,300,bright,22);
        text(String(int(presets.size())) + " / " + String(int(midi::presetLimit)) + " saved",560,15,104,dim);
        const char* labels[]{"Acid A","Acid B","808","909","Offset"};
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
        row(reviewing() ? "Incoming" : "Selected",selected(),128);
        row("Current",&current,168);
        g.setColour(rim);
        g.drawHorizontalLine(303,20,660);
        if (reviewing()) {
            text(String(int(plan.additions.size())) + " to add     /     " + String(plan.renamed)
                 + " renamed     /     " + String(plan.skipped) + " already saved",20,226,640,mint);
            text("Choose a setup above to inspect it. Add saves the whole preview.",20,364,640,dim);
        } else {
            text("Recall leaves the output port and Clock switch unchanged.",20,364,640,dim);
        }
    }
private:
    enum class Action { add, rename, update, remove };
    enum class Transfer { read, one, all };
    bool reviewing() const { return !plan.additions.empty(); }
    const midi::Presets& rows() const { return reviewing() ? plan.additions : presets; }
    const midi::RoutePreset* selected() const {
        const auto i = size_t(choices.getSelectedItemIndex());
        return i < rows().size() ? &rows()[i] : nullptr;
    }
    void close() {
        if (auto* dialog = findParentComponentOfClass<DialogWindow>()) dialog->exitModalState(0);
    }
    void report(String message,Colour colour) {
        status.setColour(Label::textColourId,colour);
        status.setText(message,dontSendNotification);
    }
    void select() {
        const auto* p = selected();
        if (reviewing()) {
            report("Existing presets and live routing will stay unchanged.",dim);
            repaint();
            return;
        }
        name.setText(p ? String::fromUTF8(p->name.c_str()) : String{},false);
        for (auto* b : {&rename,&remove,&update,&recall,&writeOne,&writeAll}) b->setEnabled(p != nullptr);
        report(p ? "Save new stores the current row. Rename changes only the selected name."
                 : "Name the current routing, then choose Save new.",dim);
        repaint();
    }
    void refresh(int index) {
        const bool review = reviewing();
        name.setVisible(!review);
        for (auto* b : {&rename,&remove,&update,&recall,&save,&done,&readFile,&writeOne,&writeAll})
            b->setVisible(!review);
        for (auto* b : {&accept,&cancel}) b->setVisible(review);
        choices.setName(review ? "Incoming routing preset" : "Saved MIDI routing preset");
        choices.setBounds(20,54,review ? 640 : 324,34);
        choices.clear(dontSendNotification);
        for (int i = 0; i < int(rows().size()); ++i)
            choices.addItem(String::fromUTF8(rows()[i].name.c_str()),i+1);
        choices.setSelectedItemIndex(jmin(index,int(rows().size())-1),dontSendNotification);
        select();
    }
    void choose(Transfer type) {
        const bool reading = type == Transfer::read;
        const auto folder = File::getSpecialLocation(File::userDocumentsDirectory);
        const auto initial = reading ? folder : folder.getChildFile(
            type == Transfer::one ? "Setup.fbroutes" : "Library.fbroutes");
        chooser = std::make_unique<FileChooser>(reading ? "Import routing" : "Export routing",
                                                initial,"*.fbroutes",false);
        const int flags = (reading ? FileBrowserComponent::openMode : FileBrowserComponent::saveMode)
                        | FileBrowserComponent::canSelectFiles;
        chooser->launchAsync(flags,[safe = SafePointer<RouteLibrary>(this),type](const FileChooser& fc) {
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
            accept.setButtonText("Add " + String(int(plan.additions.size()))
                                 + (plan.additions.size() == 1 ? " preset" : " presets"));
            refresh(0);
            choices.grabKeyboardFocus();
        } catch (const std::exception& e) {
            report(String::fromUTF8(e.what()),amber);
        }
    }
    void finishPreview(int index) {
        plan = {};
        refresh(index);
        choices.grabKeyboardFocus();
    }
    void commit(midi::Presets next) {
        std::filesystem::create_directories(file.parent_path());
        midi::savePresets(file,presets,next);
        presets.swap(next);
    }
    void importRows() {
        if (!reviewing()) return;
        try {
            const int index = int(presets.size()) + choices.getSelectedItemIndex();
            auto next = presets;
            next.insert(next.end(),plan.additions.begin(),plan.additions.end());
            commit(std::move(next));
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
        .getChildFile("FreeBirth").getChildFile("MidiRoutes.json"));
    InterProcessLock lock{"FreeBirth-MidiRoutes-1"};
    bool locked{};
    midi::Presets presets;
    midi::PresetImport plan;
    int savedIndex{};
    std::unique_ptr<FileChooser> chooser;
    ComboBox choices;
    TextEditor name;
    TextButton save{"Save new"}, rename{"Rename"}, update{"Update"}, remove{"Delete"},
               recall{"Recall"}, done{"Close"};
    TextButton readFile{"Import..."}, writeOne{"Export selected..."}, writeAll{"Export all..."},
               accept{"Add"}, cancel{"Cancel"};
    Label status;
};
}

void TimelineView::showPresets() {
    if (!canRoute() || panel.dialog) return;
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
        panel.dialog = options.launchAsync();
    } catch (const std::exception& e) {
        panel.showError(String::fromUTF8(e.what()));
    }
}
}
