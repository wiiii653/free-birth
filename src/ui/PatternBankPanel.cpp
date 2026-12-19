#include "PatternBankPanel.h"
#include "project/Project.h"

namespace fb {
using namespace juce;

PatternBankPanel::PatternBankPanel(Engine& e, Actions a) : engine(e), actions(std::move(a)) {
    setComponentID("PatternBank");
    setTitle("Pattern bank");
    setOpaque(true);
    auto configure = [this](ComboBox& box, const String& name) {
        addAndMakeVisible(box);
        box.setName(name);
        box.setTitle(name);
        box.setTooltip(name);
        box.setColour(ComboBox::backgroundColourId, ui::ink);
        box.setColour(ComboBox::outlineColourId, ui::rim);
    };
    configure(patches, "Apply a factory sound to this instrument");
    patches.onChange = [this] {
        if (patches.getSelectedId() == 0) return;
        preset(engine, currentTrack, patches.getSelectedId() - 1);
        if (actions.onPreset) actions.onPreset();
    };
    ui::addButton(style, *this, prev, {}, ui::violet);
    ui::addButton(style, *this, next, {}, ui::violet);
    prev.setButtonText("<");
    next.setButtonText(">");
    prev.setName("Previous pattern page");
    next.setName("Next pattern page");
    prev.setTitle("Previous pattern page");
    next.setTitle("Next pattern page");
    prev.onClick = [this] { if (actions.onTurnPage) actions.onTurnPage(-1); };
    next.onClick = [this] { if (actions.onTurnPage) actions.onTurnPage(1); };
    addAndMakeVisible(pageLabel);
    pageLabel.setJustificationType(Justification::centred);
    pageLabel.setFont(FontOptions(15.f, Font::bold));
    pageLabel.setColour(Label::textColourId, ui::bright);
    pageLabel.setColour(Label::backgroundColourId, Colours::transparentBlack);
    pageLabel.setInterceptsMouseClicks(false, false);
    for (int i = 0; i < 4; ++i) {
        auto& b = bankButtons[size_t(i)];
        ui::addButton(style, *this, b, {}, ui::mint);
        b.setButtonText(String(Pattern::label(i)));
        b.onClick = [this, i] { if (actions.onBank) actions.onBank(i); };
        auto& pb = pages[size_t(i)];
        ui::addButton(style, *this, pb, {}, ui::violet);
        pb.setButtonText(String(16 * i + 1) + "-" + String(16 * i + 16));
        const auto stepInfo = "View steps " + String(16 * i + 1) + " to " + String(16 * i + 16)
                            + ". Raise Length to include dimmed steps in playback.";
        pb.setName("Steps " + String(16 * i + 1) + " to " + String(16 * i + 16));
        pb.setTitle("Steps " + String(16 * i + 1) + " to " + String(16 * i + 16));
        pb.setTooltip(stepInfo);
        pb.onClick = [this, i] { if (actions.onPage) actions.onPage(i); };
    }
    ui::addButton(style, *this, copy, {}, ui::mint);
    ui::addButton(style, *this, paste, {}, ui::mint);
    ui::addButton(style, *this, twice, {}, ui::mint);
    copy.setTooltip("Copy this pattern, including all drum rows and its length.");
    paste.setTooltip("Paste into this slot. Undo edits per row.");
    twice.setTooltip("Repeat the current loop twice in this slot, up to 64 steps.");
    copy.onClick = [this] { if (actions.onCopy) actions.onCopy(); };
    paste.onClick = [this] { if (actions.onPaste) actions.onPaste(); };
    twice.onClick = [this] { if (actions.onDouble) actions.onDouble(); };
}

void PatternBankPanel::resized() {
    patches.setBounds(88, 12, 186, 30);
    prev.setBounds(14, 49, 18, 33);
    pageLabel.setBounds(32, 49, 18, 33);
    next.setBounds(50, 49, 18, 33);
    for (int i = 0; i < 4; ++i) {
        bankButtons[size_t(i)].setBounds(69 + i * 52, 49, 50, 33);
        pages[size_t(i)].setBounds(14 + i * 66, 89, 64, 32);
    }
    copy.setBounds(14, 132, 80, 34);
    paste.setBounds(96, 132, 80, 34);
    twice.setBounds(178, 132, 98, 34);
}

void PatternBankPanel::paint(Graphics& g) {
    g.fillAll(ui::base);
    ui::box(g, {0, 0, 288, 182}, ui::surface, ui::rim);
    ui::label(g, ui::trackName(currentTrack), 16, 14, 72, 26, 14, ui::mint);
    const auto& current = engine.tracks[size_t(currentTrack)];
    const int sounding = current.sounding.load();
    const int selectedSlot = current.selected();
    const bool inSong = engine.playing() && engine.timeline.position.load() >= 0;
    const String status = inSong
        ? (sounding == Scene::rest ? String("Live rest") : "Live " + String(Pattern::label(sounding)))
        : "Selected " + String(Pattern::label(selectedSlot));
    ui::label(g, status, 16, 167, 200, 14, 13, inSong ? ui::amber : ui::dim);
}

void PatternBankPanel::syncWorkspace(bool kit, const StringArray& synthPresets, bool pasteEnabled,
                                     int page) {
    patternPage = page;
    patches.clear(dontSendNotification);
    patches.setTextWhenNothingSelected("Load preset...");
    patches.addItemList(kit ? StringArray{"Original", "Tight", "Sub room", "High voltage"}
                            : synthPresets, 1);
    setPatternPage(patternPage, engine.tracks[size_t(currentTrack)].selected());
    setPasteEnabled(pasteEnabled);
    syncPages(page, engine.tracks[size_t(currentTrack)].steps());
}

void PatternBankPanel::setPatternPage(int page, int selectedSlot) {
    patternPage = page;
    for (int i = 0; i < Pattern::pageSize; ++i) {
        const int slot = patternPage * Pattern::pageSize + i;
        const auto patternName = String(Pattern::label(slot));
        auto& b = bankButtons[size_t(i)];
        b.setButtonText(patternName);
        b.setToggleState(slot == selectedSlot, dontSendNotification);
        b.setName("Edit pattern " + patternName);
        b.setTitle("Edit pattern " + patternName);
        b.setTooltip("Edit pattern " + patternName + ". In Pattern mode it plays on the next sixteenth.");
    }
    pageLabel.setText(String(patternPage + 1), dontSendNotification);
    const auto pageInfo = "Pattern page " + String(patternPage + 1) + " of " + String(Pattern::pages);
    pageLabel.setName(pageInfo);
    pageLabel.setTitle(pageInfo + ". Comma and full stop change pages.");
    pageLabel.setTooltip(pageInfo + ". Comma and full stop change pages.");
    prev.setTooltip("Previous pattern page (comma). Current: " + pageInfo + ".");
    next.setTooltip("Next pattern page (full stop). Current: " + pageInfo + ".");
    prev.setTitle("Previous pattern page");
    next.setTitle("Next pattern page");
}

void PatternBankPanel::syncPages(int page, int steps) {
    patternPage = page;
    for (int i = 0; i < 4; ++i)
        pages[size_t(i)].setToggleState(i == page, dontSendNotification);
    twice.setEnabled(steps <= 32);
}

void PatternBankPanel::poll() {
    auto& t = engine.tracks[size_t(currentTrack)];
    const bool playing = engine.playing();
    const int sounding = t.sounding.load();
    const int selectedSlot = t.selected();
    bool changed = playing != lastPlaying || sounding != lastSounding || selectedSlot != lastSelected
                   || patternPage != lastPage || currentTrack != lastTrack;
    for (int k = 0; k < 4; ++k) {
        bankButtons[size_t(k)].setColour(TextButton::buttonOnColourId,
            playing && sounding == patternPage * Pattern::pageSize + k ? ui::amber : ui::mint);
    }
    lastPlaying = playing;
    lastSounding = sounding;
    lastSelected = selectedSlot;
    lastPage = patternPage;
    lastTrack = currentTrack;
    if (changed) repaint(0, 0, 288, 182);
}
}
