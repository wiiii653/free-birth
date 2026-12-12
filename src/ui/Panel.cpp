#include "Panel.h"
#include <array>
#include <cmath>

namespace fb {
using namespace juce;
namespace {
const Colour base{0xff121417}, surface{0xff202328}, rim{0xff373b42}, ink{0xff090c0e},
             bright{0xfff0f3f5}, dim{0xffa9b1bd}, mint{0xff63ebc1}, amber{0xffffb24f};

void label(Graphics& g, String text, int x, int y, int w, int h, float size, Colour colour,
           Justification align = Justification::centredLeft) {
    g.setColour(colour);
    g.setFont(FontOptions(size, Font::bold));
    g.drawText(text, x, y, w, h, align);
}

void box(Graphics& g, Rectangle<float> bounds, Colour fill, Colour stroke, float corner = 10) {
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, corner);
    g.setColour(stroke);
    g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1);
}
}

void Panel::Style::drawButtonBackground(Graphics& g, Button& b, const Colour& colour,
                                        bool hover, bool down) {
    const auto fill = down ? colour.darker(0.2f) : hover ? colour.brighter(0.13f) : colour;
    box(g, b.getLocalBounds().toFloat().reduced(1), fill,
        b.hasKeyboardFocus(true) ? bright : fill.brighter(0.12f), 6);
}

void Panel::Style::drawButtonText(Graphics& g, TextButton& b, bool, bool) {
    const auto text = b.getButtonText();
    const bool isPlay = text == "Play";
    const bool icon = isPlay || text == "Stop";
    const auto colour = !b.isEnabled() ? dim : isPlay || b.getToggleState() ? ink : bright;
    const float x = b.getWidth() * 0.5f - 32, y = b.getHeight() * 0.5f;
    g.setColour(colour);
    if (isPlay) {
        Path p;
        p.addTriangle(x, y - 7, x + 12, y, x, y + 7);
        g.fillPath(p);
    } else if (icon) {
        g.fillRoundedRectangle(x, y - 6, 12, 12, 1.5f);
    }
    label(g, text, icon ? 20 : 0, 0, b.getWidth() - (icon ? 20 : 0), b.getHeight(),
          icon ? 18.f : 15.f, colour, Justification::centred);
}

Label* Panel::Style::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(FontOptions(s.getName() == "Tempo" ? 40.f : 16.f, Font::bold));
    return l;
}

Panel::Panel(Device& d) : device(d) {
    setSize(880, 452);
    setOpaque(true);
    setWantsKeyboardFocus(true);
    for (auto* b : {&play, &stop, &mute, &settings}) {
        addAndMakeVisible(b);
        b->setLookAndFeel(&style);
        b->setColour(TextButton::buttonColourId, b == &play ? mint : Colour{0xff343941});
        b->setColour(TextButton::buttonOnColourId, amber);
        b->setWantsKeyboardFocus(true);
    }
    play.setBounds(44, 153, 114, 64);
    stop.setBounds(164, 153, 110, 64);
    mute.setBounds(746, 100, 88, 36);
    settings.setBounds(725, 19, 131, 40);
    mute.setClickingTogglesState(true);
    play.onClick = [this] { if (device.ready()) device.engine.play(); };
    stop.onClick = [this] { device.engine.stop(); };
    mute.onClick = [this] { device.engine.mute(mute.getToggleState()); };
    settings.onClick = [this] { showSettings(); };
    play.setTooltip("Start the stopped clock. Space toggles playback.");
    stop.setTooltip("Stop and rewind to step 01.");
    mute.setTooltip("Silence the output without stopping the clock (M).");
    settings.setTooltip("Choose output device, sample rate and buffer size.");

    tempo.setName("Tempo");
    gain.setName("Gain");
    for (auto* s : {&tempo, &gain}) {
        addAndMakeVisible(s);
        s->setLookAndFeel(&style);
        s->setSliderStyle(Slider::LinearHorizontal);
        s->setWantsKeyboardFocus(true);
        s->setColour(Slider::thumbColourId, mint);
        s->setColour(Slider::trackColourId, mint.darker(0.2f));
        s->setColour(Slider::backgroundColourId, ink);
        s->setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        s->setColour(Slider::textBoxTextColourId, bright);
    }
    tempo.setRange(Clock::minBpm, Clock::maxBpm, 1);
    tempo.setTextBoxStyle(Slider::TextBoxAbove, false, 114, 49);
    tempo.setDoubleClickReturnValue(true, Engine::defaultTempo);
    tempo.setValue(Engine::defaultTempo, dontSendNotification);
    tempo.setBounds(300, 144, 116, 84);
    tempo.onValueChange = [this] { device.engine.setTempo(roundToInt(tempo.getValue())); };
    tempo.setTooltip("40 to 300 BPM. Click the number to type, double-click the slider to reset.");
    gain.setRange(Engine::minGain, Engine::maxGain, 1);
    gain.setTextBoxStyle(Slider::TextBoxRight, false, 74, 30);
    gain.setTextValueSuffix(" dB");
    gain.setDoubleClickReturnValue(true, Engine::defaultGain);
    gain.setValue(Engine::defaultGain, dontSendNotification);
    gain.setBounds(520, 190, 316, 40);
    gain.onValueChange = [this] { device.engine.setGain(roundToInt(gain.getValue())); };
    gain.setTooltip("Peak gain in dB. Double-click the slider to reset to -30 dB.");
    timerCallback();
    startTimerHz(30);
}

Panel::~Panel() {
    stopTimer();
    if (dialog != nullptr)
        delete dialog.getComponent();
    for (Component* c : getChildren())
        c->setLookAndFeel(nullptr);
}

void Panel::togglePlayback() {
    if (device.engine.playing())
        device.engine.stop();
    else if (device.ready())
        device.engine.play();
}

bool Panel::keyPressed(const KeyPress& key) {
    if (key == KeyPress::spaceKey)
        togglePlayback();
    else if (key.isKeyCode('M'))
        mute.triggerClick();
    else
        return false;
    return true;
}

void Panel::showSettings() {
    if (dialog != nullptr) {
        dialog->toFront(true);
        return;
    }
    DialogWindow::LaunchOptions options;
    auto* selector = new AudioDeviceSelectorComponent(device.manager, 0, 0, 1, 2,
                                                       false, false, false, false);
    selector->setSize(510, 340);
    options.content.setOwned(selector);
    options.dialogTitle = "Audio setup";
    options.dialogBackgroundColour = surface;
    options.componentToCentreAround = this;
    options.resizable = false;
    dialog = options.launchAsync();
}

void Panel::timerCallback() {
    const bool ready = device.ready();
    play.setEnabled(ready);
    if (device.updateStatus(status))
        settings.setTooltip(status + "\nChoose output device, sample rate and buffer size.");
    meter = ready ? jmax(device.engine.takePeak(), meter * 0.85f) : 0.f;
    if (meter < 0.00001f)
        meter = 0;
    repaint();
}

void Panel::paint(Graphics& g) {
    const bool running = device.engine.playing();
    const int step = running ? device.engine.step() : 0;
    g.fillAll(base);
    for (int i = 0; i < 5; ++i) {
        const float h = std::array{12.f, 24.f, 34.f, 20.f, 10.f}[i];
        g.setColour(mint);
        g.fillRoundedRectangle(26.f + 7 * i, 39 - h / 2, 4.f, h, 2.f);
    }
    label(g, "FreeBirth", 70, 18, 188, 42, 30, bright);
    label(g, status, 240, 20, 466, 38, 15, device.ready() ? dim : amber, Justification::centredRight);

    box(g, {24, 80, 414, 172}, surface, rim);
    label(g, "TRANSPORT", 46, 99, 125, 34, 15, dim);
    g.setColour(running ? mint : dim);
    g.fillEllipse(180, 112, 8, 8);
    label(g, running ? "Playing" : "Stopped", 196, 99, 86, 34, 15, running ? mint : dim);
    g.setColour(rim);
    g.drawVerticalLine(286, 101, 231);
    label(g, "TEMPO / BPM", 298, 99, 120, 34, 14, dim, Justification::centred);

    box(g, {454, 80, 402, 172}, surface, rim);
    label(g, "TEST OSCILLATOR", 476, 101, 156, 34, 15, dim);
    Path wave;
    wave.startNewSubPath(630, 118);
    for (int i = 1; i <= 30; ++i)
        wave.lineTo(630.f + i, 118.f - 7.f * std::sin(i * MathConstants<float>::twoPi / 30));
    g.setColour(mint);
    g.strokePath(wave, PathStrokeType(2));
    label(g, "440 Hz", 669, 101, 70, 34, 16, bright);
    const float db = Decibels::gainToDecibels(meter);
    for (int i = 0; i < 40; ++i) {
        g.setColour(db >= -65 + i * 1.65f ? mint : ink);
        g.fillRoundedRectangle(476 + i * 9.f, 156, 7, 16, 1.5f);
    }
    label(g, "Gain", 476, 189, 50, 42, 16, dim);

    box(g, {24, 268, 832, 160}, surface, rim);
    label(g, "STEP CLOCK", 46, 284, 115, 36, 15, dim);
    label(g, "1/16", 160, 284, 70, 36, 16, bright);
    label(g, String(step + 1).paddedLeft('0', 2), 730, 280, 56, 42, 30, amber, Justification::centredRight);
    label(g, "/ 16", 793, 284, 46, 36, 18, dim);
    for (int i = 0; i < Clock::steps; ++i) {
        const int x = 46 + i * 49 + (i / 4) * 4;
        const bool active = i == step;
        box(g, {float(x), 336, 41, 68}, active && running ? amber : i % 4 == 0 ? Colour{0xff383c43} : Colour{0xff2a2e34},
            active ? amber : Colour{0xff484c52}, 5);
        g.setColour(active ? (running ? ink : amber) : base);
        g.fillRoundedRectangle(float(x + 8), 346, 25, 5, 2);
        label(g, String(i + 1).paddedLeft('0', 2), x, 360, 41, 34, 18,
              active ? (running ? ink : amber) : bright, Justification::centred);
    }
}
}
