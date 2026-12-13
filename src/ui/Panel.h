#pragma once
#include "audio/Device.h"
#include "sequencer/PatternEditor.h"
#include <array>
#include <juce_audio_utils/juce_audio_utils.h>

namespace fb {
class Panel final : public juce::Component, private juce::Timer {
public:
    explicit Panel(Device&);
    ~Panel() override;
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void showSettings();
    void togglePlayback();
    void selectStep(int);
    void editStep(Step);
    void setupPattern();
    void updateHistory();
    void setupVoice();
    void addButton(juce::TextButton&, juce::Rectangle<int>, juce::Colour on);
    void addSlider(juce::Slider&, juce::Rectangle<int>, const juce::String& name,
                   int low, int high, int initial, const juce::String& unit, bool rotary = false);
    struct Style final : juce::LookAndFeel_V4 {
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                                  bool, bool) override;
        void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float,
                              juce::Slider&) override;
        juce::Label* createSliderTextBox(juce::Slider&) override;
    } style;
    Device& device;
    PatternEditor editor;
    juce::TextButton undo{"Undo"}, redo{"Redo"}, clear{"Clear"}, restore{"Starter"};
    juce::TextButton play{"Play"}, stop{"Stop"}, mute{"Mute"}, settings{"Audio setup"};
    juce::TextButton monitor{"440 Hz"}, saw{"Saw"}, square{"Square"};
    juce::Slider tempo, gain, note, velocity, gate;
    std::array<juce::Slider, acid::square> knobs;
    struct Column { juce::TextButton pitch, on, accent, slide; };
    std::array<Column, Clock::steps> columns;
    int selected = 0;
    juce::TooltipWindow tips{this, 500};
    juce::Component::SafePointer<juce::DialogWindow> dialog;
    juce::String status;
    float meter = 0;
};
}
