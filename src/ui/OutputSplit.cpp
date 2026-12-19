#include "Panel.h"
#include "TimelineView.h"

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, dim{0xffb8c2ce},
             ink{0xff101316}, surface{0xff202328}, rim{0xff373b42}, bright{0xfff0f3f5};

class OutputSplit final : public ui::Group {
public:
    using Apply = std::function<bool(const MidiDeviceInfo*,midi::Split,int)>;
    OutputSplit(const MidiDeviceInfo& first, const String& second, midi::Split current, int primary, int lead, Apply fn)
        : firstName(first.name), layout(current), apply(std::move(fn)), wasDual(second.isNotEmpty()), baseLead(lead) {
        setTitle("Split MIDI");
        setSize(600,500);
        addAndMakeVisible(ports);
        ports.setBounds(124,92,454,34);
        ports.setName("Second MIDI output");
        ports.setTitle(ports.getName());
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
            parts[i].setTitle(ui::trackName(i) + " output assignment");
            parts[i].setToggleable(true);
            parts[i].readValue = [this, i] { return parts[i].getToggleState() ? "Output 2" : "Output 1"; };
            parts[i].onClick = [this,i] { layout.second ^= 1u<<i; refresh(); };
        }
        for (int i = 0; i < 3; ++i) {
            const String name = i == 2 ? "Both" : "Output " + String(i+1);
            clocks[i].setButtonText(name);
            button(clocks[i],124+153*i,225,148,dim,"Send Start, clock and Stop to " + name);
            clocks[i].setTitle("MIDI clock " + name);
            clocks[i].setChoice();
            clocks[i].onClick = [this,i] { layout.clock = unsigned(i+1); refresh(); };
        }
        button(link,411,270,166,violet,"Keep output 2 at the same offset as output 1");
        link.setTitle("Link output offsets");
        link.setToggleable(true);
        link.onClick = [this] {
            if (layout.offsetMs) layout.offsetMs.reset();
            else layout.offsetMs = primaryOffset();
            refresh();
        };
        for (int i = 0; i < 2; ++i) {
            auto& slider = offsets[i];
            addAndMakeVisible(slider);
            slider.setName("Output " + String(i+1) + " timing offset");
            slider.setTitle(slider.getName());
            slider.setWantsKeyboardFocus(true);
            slider.setBounds(122,306+i*40,304,34);
            slider.setSliderStyle(Slider::LinearHorizontal);
            slider.setTextBoxStyle(Slider::TextBoxRight,false,72,29);
            slider.setTextValueSuffix(" ms");
            slider.setRange(midi::Routing::earliest,midi::Routing::latest,1);
            slider.setDoubleClickReturnValue(true,0);
            slider.setColour(Slider::thumbColourId,i ? violet : mint);
            slider.setColour(Slider::trackColourId,i ? violet : mint);
            slider.setColour(Slider::backgroundColourId,rim);
            slider.setColour(Slider::textBoxBackgroundColourId,ink);
            slider.setColour(Slider::textBoxTextColourId,bright);
            slider.setColour(Slider::textBoxOutlineColourId,rim);
            slider.setValue(i ? layout.offsetMs.value_or(primary) : primary,dontSendNotification);
            slider.onValueChange = [this,i] {
                if (i && layout.offsetMs) layout.offsetMs = roundToInt(offsets[1].getValue());
                refresh();
            };
        }
        button(save,22,446,160,mint,"Apply output assignments and timing");
        button(cancel,456,446,122,dim,"Close without changes");
        cancel.onClick = [this] { close(); };
        save.onClick = [this] {
            const int index = ports.getSelectedId()-2;
            if (index < -1 || index >= devices.size()) return;
            for (auto& slider : offsets) slider.hideTextBox(false);
            if (apply(index < 0 ? nullptr : &devices.getReference(index),layout,primaryOffset())) close();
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
            ui::drawText(g, s,x,y,width,30,Justification::centredLeft);
        };
        label("Split MIDI",22,11,220,bright,23);
        label("This session only",438,13,142,dim);
        label("Output 1",22,50,100,mint);
        label(firstName,134,50,442,bright);
        label("Output 2",22,94,100,violet);
        label("Track destinations",22,135,300,bright);
        label("Clock",22,227,100,amber);
        label("Timing offsets",22,271,300,bright);
        for (int i = 0; i < 2; ++i) {
            const int y = 307+i*40;
            const auto colour = i ? violet : mint;
            label("Output " + String(i+1),22,y,96,colour);
            if (i && ports.getSelectedId() <= 1) continue;
            if (baseLead > 0) {
                midi::Routing timing;
                timing.setOffset(roundToInt(offsets[i].getValue()));
                const int lead = timing.leadMicros(baseLead);
                const bool limited = lead > baseLead + 1000*timing.offsetMs();
                label(String(limited ? "Min lead " : "Lead ") + String(lead/1000.0,1) + " ms",
                      446,y,138,limited ? amber : colour,15);
            }
        }
        if (failed) label("Could not apply. Cancel, check the devices and scan again.",22,400,556,amber);
        else if (devices.isEmpty()) label("Connect another MIDI output and reopen this window.",22,400,556,amber);
        else if (ports.getSelectedId() == 1 && wasDual) label("Turning off output 2 routes all parts to 1 and disarms Clock.",22,400,556,amber);
        else label("Negative sends earlier. Positive sends later. Minimum lead is 1 ms.",22,400,556,dim);
    }
private:
    int primaryOffset() const { return roundToInt(offsets[0].getValue()); }
    void close() {
        if (auto* dialog = findParentComponentOfClass<DialogWindow>()) dialog->exitModalState(0);
    }
    void refresh() {
        const bool dual = ports.getSelectedId()>1;
        const char* names[]{"Acid A","Acid B","D08","D09"};
        for (int i = 0; i < 4; ++i) {
            const bool two = dual && (layout.second & (1u<<i));
            const auto title = String(names[i]) + (two ? "  /  Out 2" : "  /  Out 1");
            parts[i].setButtonText(title);
            parts[i].setToggleState(two,dontSendNotification);
            parts[i].setEnabled(dual);
        }
        for (int i = 0; i < 3; ++i) {
            clocks[i].setToggleState((dual ? layout.clock : 1u) == unsigned(i+1),dontSendNotification);
            clocks[i].setEnabled(dual);
        }
        const bool linked = !dual || !layout.offsetMs;
        link.setEnabled(dual);
        link.setButtonText(linked ? "Linked" : "Independent");
        link.setToggleState(linked,dontSendNotification);
        offsets[1].setEnabled(!linked);
        offsets[1].setValue(linked ? primaryOffset() : *layout.offsetMs,dontSendNotification);
        save.setEnabled(!failed && ports.getSelectedId()>0);
        repaint();
    }
    String firstName;
    midi::Split layout;
    Apply apply;
    const bool wasDual;
    const int baseLead;
    std::array<ui::Slider,2> offsets;
    ui::Button link;
    bool failed{};
    Array<MidiDeviceInfo> devices;
    ComboBox ports;
    std::array<ui::Button,4> parts;
    std::array<ui::Button,3> clocks;
    ui::Button save{"Apply"}, cancel{"Cancel"};
};
}

void TimelineView::showSplit() {
    const int index = outPorts.getSelectedId()-2;
    if (!canRoute() || panel.hasDialog() || !output.connected() || index < 0 || index >= outputs.size()) return;
    auto content = std::make_unique<OutputSplit>(outputs[index],output.secondId(),output.split(),routing.offsetMs(),baseLead,
        [safe = SafePointer<TimelineView>(this)](const MidiDeviceInfo* port,midi::Split layout,int primary) {
            if (!safe || !safe->canRoute() || !safe->output.connected()) return false;
            auto nextSelection = safe->selection;
            if (!port && safe->output.dual()) nextSelection &= midi::Output::all;
            auto nextRouting = safe->routing;
            nextRouting.setOffset(primary);
            const bool ok = safe->output.setSplit(port,layout,nextSelection,nextRouting);
            if (ok) {
                safe->selection = nextSelection;
                safe->routing = nextRouting;
                safe->showRouting();
            }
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
    panel.launchDialog(options);
}
}
