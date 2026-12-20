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
    soundButton.setTitle("Sound view");
    soundButton.setToggleable(true);
    soundButton.setTooltip("Voice layers, distortion, chorus and compression (V)");
    soundButton.onClick = [this] { if (actions.onSound) actions.onSound(); };
    ui::addButton(style, *this, showSong, {}, ui::mint);
    showSong.setColour(TextButton::buttonColourId, Colour{0xff246457});
    showSong.setTitle("Song view");
    showSong.setToggleable(true);
    showSong.setTooltip("Song timeline, MIDI input and output, mixer undo and stems (T).");
    showSong.onClick = [this] { if (actions.onSong) actions.onSong(); };
    ui::addButton(style, *this, showRack, {}, ui::violet);
    showRack.setColour(TextButton::buttonColourId, Colour{0xff554b7d});
    showRack.setTitle("FX and Swing view");
    showRack.setToggleable(true);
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
    help.setTitle("Help");
    help.setTooltip("Keyboard shortcuts and audio diagnostics (F1)");
    help.onClick = [this] { if (actions.onHelp) actions.onHelp(); };
    ui::addButton(style, *this, license, {}, ui::mint);
    license.setTooltip("License, copyright and redistribution terms");
    license.onClick = [] { ui::showLicense(); };
}

void FooterPanel::setCompactText(bool compactText) {
    for (auto* b : {&soundButton, &showSong, &showRack, &help, &license}) {
        b->getProperties().set("compactText", compactText);
        b->repaint();
    }
}

void FooterPanel::setToolTextBoxWidth(int width) {
    if (width == compactSliderWidth) return;
    compactSliderWidth = width;
    for (auto& s : tools)
        s.setTextBoxStyle(Slider::TextBoxRight, false, width, 26);
}

void FooterPanel::resized() {
    const int w = getWidth(), h = getHeight();
    narrowLayout = w < 800;
    shortLayout = h < 70;
    if (!narrowLayout) {
        help.setVisible(!shortLayout);
        license.setVisible(!shortLayout);
        setCompactText(false);
        setToolTextBoxWidth(52);
        const int y = shortLayout ? (h - 32) / 2 : 4;
        row1Y = y;
        row2Y = 37;
        for (int i = 0; i < 4; ++i)
            tools[size_t(i)].setBounds(91 + 172 * i, y, 103, 32);
        lockButtons[0].setBounds(366, y, 69, 32);
        lockButtons[1].setBounds(538, y, 69, 32);
        const int by = shortLayout ? y + 1 : 5;
        soundButton.setBounds(712, by, 75, 32);
        showSong.setBounds(789, by, 65, 32);
        showRack.setBounds(856, by, 84, 32);
        if (!shortLayout) {
            help.setBounds(767, 37, 83, 27);
            license.setBounds(852, 37, 85, 27);
        }
        return;
    }
    setCompactText(true);
    setToolTextBoxWidth(44);
    help.setVisible(!shortLayout);
    license.setVisible(!shortLayout);
    row1Y = shortLayout ? 2 : 4;
    row2Y = shortLayout ? 32 : 37;
    const int r1h = shortLayout ? 30 : 32;
    tools[size_t(0)].setBounds(64, row1Y, 94, r1h);
    tools[size_t(1)].setBounds(220, row1Y, 94, r1h);
    tools[size_t(2)].setBounds(390, row1Y, 94, r1h);
    tools[size_t(3)].setBounds(562, row1Y, 92, r1h);
    lockButtons[0].setBounds(316, row1Y, 74, r1h);
    lockButtons[1].setBounds(486, row1Y, 74, r1h);
    if (shortLayout) {
        const int right = w - 10;
        showRack.setBounds(right - 78, row2Y, 78, 20);
        showSong.setBounds(right - 78 - 6 - 56, row2Y, 56, 20);
        soundButton.setBounds(right - 78 - 6 - 56 - 6 - 66, row2Y, 66, 20);
    } else {
        soundButton.setBounds(300, row2Y, 58, 28);
        showSong.setBounds(362, row2Y, 56, 28);
        showRack.setBounds(422, row2Y, 78, 28);
        help.setBounds(504, row2Y, 72, 28);
        license.setBounds(580, row2Y, 76, 28);
    }
}

void FooterPanel::paint(Graphics& g) {
    // Device names and wide system fonts can need more room than one line has.
    auto fitted = [&g](const String& text, int x, int y, int w, int h, float size, Colour colour) {
        g.setColour(colour);
        g.setFont(FontOptions(size, Font::bold));
        ui::drawFittedText(g, text, x, y, w, h, Justification::centredLeft, 1, 0.8f);
    };
    if (!narrowLayout) {
        if (hintText.isNotEmpty()) {
            fitted(hintText, 24, row1Y + 1, 676, 32, 15.f, ui::dim);
        } else {
            const char* names[]{"Chance", "Ratchet"};
            for (int i = 0; i < 2; ++i)
                ui::label(g, names[i], 24 + 172 * i, row1Y, 68, 32, 14, ui::dim);
        }
        if (shortLayout) return;
        fitted(statusText, 24, 34, 320, 34, 14.f, readyState ? ui::dim : ui::amber);
        ui::label(g, "Vibecoded by Ognjen. December 2026.", 345, 34, 265, 34, 14, ui::dim,
                  Justification::centred);
        ui::label(g, NATTERJACK_VERSION "  /  AGPLv3", 611, 34, 143, 34, 14, ui::dim,
                  Justification::centredRight);
        return;
    }
    const int r1h = shortLayout ? 30 : 32;
    if (hintText.isNotEmpty()) {
        fitted(hintText, 12, row1Y, getWidth() - 24, r1h, 13.f, ui::dim);
    } else {
        const char* names[]{"Chance", "Ratchet"};
        const int labelX[] = {12, 162};
        const int labelW[] = {52, 58};
        for (int i = 0; i < 2; ++i)
            ui::label(g, names[i], labelX[i], row1Y, labelW[i], r1h, 14, ui::dim);
    }
    if (!shortLayout) {
        fitted(statusText, 14, row2Y, 280, 28, 13.f, readyState ? ui::dim : ui::amber);
    } else if (!readyState && statusText.isNotEmpty()) {
        fitted(statusText, 14, row2Y, 410, 22, 12.f, ui::amber);
    }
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
    repaint();
}

void FooterPanel::setHint(const String& text) {
    if (text == hintText) return;
    hintText = text;
    repaint();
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
