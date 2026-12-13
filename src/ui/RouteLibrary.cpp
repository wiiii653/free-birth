#include "Panel.h"
#include "TimelineView.h"
#include "midi/Presets.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, dim{0xffb8c2ce},
             ink{0xff101316}, surface{0xff202328}, rim{0xff373b42}, bright{0xfff0f3f5};

std::filesystem::path presetFile() {
    const auto path = File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile("FreeBirth").getChildFile("MidiRoutes.json").getFullPathName();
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
        setSize(680,366);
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
        button(done,564,312,96,dim,"Close without recalling a preset");
        save.onClick = [this] { edit(Action::add); };
        rename.onClick = [this] { edit(Action::rename); };
        update.onClick = [this] { confirm(Action::update); };
        remove.onClick = [this] { confirm(Action::remove); };
        done.onClick = [this] { close(); };
        recall.onClick = [this] {
            if (!selected()) return;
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
        text("Routing presets",20,15,300,bright,22);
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
        row("Selected",selected(),128);
        row("Current",&current,168);
        g.setColour(rim);
        g.drawHorizontalLine(303,20,660);
        text("Recall leaves the output port and Clock switch unchanged.",20,316,531,dim);
    }
private:
    enum class Action { add, rename, update, remove };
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
        const auto* p = selected();
        name.setText(p ? String::fromUTF8(p->name.c_str()) : String{},false);
        for (auto* b : {&rename,&remove,&update,&recall}) b->setEnabled(p != nullptr);
        report(p ? "Save new stores the current row. Rename changes only the selected name."
                 : "Name the current routing, then choose Save new.",dim);
        repaint();
    }
    void refresh(int index) {
        choices.clear(dontSendNotification);
        for (int i = 0; i < int(presets.size()); ++i)
            choices.addItem(String::fromUTF8(presets[i].name.c_str()),i+1);
        choices.setSelectedItemIndex(jmin(index,int(presets.size())-1),dontSendNotification);
        select();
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
        if (action != Action::add && !selected()) return;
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
            std::filesystem::create_directories(file.parent_path());
            midi::savePresets(file,presets,next);
            presets.swap(next);
            refresh(index);
            report(action == Action::remove ? "Preset deleted. Current routing unchanged."
                                            : "Saved on this computer.",mint);
        } catch (const std::exception& e) {
            report(String::fromUTF8(e.what()),amber);
        }
    }
    const midi::RoutePreset current;
    Apply apply;
    const std::filesystem::path file = presetFile();
    InterProcessLock lock{"FreeBirth-MidiRoutes-1"};
    bool locked{};
    midi::Presets presets;
    ComboBox choices;
    TextEditor name;
    TextButton save{"Save new"}, rename{"Rename"}, update{"Update"}, remove{"Delete"},
               recall{"Recall"}, done{"Close"};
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
