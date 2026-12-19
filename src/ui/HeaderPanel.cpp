#include "HeaderPanel.h"
#include "project/Project.h"

namespace fb {
using namespace juce;

HeaderPanel::HeaderPanel(Engine& e, std::function<void(int)> onSelectTrack,
                         std::function<void()> onLive, std::function<void()> onAudioSetup)
    : engine(e), selectTrack(std::move(onSelectTrack)) {
    setComponentID("Header");
    setTitle("Header");
    ui::addButton(style, *this, live, {795, 14, 65, 38}, ui::amber);
    live.setColour(TextButton::buttonColourId, Colour{0xff815126});
    live.setTooltip("Launch patterns, record a song and edit groove (L)");
    live.onClick = std::move(onLive);
    audio.setButtonText("Audio");
    ui::addButton(style, *this, audio, {862, 14, 78, 38}, ui::mint);
    audio.onClick = std::move(onAudioSetup);
    for (int i = 0; i < 4; ++i) {
        auto& tab = tabs[size_t(i)];
        auto& button = mutes[size_t(i)];
        const int x = 225 + i * 143;
        ui::addButton(style, *this, tab, {x, 14, 99, 38}, ui::mint);
        ui::addButton(style, *this, button, {x + 101, 14, 34, 38}, ui::amber);
        tab.setButtonText(ui::trackName(i));
        button.setButtonText("M");
        button.setTitle("Mute " + tab.getButtonText());
        button.setTooltip(button.getTitle() + " without stopping the track.");
        button.setClickingTogglesState(true);
        tab.onClick = [this, i] { if (selectTrack) selectTrack(i); };
        button.onClick = [this, i] {
            engine.tracks[size_t(i)].muted.store(mutes[size_t(i)].getToggleState());
        };
    }
}

void HeaderPanel::resized() {
    for (int i = 0; i < 4; ++i) {
        const int x = 225 + i * 143;
        tabs[size_t(i)].setBounds(x, 14, 99, 38);
        mutes[size_t(i)].setBounds(x + 101, 14, 34, 38);
    }
    live.setBounds(795, 14, 65, 38);
    audio.setBounds(862, 14, 78, 38);
}

void HeaderPanel::paint(Graphics& g) {
    for (int i = 0; i < 5; ++i) {
        const float h = std::array{12.f, 24.f, 34.f, 20.f, 10.f}[size_t(i)];
        g.setColour(ui::mint);
        g.fillRoundedRectangle(26.f + 7 * i, 39 - h / 2, 4.f, h, 2.f);
    }
    ui::label(g, "FreeBirth", 70, 18, 188, 42, 30, ui::bright);
}

void HeaderPanel::setTrack(int track) {
    for (int j = 0; j < 4; ++j)
        tabs[size_t(j)].setToggleState(track == j, dontSendNotification);
}

void HeaderPanel::setLiveActive(bool active) {
    live.setToggleState(active, dontSendNotification);
    live.setButtonText(active ? "Back" : "Live");
}

void HeaderPanel::setMuted(int track, bool muted) {
    if (track < 0 || track > 3) return;
    mutes[size_t(track)].setToggleState(muted, dontSendNotification);
}

void HeaderPanel::syncMutes(const Project& project) {
    for (int i = 0; i < 4; ++i)
        setMuted(i, project.tracks[size_t(i)].mute);
}

void HeaderPanel::syncMutesFromEngine(const Engine& current) {
    for (int i = 0; i < 4; ++i)
        setMuted(i, current.tracks[size_t(i)].muted.load() != 0);
}

void HeaderPanel::setStatus(const String& status) {
    audio.setTooltip(status + "\nChoose output device, sample rate and buffer size.");
}
}
