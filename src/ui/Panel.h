#pragma once
#include "audio/Device.h"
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
    struct Style final : juce::LookAndFeel_V4 {
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                                  bool, bool) override;
        void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
        juce::Label* createSliderTextBox(juce::Slider&) override;
    } style;
    Device& device;
    juce::TextButton play{"Play"}, stop{"Stop"}, mute{"Mute"}, settings{"Audio setup"};
    juce::Slider tempo, gain;
    juce::TooltipWindow tips{this, 500};
    juce::Component::SafePointer<juce::DialogWindow> dialog;
    juce::String status;
    float meter = 0;
};
}
