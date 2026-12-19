#include "Panel.h"

namespace fb {
using namespace juce;
namespace {
const Colour base{0xff121417}, surface{0xff202328}, mint{0xff63ebc1}, amber{0xffffb24f},
             bright{0xfff0f3f5}, dim{0xffbec6d1}, rim{0xff525c6c};

class Guide final : public Component, private Timer {
public:
    explicit Guide(Device& d) : device(d) {
        setTitle("FreeBirth keyboard and audio guide");
        setSize(670, 516);
        label(title, "Keyboard shortcuts", 24, 16, 390, 34, 23, bright);
        label(version, "FreeBirth " FREEBIRTH_VERSION, 420, 18, 225, 30, 16, mint);
        const char* keys[]{"F6 / Shift + F6", "Tab / Shift + Tab", "Enter", "Arrows / Backspace",
                           "1 through 4", "[  ]    /    G", "A / S       Z / X", "L/T/F/V/R/B/P/C", "Space / M",
                           "I  (narrow window)", "Ctrl + Z", "Ctrl + Alt + Z", "Ctrl + N / O / S / E",
                           "Ctrl + plus / minus / 0", "C  (Chip view)"};
        const char* actions[]{"Jump between sections, forward or back", "Move through individual controls",
                              "Press a button or type a slider value", "Adjust a slider or reset it to default",
                              "Select a track. Up and Down change drum rows", "Select a step or toggle its note or hit",
                              "Accent / synth slide, lower or raise synth note", "Live, Song, FX, Sound, Keys, Sampler, Piano roll, Chip",
                              "Play or stop  /  mute or unmute", "Open or close the project, pattern and mixer side panel",
                              "Undo in this view. Add Shift to redo",
                              "Undo song, sound and mix edits from any view", "New, open, save or export a WAV",
                              "Enlarge, shrink or restore the window. Compact sizes reflow the panels.",
                              "Crunch each track plus Acid A/B chip voice. Esc or C returns"};
        for (int i = 0; i < 15; ++i) {
            String key = keys[i];
#if JUCE_MAC
            key = key.replace("Ctrl", "Cmd").replace("Alt", "Option");
#endif
            const int y = 60 + i * 21;
            label(shortcuts[i], key, 25, y, 195, 22, 15, mint);
            label(details[i], actions[i], 220, y, 427, 22, 15, bright);
        }
        label(audio, "AUDIO OUTPUT", 26, 388, 215, 25, 14, amber);
        label(route, "", 26, 415, 619, 25, 16, bright);
        label(load, "", 26, 449, 446, 30, 15, dim);
        addAndMakeVisible(copy);
        copy.setBounds(479, 450, 162, 34);
        copy.setTooltip("Copy app version, audio device, rate, buffer size, CPU load and xrun count.");
        copy.setColour(TextButton::buttonColourId, Colour{0xff246457});
        copy.onClick = [this] {
            SystemClipboard::copyTextToClipboard(version.getText() + "\n" + route.getText() + "\n" + load.getText());
            copy.setButtonText("Copied");
            copied = 4;
        };
        timerCallback();
        startTimerHz(2);
    }

    void paint(Graphics& g) override {
        g.fillAll(base);
        g.setColour(surface);
        g.fillRoundedRectangle(12, 380, 646, 121, 9);
        g.setColour(rim);
        g.drawHorizontalLine(54, 25, 645);
    }

private:
    void label(Label& l, const String& text, int x, int y, int w, int h, float height, Colour c) {
        addAndMakeVisible(l);
        l.setBounds(x, y, w, h);
        l.setColour(Label::textColourId, c);
        l.setFont(FontOptions(height, Font::bold));
        l.setText(text, dontSendNotification);
    }
    void timerCallback() override {
        auto& m = device.manager;
        if (auto* out = m.getCurrentAudioDevice(); out && device.ready()) {
            const auto info = m.getCurrentAudioDeviceType() + "   /   " + out->getName()
                            + "   /   " + String(roundToInt(out->getCurrentSampleRate())) + " Hz   /   "
                            + String(out->getCurrentBufferSizeSamples()) + " frames";
            route.setText(info, dontSendNotification);
            route.setTooltip(info);
            load.setText("Audio CPU   " + String(100.0 * m.getCpuUsage(), 1) + "%      /      Reported xruns   "
                         + String(m.getXRunCount()), dontSendNotification);
            load.setTooltip("JUCE callback load and reported overruns or underruns. Device reporting varies.");
        } else {
            route.setText("No active output. Choose a device in Audio setup.", dontSendNotification);
            route.setTooltip({});
            load.setText("Audio statistics unavailable", dontSendNotification);
        }
        if (copied > 0 && --copied == 0) copy.setButtonText("Copy diagnostics");
    }
    Device& device;
    Label title, version, audio, route, load;
    std::array<Label, 15> shortcuts, details;
    TextButton copy{"Copy diagnostics"};
    int copied = 0;
};
}

void Panel::showGuide() {
    if (dialog != nullptr) {
        dialog->setVisible(true);
        dialog->toFront(true);
        return;
    }
    DialogWindow::LaunchOptions options;
    options.content.setOwned(new Guide(device));
    options.dialogTitle = "FreeBirth help";
    options.dialogBackgroundColour = base;
    options.componentToCentreAround = this;
    options.resizable = false;
    dialog = options.launchAsync();
}

void Panel::globalFocusChanged(Component*) {
    repaint();
}

void Panel::paintOverChildren(Graphics& g) {
    auto* focused = Component::getCurrentlyFocusedComponent();
    if (!focused || !isParentOf(focused)) return;
    if (auto* slider = focused->findParentComponentOfClass<Slider>()) focused = slider;
    const auto area = getLocalArea(focused, focused->getLocalBounds()).toFloat().reduced(1.f);
    g.setColour(Colours::black);
    g.drawRoundedRectangle(area, 5, 5);
    g.setColour(Colours::white);
    g.drawRoundedRectangle(area, 5, 2);
}

void Panel::jump(bool backwards) {
    const int count = 6;
    if (group < 0 && backwards) group = 0;
    group = (group + count + (backwards ? -1 : 1)) % count;
    const bool inPanel = layout.narrow && (group == 3 || group == 4 || group == 5);
    if (inPanel && !sidePanelOpen) {
        sidePanelOpen = true;
        f6OpenedPanel = true;
        applyLayout(ui::layoutWindow(layout.windowWidth, layout.windowHeight, true));
    } else if (!inPanel && sidePanelOpen && f6OpenedPanel) {
        sidePanelOpen = false;
        f6OpenedPanel = false;
        applyLayout(ui::layoutWindow(layout.windowWidth, layout.windowHeight, false));
    } else if (!inPanel) {
        f6OpenedPanel = false;
    }
    switch (group) {
        case 0:
            transportPanel().focusFirst();
            break;
        case 1:
            if (roll->isVisible()) roll->focusEditor();
            else if (sampler->isVisible()) sampler->focusEditor();
            else if (playingView->isVisible()) playingView->focusEditor();
            else if (live->isVisible()) live->focusEditor();
            else if (sound->isVisible()) sound->focusEditor();
            else if (chip->isVisible()) chip->focusEditor();
            else if (timelineView->isVisible()) timelineView->focusEditor();
            else if (performance->isVisible()) performance->focusEditor();
            else if (isKit()) grid().focusHit();
            else synthPattern().focusStep(selected % Clock::steps);
            break;
        case 2: footerPanel().focusSong(); break;
        case 3: projectPanel().focusSave(); break;
        case 4: patternBank().focusSlot(device.engine.tracks[track].selected()); break;
        case 5: mixerPanel().focusGain(track); break;
    }
}
}
