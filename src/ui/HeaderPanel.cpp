#include "HeaderPanel.h"
#include "project/Project.h"

namespace fb {
using namespace juce;

HeaderPanel::HeaderPanel(Engine& e, std::function<void(int)> onSelectTrack,
                         std::function<void()> onLive, std::function<void()> onAudioSetup,
                         std::function<void()> onSidePanel, std::function<void()> onHelp,
                         std::function<void()> onLicense)
    : engine(e), selectTrack(std::move(onSelectTrack)) {
    setComponentID("Header");
    setTitle("Header");
    ui::addButton(style, *this, live, {795, 14, 65, 38}, ui::amber);
    live.setColour(TextButton::buttonColourId, Colour{0xff815126});
    live.setTitle("Live");
    live.setToggleable(true);
    live.setTooltip("Launch patterns, record a song and edit groove (L)");
    live.onClick = std::move(onLive);
    audio.setButtonText("Audio");
    audio.setTitle("Audio setup");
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
        tab.setTitle(tab.getButtonText());
        tab.setChoice();
        button.setTitle(tab.getButtonText() + " header mute");
        button.setTooltip(button.getTitle() + " without stopping the track.");
        button.setClickingTogglesState(true);
        tab.onClick = [this, i] { if (selectTrack) selectTrack(i); };
        button.onClick = [this, i] {
            engine.tracks[size_t(i)].muted.store(mutes[size_t(i)].getToggleState());
        };
    }
    ui::addButton(style, *this, sidePanel, {10, 14, 66, 38}, ui::mint);
    sidePanel.setName("Side panel");
    sidePanel.setToggleable(true);
    sidePanel.setTitle("Side panel");
    sidePanel.setTooltip("Open the project, pattern bank and mixer side panel (I)");
    sidePanel.onClick = std::move(onSidePanel);
    ui::addButton(style, *this, help, {784, 14, 66, 38}, ui::mint);
    help.setTitle("Help");
    help.setTooltip("Keyboard shortcuts and audio diagnostics (F1)");
    help.onClick = std::move(onHelp);
    ui::addButton(style, *this, license, {858, 14, 78, 38}, ui::mint);
    license.setTitle("License and copyright");
    license.setTooltip(license.getTitle());
    license.onClick = [cb = std::move(onLicense)] {
        if (cb) cb();
        else ui::showLicense();
    };
    sidePanel.setVisible(false);
    help.setVisible(false);
    license.setVisible(false);
}

void HeaderPanel::applyButtonMode() {
    auto setCompact = [this](TextButton& b) {
        b.getProperties().set("compactText", compactMode);
        b.repaint();
    };
    for (int i = 0; i < 4; ++i) {
        setCompact(tabs[size_t(i)]);
        setCompact(mutes[size_t(i)]);
    }
    setCompact(live);
    setCompact(audio);
    setCompact(sidePanel);
    setCompact(help);
    setCompact(license);
    applyAudioState();
}

void HeaderPanel::applyAudioState() {
    const bool alert = shortMode && !audioReady;
    audio.setButtonText(alert ? "Audio !" : "Audio");
    audio.setColour(TextButton::buttonColourId, alert ? ui::amber : ui::keyFill);
    audio.setColour(TextButton::buttonOnColourId, alert ? ui::amber : ui::mint);
    audio.setToggleState(alert, dontSendNotification);
    audio.repaint();
    if (compactMode && shortMode) repaint();
}

void HeaderPanel::setMode(bool compact, bool narrow, bool shortLayout) {
    if (compact == compactMode && narrow == narrowMode && shortLayout == shortMode) return;
    compactMode = compact;
    narrowMode = narrow;
    shortMode = shortLayout;
    sidePanel.setVisible(narrow);
    help.setVisible(shortLayout);
    license.setVisible(shortLayout);
    applyButtonMode();
    resized();
    repaint();
}

void HeaderPanel::setSidePanelState(bool open, bool dirty, bool exporting, int progress) {
    const bool showDot = dirty && !open;
    const int shownProgress = exporting && !open && progress >= 0 ? std::clamp(progress, 0, 100) : -1;
    const std::array state{int(open), int(showDot), shownProgress};
    if (state == sideState) return;
    sideState = state;
    const auto progressText = shownProgress < 0 ? String() : String(shownProgress) + "%";
    sidePanel.setToggleState(open, dontSendNotification);
    sidePanel.getProperties().set("unsavedDot", showDot);
    sidePanel.getProperties().set("exportProgress", progressText);
    sidePanel.setTooltip(open ? "Close the side panel (I or Esc)"
                              : dirty ? "Open the project, pattern bank and mixer side panel (I). Unsaved changes."
                              : "Open the project, pattern bank and mixer side panel (I)");
    sidePanel.setButtonText(open ? "Close" : "Panels");
    sidePanel.repaint();
}

void HeaderPanel::resized() {
    if (!compactMode) {
        for (int i = 0; i < 4; ++i) {
            const int x = 225 + i * 143;
            tabs[size_t(i)].setBounds(x, 14, 99, 38);
            mutes[size_t(i)].setBounds(x + 101, 14, 34, 38);
        }
        live.setBounds(795, 14, 65, 38);
        audio.setBounds(862, 14, 78, 38);
        return;
    }
    const int w = getWidth();
    if (w <= 700) {
        compactBarX = 70;
        compactLogoTextX = -1;
        compactLogoTextW = 0;
        int x = 4;
        if (narrowMode) {
            sidePanel.setBounds(x, 14, 60, 38);
            x += 66;
        }
        const int tabsStart = x + 30;
        for (int i = 0; i < 4; ++i) {
            const int bx = tabsStart + i * 82;
            tabs[size_t(i)].setBounds(bx, 14, 58, 38);
            mutes[size_t(i)].setBounds(bx + 60, 14, 22, 38);
        }
        const int right = tabsStart + 4 * 82;
        int bx = right + 4;
        live.setBounds(bx, 14, 46, 38);
        bx += 50;
        audio.setBounds(bx, 14, 52, 38);
        bx += 56;
        if (shortMode) {
            help.setBounds(bx, 14, 50, 38);
            bx += 54;
            license.setBounds(bx, 14, 58, 38);
        }
        return;
    }
    if (narrowMode) {
        sidePanel.setBounds(10, 14, 66, 38);
        compactBarX = 88;
        compactLogoTextX = 126;
        compactLogoTextW = 92;
    } else {
        compactBarX = 20;
        compactLogoTextX = 50;
        compactLogoTextW = 92;
    }
    const int tabsStart = narrowMode ? 230 : 150;
    for (int i = 0; i < 4; ++i) {
        const int bx = tabsStart + i * 100;
        tabs[size_t(i)].setBounds(bx, 14, 72, 38);
        mutes[size_t(i)].setBounds(bx + 74, 14, 26, 38);
    }
    const int tabsEnd = tabsStart + 4 * 100;
    if (shortMode) {
        const int start = tabsEnd + 10;
        live.setBounds(start, 14, 60, 38);
        audio.setBounds(start + 68, 14, 66, 38);
        help.setBounds(start + 142, 14, 66, 38);
        license.setBounds(start + 216, 14, 78, 38);
    } else if (narrowMode) {
        audio.setBounds(w - 16 - 66, 14, 66, 38);
        live.setBounds(w - 16 - 66 - 8 - 60, 14, 60, 38);
    } else {
        live.setBounds(tabsEnd + 10, 14, 60, 38);
        audio.setBounds(tabsEnd + 78, 14, 66, 38);
    }
}

void HeaderPanel::paint(Graphics& g) {
    if (!compactMode) {
        for (int i = 0; i < 5; ++i) {
            const float h = std::array{12.f, 24.f, 34.f, 20.f, 10.f}[size_t(i)];
            g.setColour(ui::mint);
            g.fillRoundedRectangle(26.f + 7 * i, 39 - h / 2, 4.f, h, 2.f);
        }
        ui::label(g, "Natterjack", 70, 18, 152, 42, 28, ui::bright);
        return;
    }
    for (int i = 0; i < 5; ++i) {
        const float h = std::array{12.f, 24.f, 34.f, 20.f, 10.f}[size_t(i)];
        g.setColour(ui::mint);
        g.fillRoundedRectangle(float(compactBarX) + 6.f * i, 39 - h / 2, 3.f, h, 1.5f);
    }
    if (compactLogoTextX >= 0) {
        if (shortMode && !audioReady)
            ui::label(g, "Audio error", compactLogoTextX, 18, compactLogoTextW, 38, 13, ui::amber);
        else
            ui::label(g, "Natterjack", compactLogoTextX, 18, compactLogoTextW, 38, 18, ui::bright);
    }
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

void HeaderPanel::setStatus(const String& status, bool ready) {
    statusText = status;
    audioReady = ready;
    audio.setTooltip(status + "\nChoose output device, sample rate and buffer size.");
    applyAudioState();
}
}
