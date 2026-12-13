#pragma once
#include "sequencer/Session.h"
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
    void focusEditor() { mode.grabKeyboardFocus(); }
    void visibilityChanged() override;
private:
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
    int destination() const { return juce::jlimit(0, midi::Mapping::targets - 1, destinations.getSelectedId() - 1); }
    void showMapping();
    void scan();
    void connect();
    void applyControls();
    void edit(int column, int row);
    Panel& panel;
    Engine& engine;
    SessionHistory changes;
    std::array<std::array<juce::TextButton, 6>, Song::capacity> cells;
    juce::TextButton mode{"Pattern"}, undo{"Undo"}, redo{"Redo"}, stems{"Export stems"};
    juce::TextButton learn{"Learn"}, unbind{"Clear"}, sync{"Follow clock"}, refreshPorts{"Scan"};
    juce::ComboBox length, ports, destinations;
    juce::Array<juce::MidiDeviceInfo> devices;
    std::unique_ptr<juce::MidiInput> input;
    int checkPort = 0;
    int position = -1, bar = 0, idle = 0;
    bool learning = false, scanned = false;
    int patternBars = 4;
};
}
