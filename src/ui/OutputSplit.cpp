#include "Panel.h"
#include "TimelineView.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, dim{0xffb8c2ce},
             ink{0xff101316}, surface{0xff202328}, rim{0xff373b42}, bright{0xfff0f3f5};

class OutputSplit final : public Component {
public:
    using Apply = std::function<bool(const MidiDeviceInfo*,midi::Split)>;
    OutputSplit(const MidiDeviceInfo& first, const String& second, midi::Split current, Apply fn)
        : firstName(first.name), layout(current), apply(std::move(fn)), wasDual(second.isNotEmpty()) {
        setSize(600,370);
        addAndMakeVisible(ports);
        ports.setBounds(124,92,454,34);
        ports.setName("Second MIDI output");
        ports.setColour(ComboBox::backgroundColourId,ink);
        ports.setColour(ComboBox::outlineColourId,rim);
        ports.addItem("Off  /  Send everything to output 1",1);
        for (const auto& port : MidiOutput::getAvailableDevices()) {
            if (port.identifier == first.identifier) continue;
            devices.add(port);
            ports.addItem(port.name,devices.size()+1);
            if (port.identifier == second) ports.setSelectedId(devices.size()+1,dontSendNotification);
        }
        if (second.isEmpty()) ports.setSelectedId(1,dontSendNotification);
        ports.setTextWhenNothingSelected("Device missing. Cancel and scan again.");
        ports.onChange = [this] { refresh(); };
        auto button = [this](TextButton& b,int x,int y,int w,Colour colour,String title) {
            addAndMakeVisible(b);
            b.setBounds(x,y,w,34);
            b.setColour(TextButton::buttonColourId,colour);
            b.setColour(TextButton::buttonOnColourId,violet);
            b.setColour(TextButton::textColourOffId,ink);
            b.setColour(TextButton::textColourOnId,ink);
            b.setTitle(title);
            b.setTooltip(title);
        };
        for (int i = 0; i < 4; ++i) {
            button(parts[i],22+140*i,174,135,mint,"Move this track between output 1 and output 2");
            parts[i].onClick = [this,i] { layout.second ^= 1u<<i; refresh(); };
        }
        for (int i = 0; i < 3; ++i) {
            const String name = i == 2 ? "Both" : "Output " + String(i+1);
            clocks[i].setButtonText(name);
            button(clocks[i],124+153*i,225,148,dim,"Send Start, clock and Stop to " + name);
            clocks[i].onClick = [this,i] { layout.clock = unsigned(i+1); refresh(); };
        }
        button(save,22,316,160,mint,"Apply output assignments");
        button(cancel,456,316,122,dim,"Close without changes");
        cancel.onClick = [this] { close(); };
        save.onClick = [this] {
            const int index = ports.getSelectedId()-2;
            if (index < -1 || index >= devices.size()) return;
            if (apply(index < 0 ? nullptr : &devices.getReference(index),layout)) close();
            else {
                failed = true;
                save.setEnabled(false);
                repaint();
            }
        };
        refresh();
    }
    void paint(Graphics& g) override {
        g.fillAll(surface);
        auto label = [&](String s,int x,int y,int width,Colour colour,int size = 16) {
            g.setColour(colour);
            g.setFont(FontOptions(float(size),Font::bold));
            g.drawText(s,x,y,width,30,Justification::centredLeft);
        };
        label("Split MIDI",22,11,220,bright,23);
        label("This session only",438,13,142,dim);
        label("Output 1",22,50,100,mint);
        label(firstName,134,50,442,bright);
        label("Output 2",22,94,100,violet);
        label("Track destinations",22,135,300,bright);
        label("Clock",22,227,100,amber);
        if (failed) label("Could not apply. Cancel, check the devices and scan again.",22,270,556,amber);
        else if (devices.isEmpty()) label("Connect another MIDI output and reopen this window.",22,270,556,amber);
        else if (ports.getSelectedId() == 1 && wasDual) label("Turning off output 2 routes all parts to 1 and disarms Clock.",22,270,556,amber);
        else label("Clock follows the Song switch. Both outputs share one offset.",22,270,556,dim);
    }
private:
    void close() {
        if (auto* dialog = findParentComponentOfClass<DialogWindow>()) dialog->exitModalState(0);
    }
    void refresh() {
        const bool dual = ports.getSelectedId()>1;
        const char* names[]{"Acid A","Acid B","808","909"};
        for (int i = 0; i < 4; ++i) {
            const bool two = dual && (layout.second & (1u<<i));
            const auto title = String(names[i]) + (two ? "  /  Out 2" : "  /  Out 1");
            parts[i].setButtonText(title);
            parts[i].setTitle(title);
            parts[i].setToggleState(two,dontSendNotification);
            parts[i].setEnabled(dual);
        }
        for (int i = 0; i < 3; ++i) {
            clocks[i].setToggleState((dual ? layout.clock : 1u) == unsigned(i+1),dontSendNotification);
            clocks[i].setEnabled(dual);
        }
        save.setEnabled(!failed && ports.getSelectedId()>0);
        repaint();
    }
    String firstName;
    midi::Split layout;
    Apply apply;
    const bool wasDual;
    bool failed{};
    Array<MidiDeviceInfo> devices;
    ComboBox ports;
    std::array<TextButton,4> parts;
    std::array<TextButton,3> clocks;
    TextButton save{"Apply"}, cancel{"Cancel"};
};
}

void TimelineView::showSplit() {
    const int index = outPorts.getSelectedId()-2;
    if (!canRoute() || panel.dialog || !output.connected() || index < 0 || index >= outputs.size()) return;
    auto content = std::make_unique<OutputSplit>(outputs[index],output.secondId(),output.split(),
        [safe = SafePointer<TimelineView>(this)](const MidiDeviceInfo* port,midi::Split layout) {
            if (!safe || !safe->canRoute() || !safe->output.connected()) return false;
            auto flags = safe->selection;
            if (!port && safe->output.dual()) flags &= midi::Output::all;
            const bool ok = safe->output.setSplit(port,layout,flags,safe->routing);
            if (ok) safe->selection = flags;
            safe->showSplitLabels();
            if (!safe->output.connected()) safe->disconnectOutput();
            safe->outputControls();
            safe->repaint();
            return ok;
        });
    DialogWindow::LaunchOptions options;
    options.content.setOwned(content.release());
    options.dialogTitle = "Split MIDI outputs";
    options.dialogBackgroundColour = surface;
    options.componentToCentreAround = this;
    options.resizable = false;
    panel.dialog = options.launchAsync();
}
}
