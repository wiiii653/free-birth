#include "MixerPanel.h"
#include "project/Project.h"

namespace fb {
using namespace juce;

MixerPanel::MixerPanel(Engine& e, std::function<void(int, bool)> onMuteChanged)
    : engine(e), muteChanged(std::move(onMuteChanged)) {
    setComponentID("Mixer");
    setTitle("Mixer");
    setOpaque(true);
    ui::addButton(style, *this, mixerButton, {}, ui::violet);
    mixerButton.setName("Mixer view");
    mixerButton.setToggleable(true);
    mixerButton.setTitle("Mixer sends view");
    mixerButton.onClick = [this] { sendView = !sendView; applyView(); };
    for (int i = 0; i < 4; ++i) {
        const int y = 390 + i * 79;
        ui::addButton(style, *this, channelMute[size_t(i)], {199, y - 354, 37, 28}, ui::amber);
        ui::addButton(style, *this, solo[size_t(i)], {238, y - 354, 37, 28}, ui::violet);
        channelMute[size_t(i)].setButtonText("M");
        solo[size_t(i)].setButtonText("S");
        channelMute[size_t(i)].setTooltip("Mute " + ui::trackName(i));
        solo[size_t(i)].setTooltip("Solo " + ui::trackName(i) + ". Mute takes priority.");
        channelMute[size_t(i)].setTitle(ui::trackName(i) + " mixer mute");
        solo[size_t(i)].setTitle(ui::trackName(i) + " solo");
        for (auto* button : {&channelMute[size_t(i)], &solo[size_t(i)]}) {
            button->setClickingTogglesState(true);
        }
        channelMute[size_t(i)].onClick = [this, i] {
            const bool muted = channelMute[size_t(i)].getToggleState();
            engine.tracks[size_t(i)].muted.store(muted);
            if (muteChanged) muteChanged(i, muted);
        };
        solo[size_t(i)].onClick = [this, i] {
            engine.tracks[size_t(i)].solo.store(solo[size_t(i)].getToggleState());
        };
        ui::addSlider(style, *this, channelGain[size_t(i)], {12, y - 354 + 32, 144, 30},
                      "Gain", -60, 6, 0, " dB");
        channelGain[size_t(i)].setSkewFactorFromMidPoint(-12);
        channelGain[size_t(i)].setTitle(ui::trackName(i) + " gain");
        ui::addSlider(style, *this, pan[size_t(i)], {159, y - 354 + 32, 119, 30},
                      "Pan", -100, 100, 0, "");
        pan[size_t(i)].setTitle(ui::trackName(i) + " pan");
        pan[size_t(i)].setTooltip("Pan from -100 (left) to +100 (right). Double-click to centre.");
        channelGain[size_t(i)].onValueChange = [this, i] {
            engine.tracks[size_t(i)].gain.store(roundToInt(channelGain[size_t(i)].getValue()));
        };
        pan[size_t(i)].onValueChange = [this, i] {
            engine.tracks[size_t(i)].pan.store(roundToInt(pan[size_t(i)].getValue()));
        };
        const String delayHelp = "Delay send, 0 to 100%, after gain, pan, mute and solo. Follows Time and Feedback automation. WAV and Tail include sends; stems stay dry.";
        ui::addSlider(style, *this, sendDelay[size_t(i)], {12, y - 354 + 32, 144, 30},
                      "Delay send", 0, 100, 0, "%", false, delayHelp);
        sendDelay[size_t(i)].setColour(Slider::thumbColourId, ui::violet);
        sendDelay[size_t(i)].setColour(Slider::trackColourId, ui::violet.darker(0.2f));
        sendDelay[size_t(i)].setTitle(ui::trackName(i) + " delay send");
        sendDelay[size_t(i)].onValueChange = [this, i] {
            engine.tracks[size_t(i)].delaySend.store(roundToInt(sendDelay[size_t(i)].getValue()));
        };
        const String reverbHelp = "Reverb send, 0 to 100%, after gain, pan, mute and solo. Follows Decay automation. WAV and Tail include sends; stems stay dry.";
        ui::addSlider(style, *this, sendReverb[size_t(i)], {159, y - 354 + 32, 119, 30},
                      "Reverb send", 0, 100, 0, "%", false, reverbHelp);
        sendReverb[size_t(i)].setColour(Slider::thumbColourId, ui::violet);
        sendReverb[size_t(i)].setColour(Slider::trackColourId, ui::violet.darker(0.2f));
        sendReverb[size_t(i)].setTitle(ui::trackName(i) + " reverb send");
        sendReverb[size_t(i)].onValueChange = [this, i] {
            engine.tracks[size_t(i)].reverbSend.store(roundToInt(sendReverb[size_t(i)].getValue()));
        };
    }
    applyView();
}

void MixerPanel::resized() {
    const bool compact = getHeight() < 340;
    mixerButton.setBounds(14, compact ? 2 : 3, 80, compact ? 26 : 28);
    for (int i = 0; i < 4; ++i) {
        const int y = (compact ? 34 : 36) + i * (compact ? 62 : 79);
        channelMute[size_t(i)].setBounds(199, y, 37, compact ? 26 : 28);
        solo[size_t(i)].setBounds(238, y, 37, compact ? 26 : 28);
        const int sy = y + (compact ? 28 : 32);
        const int sh = compact ? 28 : 30;
        channelGain[size_t(i)].setBounds(12, sy, 144, sh);
        pan[size_t(i)].setBounds(159, sy, 119, sh);
        sendDelay[size_t(i)].setBounds(12, sy, 144, sh);
        sendReverb[size_t(i)].setBounds(159, sy, 119, sh);
    }
}

void MixerPanel::paint(Graphics& g) {
    const bool compact = getHeight() < 340;
    g.fillAll(ui::base);
    ui::box(g, {0, 0, 288, float(compact ? 284 : 358)}, ui::surface, ui::rim);
    const int headY = compact ? 1 : 6;
    if (sendView) {
        ui::label(g, "Delay", 101, headY, 57, 26, 15, ui::dim);
        ui::label(g, "Reverb", 161, headY, 64, 26, 15, ui::dim);
    } else {
        ui::label(g, "Gain", 101, headY, 57, 26, 15, ui::dim);
        ui::label(g, "Pan", 167, headY, 52, 26, 15, ui::dim);
    }
    ui::label(g, "M / S", 230, headY, 49, 26, 15, ui::dim);
    for (int i = 0; i < 4; ++i) {
        const int y = (compact ? 34 : 36) + i * (compact ? 62 : 79);
        g.setColour(ui::rim);
        g.drawHorizontalLine(y - 4, 16, 273);
        ui::label(g, ui::trackName(i), 16, y, 72, 26, 14, currentTrack == i ? ui::mint : ui::bright);
        const float db = Decibels::gainToDecibels(peaks[size_t(i)]);
        for (int j = 0; j < 18; ++j) {
            g.setColour(db < -54 + j * 3 ? ui::ink : j >= 16 ? ui::amber : ui::mint);
            g.fillRoundedRectangle(88 + 6.f * j, y + 9.f, 4, 9, 1);
        }
    }
}

void MixerPanel::applyView() {
    for (int i = 0; i < 4; ++i) {
        channelGain[size_t(i)].setVisible(!sendView);
        pan[size_t(i)].setVisible(!sendView);
        sendDelay[size_t(i)].setVisible(sendView);
        sendReverb[size_t(i)].setVisible(sendView);
    }
    refreshButton();
    repaint(0, 0, 288, 62);
}

void MixerPanel::refreshButton() {
    bool anySend = false;
    for (int i = 0; i < 4; ++i)
        anySend |= engine.tracks[size_t(i)].delaySend.load() > 0
                || engine.tracks[size_t(i)].reverbSend.load() > 0;
    const bool dot = !sendView && anySend;
    const int state = (sendView ? 2 : 0) + (dot ? 1 : 0);
    if (state == buttonState) return;
    buttonState = state;
    mixerButton.setButtonText(sendView ? "Sends" : "Mixer");
    mixerButton.setToggleState(sendView, dontSendNotification);
    mixerButton.setTooltip(state == 2
        ? "Showing Delay and Reverb sends. Click to show gain and pan. WAV and Tail include sends; stems stay dry."
        : state == 1
            ? "The lilac dot means a send is above zero. Click to show Delay and Reverb sends. WAV and Tail include sends; stems stay dry."
            : "Show Delay and Reverb sends. A lilac dot marks a send above zero. WAV and Tail include sends; stems stay dry.");
    mixerButton.getProperties().set("sendDot", dot);
    mixerButton.repaint();
}

void MixerPanel::sync(const Project& project) {
    for (int i = 0; i < 4; ++i) {
        const auto& t = project.tracks[size_t(i)];
        channelGain[size_t(i)].setValue(t.gain, dontSendNotification);
        pan[size_t(i)].setValue(t.pan, dontSendNotification);
        sendDelay[size_t(i)].setValue(t.delaySend, dontSendNotification);
        sendReverb[size_t(i)].setValue(t.reverbSend, dontSendNotification);
        channelMute[size_t(i)].setToggleState(t.mute, dontSendNotification);
        solo[size_t(i)].setToggleState(t.solo, dontSendNotification);
    }
    peaks = {};
    litBars = {};
    repaint(0, 34, 288, 344);
    refreshButton();
}

void MixerPanel::syncFromEngine() {
    for (int i = 0; i < 4; ++i) {
        const auto& t = engine.tracks[size_t(i)];
        channelGain[size_t(i)].setValue(t.gain.load(), dontSendNotification);
        pan[size_t(i)].setValue(t.pan.load(), dontSendNotification);
        sendDelay[size_t(i)].setValue(t.delaySend.load(), dontSendNotification);
        sendReverb[size_t(i)].setValue(t.reverbSend.load(), dontSendNotification);
        solo[size_t(i)].setToggleState(t.solo.load(), dontSendNotification);
        channelMute[size_t(i)].setToggleState(t.muted.load(), dontSendNotification);
    }
    refreshButton();
}

void MixerPanel::poll() {
    for (int i = 0; i < 4; ++i) {
        auto& t = engine.tracks[size_t(i)];
        channelMute[size_t(i)].setToggleState(t.muted.load(), dontSendNotification);
        peaks[size_t(i)] = jmax(t.peak.exchange(0), peaks[size_t(i)] * 0.83f);
        if (peaks[size_t(i)] < 0.00001f) peaks[size_t(i)] = 0;
        const float db = Decibels::gainToDecibels(peaks[size_t(i)]);
        unsigned mask = 0;
        for (int j = 0; j < 18; ++j)
            if (!(db < -54.f + j * 3.f)) mask |= 1u << unsigned(j);
        const unsigned changed = mask ^ litBars[size_t(i)];
        if (changed != 0) {
            const bool compact = getHeight() < 340;
            const int y = (compact ? 34 : 36) + i * (compact ? 62 : 79) + 9;
            for (int j = 0; j < 18; ++j)
                if ((changed & (1u << unsigned(j))) != 0)
                    repaint(88 + 6 * j, y - 1, 5, 11);
            litBars[size_t(i)] = mask;
        }
    }
    refreshButton();
}
}
