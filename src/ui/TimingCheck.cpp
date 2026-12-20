#include "Panel.h"
#include "midi/Loopback.h"
#include <functional>
#include <memory>

namespace fb {
using namespace juce;
namespace {
using Capture = midi::ClockReturn;
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, dim{0xffb8c2ce},
             ink{0xff101316}, surface{0xff202328}, rim{0xff373b42}, bright{0xfff0f3f5};

// Declared before the input handles so callbacks outlive both devices.
struct ReturnInput final : MidiInputCallback {
    Capture capture;
    void handleIncomingMidiMessage(MidiInput*,const MidiMessage& msg) override {
        if (msg.getRawDataSize() == 1)
            capture.receive(msg.getRawData()[0],Capture::Time(Time::getMillisecondCounterHiRes()*1000));
    }
};

struct Run {
    ReturnInput returns[2];
    std::unique_ptr<MidiInput> ports[2];
    double deadline{};
    int bpm{}, polls{};

    bool present() const {
        const auto available=MidiInput::getAvailableDevices();
        for (auto& port : ports)
            if (std::none_of(available.begin(),available.end(),[&](const auto& info) {
                return info.identifier==port->getIdentifier() && info.name==port->getName();
            })) return false;
        return true;
    }
};

class TimingCheck final : public ui::Group, private Timer {
public:
    TimingCheck(Engine& source, String controller, String settings, bool armed, std::function<bool(bool)> ready)
        : engine(source), setup(std::move(settings)), connected(std::move(ready)) {
        setTitle("MIDI timing check");
        setSize(600,474);
        for (auto info : MidiInput::getAvailableDevices())
            if (info.identifier != controller) devices.add(info);
        for (int i=0; i<2; ++i) {
            auto& box = inputs[i];
            addAndMakeVisible(box);
            box.setBounds(136,91+i*43,442,34);
            box.setName("Clock return for output " + String(i+1));
            box.setTitle(box.getName());
            box.setTextWhenNothingSelected("Choose a MIDI input");
            box.setColour(ComboBox::backgroundColourId,ink);
            box.setColour(ComboBox::outlineColourId,rim);
            for (int j=0; j<devices.size(); ++j) box.addItem(devices[j].name,j+1);
            box.onChange = [this] { clearResult(); };
            box.setEnabled(armed && devices.size()>=2);
        }
        auto button = [this](TextButton& b,int x,int w,Colour colour) {
            addAndMakeVisible(b);
            b.setBounds(x,417,w,36);
            b.setColour(TextButton::buttonColourId,colour);
            b.setColour(TextButton::textColourOffId,ink);
        };
        button(play,22,183,mint);
        play.setTitle("Play and measure MIDI timing");
        button(copy,215,155,violet);
        copy.setTitle("Copy timing report");
        button(close,452,126,dim);
        addAndMakeVisible(status);
        status.setBounds(17,365,566,40);
        status.setColour(Label::textColourId,bright);
        status.setFont(FontOptions(15));
        play.onClick = [this] {
            if (run) finish("Cancelled. Playback stopped.");
            else begin();
        };
        copy.onClick = [this] {
            if (!result) return;
            SystemClipboard::copyTextToClipboard("Natterjack " NATTERJACK_VERSION " MIDI loopback\n" + setup +
                "\n" + String(tempo) + " BPM, 96 paired clock pulses\nReturn 2 minus return 1, median " +
                signedMs(result->medianMs) + "\np95 absolute deviation " + String(result->jitterMs,2) + " ms");
            copy.setButtonText("Copied");
        };
        close.onClick = [this] {
            if (run) finish({});
            if (auto* dialog = findParentComponentOfClass<DialogWindow>()) dialog->exitModalState(0);
        };
        clearResult();
        if (!armed) tell("Select Both in Split MIDI, then turn on Clk 1+2 in Song.");
        else if (devices.size()<2) tell("Need two free MIDI inputs. Disconnect MIDI in or attach returns and reopen.");
    }
    ~TimingCheck() override {
        stopTimer();
        if (run) engine.stop();
    }

    void paint(Graphics& g) override {
        g.fillAll(surface);
        auto label = [&](String s,int x,int y,int w,Colour colour,int size=16) {
            g.setColour(colour);
            g.setFont(FontOptions(float(size),Font::bold));
            ui::drawText(g, s,x,y,w,30,Justification::centredLeft);
        };
        label("MIDI timing check",22,11,330,bright,23);
        label("96 clock pulses",439,13,142,dim);
        label("Loop each output back to a separate input. Keep other clocks off.",22,49,556,dim);
        label("Return 1",22,93,110,mint);
        label("Return 2",22,136,110,violet);
        label(setup,22,180,556,dim,15);
        g.setColour(ink);
        g.fillRoundedRectangle(22.f,219.f,556.f,137.f,8.f);
        if (result) {
            label("Median 2 - 1    " + signedMs(result->medianMs),36,226,303,mint,19);
            label("Jitter p95    " + String(result->jitterMs,2) + " ms",352,226,218,violet,17);
            double scale=1;
            for (double gap : result->gapsMs) scale=std::max(scale,std::abs(gap-result->medianMs));
            g.setColour(rim);
            g.drawHorizontalLine(291,36.f,564.f);
            for (int i=0; i<Capture::pulses; ++i) {
                const float y=float(291-29*(result->gapsMs[i]-result->medianMs)/scale);
                g.setColour(y<=291 ? mint : violet);
                g.fillRect(36.f+i*5.5f,std::min(291.f,y)-1,3.8f,std::abs(291.f-y)+2);
            }
            label("Deviation from median    " + String::charToString(0xb1) + String(scale,2) + " ms",36,322,390,dim,14);
            label("96 pairs",494,322,80,dim,14);
        } else if (run) {
            for (int i=0; i<2; ++i) {
                int n=std::max(0,run->returns[i].capture.progress());
                label("Return " + String(i+1) + "     " + String(n) + " / 96",38,237+58*i,165,i ? violet : mint);
                g.setColour(rim);
                g.fillRoundedRectangle(210.f,247.f+58*i,348.f,10.f,4.f);
                g.setColour(i ? violet : mint);
                if (n) g.fillRoundedRectangle(210.f,247.f+58*i,348.f*n/96,10.f,4.f);
            }
        } else {
            label("Before you play",38,233,490,amber,18);
            label("Check levels. The current mix plays and enabled parts send notes.",38,269,527,bright);
            label("For clock only, turn off all four MIDI tracks in Song.",38,305,527,dim);
        }
    }

private:
    void tell(String message) { status.setText(message,dontSendNotification); repaint(); }
    void clearResult() {
        result.reset();
        copy.setEnabled(false);
        copy.setButtonText("Copy report");
        int a=inputs[0].getSelectedId(), b=inputs[1].getSelectedId();
        play.setEnabled(a && b && devices[a-1].identifier!=devices[b-1].identifier);
        tell(a && b && !play.isEnabled() ? "Choose two different return ports." :
             a && b ? "Playback stops automatically. Return ports close after each run."
                    : "Choose the two inputs that receive your clock signals.");
    }
    void begin() {
        clearResult();
        if (!play.isEnabled() || !connected(true) || engine.playing())
            return tell("Check the outputs and audio device, then reopen Timing check.");
        auto candidate=std::make_unique<Run>();
        for (int i=0; i<2; ++i) {
            const auto info=devices[inputs[i].getSelectedId()-1];
            auto& port=candidate->ports[i];
            port=MidiInput::openDevice(info.identifier,&candidate->returns[i]);
            if (!port || port->getIdentifier()!=info.identifier || port->getName()!=info.name)
                return tell("Could not open return " + String(i+1) + ". Check the connection and reopen.");
        }
        if (!candidate->present() || !connected(true) || engine.playing())
            return tell("Devices changed. Check both cables and reopen Timing check.");
        candidate->bpm=engine.bpm();
        for (auto& port : candidate->ports) port->start();
        candidate->deadline=Time::getMillisecondCounterHiRes()+240000.0/candidate->bpm+2000;
        run=std::move(candidate);
        for (auto& box : inputs) box.setEnabled(false);
        play.setButtonText("Stop check");
        play.setColour(TextButton::buttonColourId,amber);
        engine.play();
        startTimerHz(30);
        tell("Measuring MIDI clock on both returns.");
    }
    void finish(String message) {
        stopTimer();
        engine.stop();
        run.reset();
        for (auto& box : inputs) box.setEnabled(true);
        play.setButtonText("Play & measure");
        play.setColour(TextButton::buttonColourId,mint);
        copy.setEnabled(result.has_value());
        tell(message);
    }
    void timerCallback() override {
        if (!connected(false) || !engine.playing() || engine.bpm()!=run->bpm)
            return finish("Playback, tempo or device changed. Check the setup and retry.");
        const auto& a=run->returns[0].capture;
        const auto& b=run->returns[1].capture;
        if (a.progress()<0 || b.progress()<0)
            return finish("Interrupted transport. Check for another clock source.");
        const bool done=a.progress()==Capture::pulses && b.progress()==Capture::pulses;
        if (done || ++run->polls%15==0) {
            if (!run->present()) return finish("A MIDI return disconnected. Reconnect and reopen Timing check.");
            if (!connected(true)) return finish("An output changed. Check the setup and reopen Timing check.");
        }
        if (done) {
            tempo=run->bpm;
            result=Capture::compare(a,b,tempo);
            if (!result) return finish("Irregular clock. Check for lost or duplicate pulses and try again.");
            const auto gap=result->medianMs;
            return finish(std::abs(gap)<0.005 ? "The median return times match." :
                "Return 2 arrived " + String(std::abs(gap),2) + (gap>0 ? " ms later." : " ms earlier.") +
                " Includes both cable paths and drivers.");
        }
        if (Time::getMillisecondCounterHiRes()>=run->deadline)
            return finish("Timed out. Check that both inputs receive MIDI Start and clock.");
        repaint();
    }
    static String signedMs(double ms) { return (ms>0 ? "+" : "") + String(ms,2) + " ms"; }
    Engine& engine;
    String setup;
    std::function<bool(bool)> connected;
    Array<MidiDeviceInfo> devices;
    ComboBox inputs[2];
    TextButton play{"Play & measure"},copy{"Copy report"},close{"Close"};
    Label status;
    int tempo{};
    std::optional<Capture::Result> result;
    std::unique_ptr<Run> run;
};
}

void TimelineView::showTiming() {
    if (!canRoute() || panel.hasDialog() || !output.dual()) return;
    auto* audio=panel.audioDevice().manager.getCurrentAudioDevice();
    if (!audio) return;
    const auto split=output.split();
    const int first=routing.offsetMs();
    const int rate=roundToInt(audio->getCurrentSampleRate());
    const int frames=audio->getCurrentBufferSizeSamples();
    const auto setup=String(rate) + " Hz   /   " + String(frames) + " frames      Offsets   " + String(first) +
        " ms   /   " + String(split.offsetMs.value_or(first)) + " ms";
    DialogWindow::LaunchOptions options;
    options.content.setOwned(new TimingCheck(engine,input ? input->getIdentifier() : String{},setup,
        split.clock==3 && (selection & midi::Output::clockBit),
        [safe=SafePointer<TimelineView>(this),first,split,rate,frames](bool checkDevices) {
            if (!safe || !safe->panel.audioDevice().ready() || !safe->output.dual() || safe->engine.midiIn.external() ||
                !(safe->selection & midi::Output::clockBit) || safe->output.split().clock!=3 ||
                safe->output.split().offsetMs!=split.offsetMs || safe->routing.offsetMs()!=first) return false;
            if (!checkDevices) return true;
            if (safe->output.overloaded() != 0) return false;
            auto* device=safe->panel.audioDevice().manager.getCurrentAudioDevice();
            return device && roundToInt(device->getCurrentSampleRate())==rate &&
                   device->getCurrentBufferSizeSamples()==frames && safe->output.available();
        }));
    options.dialogTitle="MIDI timing check";
    options.dialogBackgroundColour=surface;
    options.componentToCentreAround=this;
    options.resizable=false;
    panel.launchDialog(options);
}
}
