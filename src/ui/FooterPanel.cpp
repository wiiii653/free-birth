#include "FooterPanel.h"

namespace fb {
using namespace juce;
namespace {
struct LockInfo {
    const char* name;
    const char* title;
    const char* range;
};
const std::array<LockInfo, 5> synthLocks{{
    {"Cut lock", "Cutoff lock, percent", "Cutoff from 40 Hz to 10 kHz. Double-click for Off."},
    {"Res lock", "Resonance lock, percent", "Resonance from 0% to 100%. Double-click for Off."},
    {"Decay lock", "Decay lock, percent", "Decay from 20 ms to 1200 ms. Double-click for Off."},
    {"Env lock", "Env mod lock, percent", "Env mod from 0% to 100%. Double-click for Off."},
    {"Acc lock", "Accent lock, percent", "Accent from 0% to 100%, audible on accented steps. Double-click for Off."}
}};
const std::array<LockInfo, 3> drumLocks{{
    {"Pitch lock", "Pitch lock, percent", "Pitch from -12 to +12 semitones. Double-click for Off."},
    {"Decay lock", "Decay lock, percent", "Decay from 20% to 200%. Double-click for Off."},
    {"Level lock", "Level lock, percent", "Level from 0% to 100%. Double-click for Off."}
}};
int* lockField(Step& step, int index) {
    int* fields[]{&step.lockA, &step.lockB, &step.lockC, &step.lockD, &step.lockE};
    return fields[size_t(std::clamp(index, 0, 4))];
}
int lockValue(const Step& step, int index) {
    switch (index) {
        case 0: return step.lockA;
        case 1: return step.lockB;
        case 2: return step.lockC;
        case 3: return step.lockD;
        default: return step.lockE;
    }
}
const LockInfo& lockInfo(bool kit, int index) {
    return kit ? drumLocks[size_t(std::clamp(index, 0, 2))]
               : synthLocks[size_t(std::clamp(index, 0, 4))];
}
}

FooterPanel::FooterPanel(Actions a) : actions(std::move(a)) {
    setComponentID("Footer");
    setTitle("Footer");
    ui::addButton(style, *this, soundButton, {}, ui::mint);
    soundButton.setColour(TextButton::buttonColourId, Colour{0xff246457});
    soundButton.setTooltip("Voice layers, distortion, chorus and compression (V)");
    soundButton.onClick = [this] { if (actions.onSound) actions.onSound(); };
    ui::addButton(style, *this, showSong, {}, ui::mint);
    showSong.setColour(TextButton::buttonColourId, Colour{0xff246457});
    showSong.setTooltip("Song timeline, MIDI input and output, mixer undo and stems (T).");
    showSong.onClick = [this] { if (actions.onSong) actions.onSong(); };
    ui::addButton(style, *this, showRack, {}, ui::violet);
    showRack.setColour(TextButton::buttonColourId, Colour{0xff554b7d});
    showRack.setTooltip("Open the master effects, automation, swing and probability seed (F).");
    showRack.onClick = [this] { if (actions.onEffects) actions.onEffects(); };
    for (int k = 0; k < 2; ++k) {
        auto& button = lockButtons[size_t(k)];
        ui::addButton(style, *this, button, {}, ui::violet);
        button.setColour(TextButton::buttonColourId, Colour{0xff2a2e36});
        button.setName("Lock selector");
        button.onClick = [this, k] { showLockMenu(k); };
    }
    for (int i = 0; i < 4; ++i) {
        auto& control = tools[size_t(i)];
        const char* names[]{"Probability", "Hits per step", "First lock", "Second lock"};
        ui::addSlider(style, *this, control, {}, names[i],
                      i == 0 ? 0 : i == 1 ? 1 : -1, i == 1 ? 4 : 100,
                      i == 0 ? 100 : i == 1 ? 1 : -1, "");
        control.setColour(Slider::thumbColourId, i < 2 ? ui::mint : ui::violet);
        control.textFromValueFunction = [i](double x) {
            if (x < 0) return String("Off");
            return String(roundToInt(x)) + (i == 1 ? "x" : "%");
        };
        control.valueFromTextFunction = [i](const String& s) {
            return i > 1 && s.trim().equalsIgnoreCase("off") ? -1.0 : s.getDoubleValue();
        };
        control.updateText();
        control.onDragStart = [this] { if (actions.beginDrag) actions.beginDrag(); };
        control.onDragEnd = [this] { if (actions.endDrag) actions.endDrag(); };
        control.onValueChange = [this, i] {
            if (!actions.getStep || !actions.editStep) return;
            auto step = actions.getStep();
            if (i < 2) {
                int* fields[]{&step.probability, &step.ratchets};
                *fields[i] = roundToInt(tools[size_t(i)].getValue());
            } else {
                const auto& choices = actions.isKit && actions.isKit() ? drumLockChoice : synthLockChoice;
                *lockField(step, choices[size_t(i - 2)]) = roundToInt(tools[size_t(i)].getValue());
            }
            actions.editStep(step);
            repaint();
        };
    }
    ui::addButton(style, *this, help, {}, ui::mint);
    help.setTooltip("Keyboard shortcuts and audio diagnostics (F1)");
    help.onClick = [this] { if (actions.onHelp) actions.onHelp(); };
    ui::addButton(style, *this, license, {}, ui::mint);
    license.onClick = [] {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon, "FreeBirth " FREEBIRTH_VERSION,
            "Copyright (c) 2026 Ognjen. Original FreeBirth source is MIT licensed.\n\n"
            "This application includes JUCE and is distributed under GNU AGPL version 3, "
            "without warranty. You may redistribute and modify it under those terms. "
            "See AGPL-3.0.txt, NOTICE.md and the source directory in the download.\n\n"
            "https://github.com/wiiii653/free-birth");
    };
}

void FooterPanel::resized() {
    for (int i = 0; i < 4; ++i)
        tools[size_t(i)].setBounds(91 + 172 * i, 4, 103, 32);
    lockButtons[0].setBounds(366, 4, 69, 32);
    lockButtons[1].setBounds(538, 4, 69, 32);
    soundButton.setBounds(712, 5, 75, 32);
    showSong.setBounds(789, 5, 65, 32);
    showRack.setBounds(856, 5, 84, 32);
    help.setBounds(767, 37, 83, 27);
    license.setBounds(852, 37, 85, 27);
}

void FooterPanel::paint(Graphics& g) {
    if (hintText.isNotEmpty()) {
        ui::label(g, hintText, 24, 5, 676, 32, 15, ui::dim);
    } else {
        const char* names[]{"Chance", "Ratchet"};
        for (int i = 0; i < 2; ++i)
            ui::label(g, names[i], 24 + 172 * i, 4, 68, 32, 14, ui::dim);
    }
    ui::label(g, statusText, 24, 34, 320, 34, 14, readyState ? ui::dim : ui::amber);
    ui::label(g, "Vibecoded by Ognjen. December 2026.", 345, 34, 265, 34, 14, ui::dim,
              Justification::centred);
    ui::label(g, FREEBIRTH_VERSION "  /  AGPLv3", 611, 34, 143, 34, 14, ui::dim,
              Justification::centredRight);
}

void FooterPanel::syncTools() {
    if (!actions.getStep) return;
    const bool kit = actions.isKit && actions.isKit();
    const auto step = actions.getStep();
    tools[0].setValue(step.probability, dontSendNotification);
    tools[1].setValue(step.ratchets, dontSendNotification);
    const auto& choices = kit ? drumLockChoice : synthLockChoice;
    bool hidden = false;
    const int count = kit ? 3 : 5;
    for (int i = 0; i < count; ++i)
        if (i != choices[0] && i != choices[1] && lockValue(step, i) >= 0) hidden = true;
    for (int k = 0; k < 2; ++k) {
        const int choice = choices[size_t(k)];
        const auto& info = lockInfo(kit, choice);
        auto& slider = tools[size_t(2 + k)];
        slider.setValue(lockValue(step, choice), dontSendNotification);
        slider.setTitle(info.title);
        slider.setTooltip(info.range);
        auto& button = lockButtons[size_t(k)];
        button.setButtonText(info.name);
        button.setTitle(String(k == 0 ? "First lock: " : "Second lock: ") + info.name);
        button.setTooltip(String(k == 0 ? "First lock: " : "Second lock: ") + info.name
                          + ". Click to choose another lock. " + info.range
                          + (hidden ? " The dot means this step has a lock that neither slider shows." : ""));
        button.getProperties().set("hiddenLock", hidden);
        button.repaint();
    }
}

void FooterPanel::showLockMenu(int selector) {
    if (selector < 0 || selector > 1 || !actions.getStep) return;
    const bool kit = actions.isKit && actions.isKit();
    const auto step = actions.getStep();
    const auto& choices = kit ? drumLockChoice : synthLockChoice;
    const int count = kit ? 3 : 5;
    PopupMenu menu;
    for (int i = 0; i < count; ++i) {
        const auto& info = lockInfo(kit, i);
        const int value = lockValue(step, i);
        menu.addItem(i + 1, String(info.name) + ": "
                     + (value < 0 ? String("Off") : String(value) + "%"),
                     true, choices[size_t(selector)] == i);
    }
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&lockButtons[size_t(selector)]),
                       [safe = SafePointer<FooterPanel>(this), selector](int result) {
                           if (!safe || result <= 0) return;
                           safe->selectLock(selector, result - 1);
                       });
}

void FooterPanel::selectLock(int selector, int choice) {
    if (selector < 0 || selector > 1) return;
    const bool kit = actions.isKit && actions.isKit();
    auto& choices = kit ? drumLockChoice : synthLockChoice;
    const int count = kit ? 3 : 5;
    if (choice < 0 || choice >= count || choices[size_t(selector)] == choice) return;
    const int other = 1 - selector;
    if (choices[size_t(other)] == choice) choices[size_t(other)] = choices[size_t(selector)];
    choices[size_t(selector)] = choice;
    syncTools();
    repaint();
}

void FooterPanel::setStatus(const String& text, bool ready) {
    if (text == statusText && ready == readyState) return;
    statusText = text;
    readyState = ready;
    repaint(20, 33, 500, 35);
}

void FooterPanel::setHint(const String& text) {
    if (text == hintText) return;
    hintText = text;
    repaint(20, 0, 700, 38);
}

void FooterPanel::setToolsVisible(bool visible) {
    for (auto& s : tools) s.setVisible(visible);
    for (auto& b : lockButtons) b.setVisible(visible);
}

void FooterPanel::setSoundActive(bool active) {
    soundButton.setButtonText(active ? "Back" : "Sound");
    soundButton.setToggleState(active, dontSendNotification);
}

void FooterPanel::setEffectsActive(bool active) {
    showRack.setButtonText(active ? "Back" : "FX + Swing");
    showRack.setToggleState(active, dontSendNotification);
}

void FooterPanel::setSongOpen(bool open) {
    showSong.setButtonText(open ? "Back" : "Song");
}

void FooterPanel::setSongEnabled(bool enabled) {
    showSong.setToggleState(enabled, dontSendNotification);
}
}
