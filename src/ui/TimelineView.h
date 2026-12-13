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
    void reset();
    void refresh();
    void focusEditor() { mode.grabKeyboardFocus(); }
    void visibilityChanged() override;
private:
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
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
    int position = -1, bar = 0, idle = 0;
    bool learning = false, scanned = false;
    int patternBars = 4;
};
}
