#pragma once
#include "sequencer/Session.h"
#include <array>
#include "midi/Port.h"
#include "sequencer/Arrangement.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace fb {
class Panel;
class TimelineView final : public juce::Component, private juce::MidiInputCallback {
public:
    explicit TimelineView(Panel&);
    ~TimelineView() override;
    void paint(juce::Graphics&) override;
    void poll();
    void history(bool redo);
    bool canUndo() { return changes.canUndo() || idle; }
    bool canRedo() { return changes.canRedo(); }
    void reset();
    void refresh();
    void changeRange(int delta);
    void focusEditor() { mode.grabKeyboardFocus(); }
    void visibilityChanged() override;
private:
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
    int destination() const { return juce::jlimit(0, midi::Mapping::targets - 1, destinations.getSelectedId() - 1); }
    void showMapping();
    void scan();
    void connect();
    void scanOutputs();
    void disconnectOutput();
    void connectOutput();
    void updateRouting();
    void showRouting();
    void showPresets();
    void showSplit();
    void showTiming();
    void showSplitLabels();
    bool canRoute() const;
    void outputControls();
    void applyControls();
    void edit(int column, int row);
    struct Cell final : juce::TextButton {
        TimelineView* view = nullptr;
        int column = 0;
        juce::String help;
        void mouseUp(const juce::MouseEvent&) override;
    };
    void arrange(Arrangement);
    void pick(int);
    void openClip(int column, int row);
    void showRangeMenu();
    void updateRangeControl();
    int selected = 0;
    int rangeStart = 0;
    juce::TextButton capture{"Capture"}, duplicate{"Duplicate"}, earlier{"Left"}, later{"Right"},
                     remove{"Delete"}, carry{"Carry"}, sceneRange{"Scenes 1-16"};
    juce::ComboBox sceneNumber;
    juce::Slider duration;
    Panel& panel;
    Engine& engine;
    SessionHistory changes;
    static constexpr int visibleColumns = 16;
    std::array<std::array<Cell, 6>, visibleColumns> cells;
    juce::TextButton mode{"Pattern"}, undo{"Undo"}, redo{"Redo"}, stems{"Export stems"};
    juce::TextButton learn{"Learn"}, unbind{"Clear"}, sync{"Follow clock"}, refreshPorts{"Scan"};
    juce::ComboBox length, ports, destinations;
    juce::Array<juce::MidiDeviceInfo> devices;
    std::unique_ptr<juce::MidiInput> input;
    midi::Port output{engine.midiOut};
    juce::Array<juce::MidiDeviceInfo> outputs;
    juce::ComboBox outPorts;
    juce::TextButton splitButton{"Split MIDI"}, timing{"Timing check"};
    juce::TextButton outScan{"Scan"}, clockOut{"Clock"}, panic{"Panic"};
    std::array<juce::TextButton,4> routes;
    std::array<juce::ComboBox,4> channelBoxes;
    juce::Slider offset;
    juce::TextButton defaults{"Reset"}, presets{"Routing presets"};
    midi::Routing routing;
    int baseLead{};
    unsigned selection = midi::Output::all;
    int checkOutput = 0;
    int checkPort = 0;
    int position = -1, bar = 0, idle = 0;
    bool learning = false, scanned = false;
    int patternBars = 4;
};
}
