#include "Panel.h"
#include <array>
#include <cmath>

namespace fb {
using namespace juce;
using namespace ui;
Panel::Panel(Device& d, juce::File recoveryFolder) : device(d),
    editors{PatternEditor(d.engine.bass[0]), PatternEditor(d.engine.bass[1])} {
    recoveryRoot = std::move(recoveryFolder);
    setTitle("Natterjack groovebox");
    setSize(1260, 726);
    setOpaque(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    addChildComponent(sideBackdrop);
    sideBackdrop.setOpaque(true);
    sideBackdrop.setAccessible(false);
    sideBackdrop.setInterceptsMouseClicks(false, false);
    header = std::make_unique<HeaderPanel>(device.engine, [this](int i) { selectTrack(i); },
        [this] { showLive(!live->isVisible()); }, [this] { showSettings(); },
        [this] { toggleSidePanel(); }, [this] { showGuide(); }, [] { ui::showLicense(); });
    addAndMakeVisible(*header);
    header->setBounds(0, 0, 952, 66);
    transport = std::make_unique<TransportPanel>(device.engine,
        [this] { if (device.ready() && !device.engine.midiIn.external()) device.engine.play(); },
        [this] { sampler->cancelPreview(); device.engine.stop(); live->finish(); },
        [this] { showPlaying(!playingView->isVisible()); },
        [this](bool on) { voiceUi->setMonitor(on); });
    addAndMakeVisible(*transport);
    transport->setBounds(18, 64, 924, 86);
    ProjectPanel::Actions projectActions;
    projectActions.onNew = [this] { confirmDiscard([this] { recovered = false; install(blank, {}); }); };
    projectActions.onOpen = [this] { confirmDiscard([this] { chooseFile(Action::open); }); };
    projectActions.onSave = [this] {
        if (currentFile == File{}) chooseFile(Action::save);
        else processFile(Action::save, currentFile);
    };
    projectActions.onSaveAs = [this] { chooseFile(Action::save); };
    projectActions.onExport = [this] {
        if (exporter && exporter->running() && !exporter->complete()) {
            exporter->cancel();
            return;
        }
        if (exporter && exporter->running()) pollWorkspace();
        chooseFile(Action::wave);
    };
    projectUi = std::make_unique<ProjectPanel>(std::move(projectActions));
    addAndMakeVisible(*projectUi);
    projectUi->setBounds(952, 14, 288, 134);
    PatternBankPanel::Actions bankActions;
    bankActions.onBank = [this](int i) {
        editor().endDrag();
        playingView->finish();
        device.engine.selectSlot(track, patternPage * Pattern::pageSize + i);
        if (!playingView->isVisible()) selectPage(0);
        selectTrack(track);
    };
    bankActions.onPage = [this](int i) { selectPage(i); };
    bankActions.onTurnPage = [this](int delta) { changePatternPage(delta); };
    bankActions.onCopy = [this] { copyBank(); };
    bankActions.onPaste = [this] { playingView->finish(); pasteBank(false); };
    bankActions.onDouble = [this] { playingView->finish(); pasteBank(true); };
    bankActions.onPreset = [this] { selectTrack(track); };
    patternBankUi = std::make_unique<PatternBankPanel>(device.engine, std::move(bankActions));
    addAndMakeVisible(*patternBankUi);
    patternBankUi->setBounds(952, 160, 288, 182);
    mixerUi = std::make_unique<MixerPanel>(device.engine,
        [this](int i, bool muted) { header->setMuted(i, muted); });
    addAndMakeVisible(*mixerUi);
    mixerUi->setBounds(952, 354, 288, 358);
    FooterPanel::Actions footerActions;
    footerActions.isKit = [this] { return isKit(); };
    footerActions.getStep = [this] { return isKit() ? grid().selectedHit() : bass().pattern.get(selected); };
    footerActions.editStep = [this](Step step) {
        editor().edit(isKit() ? grid().selectedStep() : selected, step);
        updateHistory();
        repaint();
    };
    footerActions.beginDrag = [this] { editor().beginDrag(); };
    footerActions.endDrag = [this] { editor().endDrag(); };
    footerActions.onSound = [this] { showSound(!sound->isVisible()); };
    footerActions.onSong = [this] { showTimeline(!timelineView->isVisible()); };
    footerActions.onEffects = [this] { showEffects(!performance->isVisible()); };
    footerActions.onHelp = [this] { showGuide(); };
    footerUi = std::make_unique<FooterPanel>(std::move(footerActions));
    addAndMakeVisible(*footerUi);
    footerUi->setBounds(0, 648, 952, 78);
    voiceUi = std::make_unique<SynthVoicePanel>(device.engine,
        [this] { showRoll(true); }, [this] { togglePoly(); });
    addAndMakeVisible(*voiceUi);
    voiceUi->setBounds(18, 158, 924, 186);
    patternUi = std::make_unique<SynthPatternPanel>(device.engine,
        [this]() -> PatternEditor& { return editor(); },
        [this](int i) { selectStep(i); }, [this] { updateHistory(); });
    addAndMakeVisible(*patternUi);
    patternUi->setBounds(18, 352, 924, 298);
    drumUi = std::make_unique<DrumPanel>(device.engine, [this] {
        updateHistory();
        syncPages();
        syncStepTools();
        // The drum cursor moves without changing the focused component.
        if (sideBackdrop.isVisible()) {
            auto* focused = Component::getCurrentlyFocusedComponent();
            if (grid().isParentOf(focused)
                && sideBackdrop.getBounds().intersects(getLocalArea(focused, focused->getLocalBounds())))
                header->focusSidePanel();
        }
    });
    addAndMakeVisible(*drumUi);
    drumUi->setBounds(18, 158, 924, 492);
    TrackControls::Actions trackActions;
    trackActions.activeEditor = [this]() -> PatternEditor& { return editor(); };
    trackActions.onLengthChanged = [this] { refreshEditor(); };
    trackActions.onEditorChanged = [this] { refreshEditor(); };
    trackActions.onHistory = [this](bool redo) { patternHistory(redo); };
    trackActions.onSample = [this] { showSampler(true); };
    trackActions.onChip = [this] { showChip(!chip->isVisible()); };
    trackControlsUi = std::make_unique<TrackControls>(device.engine, std::move(trackActions));
    addAndMakeVisible(*trackControlsUi);
    trackControlsUi->setBounds(20, 160, 920, 235);
    setupPattern();
    setupTracks();
    setupWorkspace();
    setupStepTools();
    applyLayout(ui::layoutWindow(1260, 726, false));
    setupRecovery();
    timerCallback();
    Desktop::getInstance().addFocusChangeListener(this);
    startTimerHz(30);
}

void Panel::SideBackdrop::paint(Graphics& g) {
    g.fillAll(base);
}

void Panel::raiseSidePanel() {
    if (!projectUi || !patternBankUi || !mixerUi) return;
    if (!layout.narrow || !sidePanelOpen) return;
    sideBackdrop.toFront(false);
    projectUi->toFront(false);
    patternBankUi->toFront(false);
    mixerUi->toFront(false);
}

void Panel::syncSidePanelHeader() {
    if (!header || !projectUi) return;
    header->setSidePanelState(sidePanelOpen && layout.narrow,
                              projectUi->dirty(), projectUi->exporting(),
                              projectUi->exportProgress());
}

void Panel::applyLayout(const ui::Layout& next) {
    layout = next;
    const bool sidebarVisible = layout.sidebarDocked || sidePanelOpen;
    if (layout.narrow && !sidePanelOpen) {
        auto* focused = Component::getCurrentlyFocusedComponent();
        const bool inSidebar = focused != nullptr
            && ((projectUi && projectUi->isParentOf(focused))
                || (patternBankUi && patternBankUi->isParentOf(focused))
                || (mixerUi && mixerUi->isParentOf(focused)));
        if (inSidebar) {
            sidePanelOpen = true;
            applyLayout(ui::layoutWindow(layout.windowWidth, layout.windowHeight, true));
            return;
        }
    }
    setSize(layout.designWidth, layout.designHeight);
    auto place = [](Component& c, const ui::Rect& r) { c.setBounds(r.x, r.y, r.w, r.h); };
    place(*header, layout.header);
    header->setMode(layout.narrow || layout.shortMode, layout.narrow, layout.shortMode);
    place(*transport, layout.transport);
    place(*footerUi, layout.footer);
    place(*voiceUi, layout.synthVoice);
    place(*patternUi, layout.synthPattern);
    place(*drumUi, layout.drumPanel);
    place(*trackControlsUi, layout.trackControls);
    trackControlsUi->setPatternTop(layout.synthPattern.y - layout.trackControls.y);
    place(sideBackdrop, layout.sidePanel);
    sideBackdrop.setVisible(layout.narrow && sidePanelOpen);
    place(*projectUi, layout.project);
    place(*patternBankUi, layout.patternBank);
    place(*mixerUi, layout.mixer);
    projectUi->setVisible(sidebarVisible);
    patternBankUi->setVisible(sidebarVisible);
    mixerUi->setVisible(sidebarVisible);
    if (roll) place(*roll, layout.roll);
    if (sampler) place(*sampler, layout.sampler);
    if (playingView) place(*playingView, layout.playing);
    if (sound) place(*sound, layout.sound);
    if (chip) {
        place(*chip, layout.chip);
        if (chip->isVisible()) placeChipButton();
    }
    if (live) place(*live, layout.live);
    if (timelineView) place(*timelineView, layout.timeline);
    if (performance) place(*performance, layout.performance);
    if (layout.narrow && sidePanelOpen) raiseSidePanel();
    syncSidePanelHeader();
}

void Panel::placeChipButton() {
    trackControlsUi->floatChipAbove(*this, 612, layout.chip.y + 8);
}

void Panel::toggleSidePanel() {
    if (!layout.narrow) return;
    auto* focused = Component::getCurrentlyFocusedComponent();
    const bool focusInside = focused != nullptr
        && ((projectUi && projectUi->isParentOf(focused))
            || (patternBankUi && patternBankUi->isParentOf(focused))
            || (mixerUi && mixerUi->isParentOf(focused)));
    const bool closing = sidePanelOpen;
    if (closing && focusInside) header->focusSidePanel();
    sidePanelOpen = !sidePanelOpen;
    f6OpenedPanel = false;
    applyLayout(ui::layoutWindow(layout.windowWidth, layout.windowHeight, sidePanelOpen));
    if (!closing) {
        const auto stops = focusStops();
        if (focused && isParentOf(focused)
            && std::none_of(stops.begin(), stops.end(), [focused](const auto* stop) {
                return stop == focused || stop->isParentOf(focused);
            }))
            header->focusSidePanel();
    }
    announce(closing ? "Side panel closed" : "Side panel opened");
}

void Panel::setupTracks() {
    selectTrack(0);
}

void Panel::togglePoly() {
    if (isKit() || playingView->inTake()) return;
    device.engine.player.cancel();
    bass().toggle();
    syncPoly();
    syncWorkspace();
    if (roll->isVisible()) roll->sync();
    if (playingView->isVisible()) playingView->sync();
    refreshEditor();
}

void Panel::syncPoly() {
    voiceUi->syncPoly();
}

void Panel::selectTrack(int i, bool stay) {
    const bool rolling = roll && roll->isVisible() && i < 2;
    const bool sampling = sampler && sampler->isVisible() && i >= 2;
    const bool editingSound = sound && sound->isVisible() && i < 2;
    const bool editingChip = chip && chip->isVisible();
    const bool playing = playingView && playingView->isVisible();
    if (playing) playingView->finish();
    if (!stay && !rolling && !sampling && !editingSound && !editingChip && !playing) showEffects(false);
    editor().endDrag();
    if (!isKit())
        selections[track] = selected;
    track = i;
    patternPage = device.engine.tracks[track].selected() / Pattern::pageSize;
    header->setTrack(track);
    mixerUi->setTrack(track);
    drumUi->setTrack(track);
    voiceUi->setTrack(track, isKit());
    patternUi->setTrack(track, isKit());
    syncPoly();
    trackControlsUi->setTrack(track, isKit());
    if (!isKit()) {
        selected = selections[track];
        syncVoice();
    }
    syncWorkspace();
    refreshEditor();
    if (rolling) roll->sync();
    if (sampling) sampler->sync(grid().selectedRow());
    if (editingSound) sound->sync();
    if (editingChip) chip->sync();
    if (playing) playingView->sync();
    if (live && live->isVisible()) live->poll();
}

void Panel::refreshEditor() {
    if (isKit())
        grid().refresh();
    else
        selectStep(selected);
    repaint();
}

void Panel::syncVoice() {
    if (isKit()) return;
    voiceUi->sync();
}

void Panel::updateHistory() {
    trackControlsUi->updateHistory();
}

void Panel::setupPattern() {
    selectStep(0);
}

void Panel::selectStep(int i) {
    updateHistory();
    selected = i;
    syncPages();
    syncStepTools();
    patternUi->setSelected(selected);
}

void Panel::editStep(Step step) {
    editor().edit(selected, step);
    selectStep(selected);
}

Panel::~Panel() {
    Desktop::getInstance().removeFocusChangeListener(this);
    stopTimer();
    roll.reset();
    sampler.reset();
    playingView.reset();
    sound.reset();
    live.reset();
    timelineView.reset();
    chooser.reset();
    if (dialog != nullptr)
        delete dialog.getComponent();
    exporter.reset();
    recoveryStore.reset();
    if (trackControlsUi) trackControlsUi->dockChip();
    for (Component* c : getChildren())
        c->setLookAndFeel(nullptr);
}

void Panel::togglePlayback() {
    sampler->cancelPreview();
    if (device.engine.playing() || device.engine.midiIn.external()) {
        device.engine.stop();
        live->finish();
    }
    else if (device.ready())
        device.engine.play();
}

void Panel::patternHistory(bool redo) {
    auto& active = editor();
    if (redo ? !active.canRedo() : !active.canUndo()) return;
    if (redo) active.redo();
    else active.undo();
    announce(String(redo ? "Redid " : "Undid ") + ui::trackName(track)
             + (isKit() ? String(" ") + grid().rowName() : String{}) + " pattern edit");
}

bool Panel::keyPressed(const KeyPress& key) {
    if (key.isKeyCode(KeyPress::tabKey) && !hasKeyboardFocus(true)) {
        const auto stops = focusStops();
        if (stops.empty()) return false;
        ui::focus(*(key.getModifiers().isShiftDown() ? stops.back() : stops.front()));
        return true;
    }
    if (key.isKeyCode(KeyPress::F1Key)) {
        // Finish dispatch before closing the slider's modal text editor.
        MessageManager::callAsync([safe = SafePointer<Panel>(this)] {
            if (!safe) return;
            auto* focus = Component::getCurrentlyFocusedComponent();
            if (focus && safe->isParentOf(focus))
                if (auto* slider = focus->findParentComponentOfClass<Slider>())
                    slider->hideTextBox(false);
            if (safe) safe->showGuide();
        });
        return true;
    }
    if (dynamic_cast<TextEditor*>(Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;
    if (key == KeyPress::escapeKey && layout.narrow && sidePanelOpen) {
        toggleSidePanel();
        return true;
    }
    if (key.isKeyCode(KeyPress::F6Key)) { jump(key.getModifiers().isShiftDown()); return true; }
    if (auto* slider = dynamic_cast<Slider*>(Component::getCurrentlyFocusedComponent())) {
        if (key == KeyPress::returnKey && slider->isTextBoxEditable()) {
            slider->showTextBox();
            return true;
        }
        if (key == KeyPress::backspaceKey && slider->isDoubleClickReturnEnabled()) {
            slider->setValue(slider->getDoubleClickReturnValue(), sendNotificationSync);
            return true;
        }
    }
    const auto letter = CharacterFunctions::toUpperCase(juce_wchar(key.getKeyCode()));
    if (ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        return false;
    if (roll->isVisible() && roll->shortcut(key)) return true;
    if (key.getModifiers().isCommandDown() && letter == 'Z') {
        if (sampler->isVisible() && !key.getModifiers().isAltDown()) {
            sampler->history(key.getModifiers().isShiftDown());
            return true;
        }
        if (playingView->inTake()) playingView->finish();
        if (playingView->isVisible() && !key.getModifiers().isAltDown()) {
            playingView->history(key.getModifiers().isShiftDown());
            return true;
        }
        if (sound->isVisible() || chip->isVisible() || timelineView->isVisible()
            || key.getModifiers().isAltDown()) {
            live->finish();
            timelineView->history(key.getModifiers().isShiftDown());
            if (chip && chip->isVisible()) chip->sync();
            return true;
        }
        if (performance->isVisible()) {
            performance->history(key.getModifiers().isShiftDown());
            return true;
        }
        patternHistory(key.getModifiers().isShiftDown());
        refreshEditor();
        if (live->isVisible()) live->sync();
        return true;
    }
    if (key.getModifiers().isCommandDown()) {
        if (letter == 'M' && key.getModifiers().isShiftDown()) {
            showTimeline(true);
            if (auto* port = timelineView->findChildWithID("MidiOutputPort")) ui::focus(*port);
        }
        else if (letter == 'O') projectUi->triggerOpen();
        else if (letter == 'S') (key.getModifiers().isShiftDown() ? projectUi->triggerSaveAs() : projectUi->triggerSave());
        else if (letter == 'N') projectUi->triggerNew();
        else if (letter == 'E') projectUi->triggerExport();
        else return false;
        return true;
    }
    if (key.getModifiers().isAnyModifierKeyDown())
        return false;
    if (letter == 'I') {
        if (layout.narrow) {
            toggleSidePanel();
            return true;
        }
        return false;
    }
    if (playingView->isVisible() && playingView->shortcut(int(letter))) return true;
    if (key == KeyPress::spaceKey) {
        if (!spaceHeld) togglePlayback();
        spaceHeld = KeyPress::isKeyCurrentlyDown(KeyPress::spaceKey);
    }
    else if (letter == 'P' || (key == KeyPress::escapeKey && roll->isVisible()))
        showRoll(!roll->isVisible());
    else if ((letter == 'B' && !live->isVisible() && !playingView->isVisible())
             || (key == KeyPress::escapeKey && sampler->isVisible())) showSampler(!sampler->isVisible());
    else if (letter == 'R' || (key == KeyPress::escapeKey && playingView->isVisible()))
        showPlaying(!playingView->isVisible());
    else if (letter == 'V' || (key == KeyPress::escapeKey && sound->isVisible()))
        showSound(!sound->isVisible());
    // In Live, A to D launch patterns.
    else if ((letter == 'C' && !live->isVisible()) || (key == KeyPress::escapeKey && chip->isVisible()))
        showChip(!chip->isVisible());
    else if (letter == 'L' || (key == KeyPress::escapeKey && live->isVisible()))
        showLive(!live->isVisible());
    else if (letter == 'T' || (key == KeyPress::escapeKey && timelineView->isVisible()))
        showTimeline(!timelineView->isVisible());
    else if (letter == 'F' || (key == KeyPress::escapeKey && performance->isVisible()))
        showEffects(!performance->isVisible());
    else if (letter == 'M')
        transport->triggerMute();
    else if (live->isVisible()) return live->shortcut(key);
    else if (timelineView->isVisible() && (key == KeyPress::pageUpKey || key == KeyPress::pageDownKey)) {
        timelineView->changeRange(key == KeyPress::pageUpKey ? -1 : 1);
        return true;
    }
    else if (key.isKeyCode(',') || key.isKeyCode('.')) {
        if (roll->isVisible() || sampler->isVisible() || playingView->isVisible()
            || sound->isVisible() || chip->isVisible() || performance->isVisible()
            || timelineView->isVisible()) return false;
        changePatternPage(key.isKeyCode(',') ? -1 : 1);
        return true;
    }
    else if (letter >= '1' && letter <= '4') {
        const int previous = track;
        selectTrack(int(letter - '1'));
        if (track != previous) announce(ui::trackName(track));
    }
    else if (roll->isVisible() || sampler->isVisible() || playingView->isVisible()
             || sound->isVisible() || chip->isVisible() || performance->isVisible()
             || timelineView->isVisible()) return false;
    else if (isKit()) {
        if (letter == 'A' || letter == 'G') grid().toggle(letter == 'A');
        else if (key == KeyPress::upKey || key == KeyPress::downKey) {
            grid().moveRow(key == KeyPress::upKey ? -1 : 1);
            grid().focusHit();
        }
        else if (key.isKeyCode('[') || key.isKeyCode(']')) { grid().moveStep(key.isKeyCode('[') ? -1 : 1); grid().focusHit(); }
        else return false;
    } else if (letter == 'Z' || letter == 'X') {
        auto step = bass().pattern.get(selected);
        step.note = jlimit(Pattern::minNote, Pattern::maxNote, step.note + (letter == 'X' ? 1 : -1));
        editStep(step);
        announce("Step " + String(selected + 1) + " " + ui::noteName(step.note));
    } else if (letter == 'A' || letter == 'S' || letter == 'G') {
        auto step = bass().pattern.get(selected);
        if (letter == 'A') step.accent = !step.accent;
        if (letter == 'S') step.slide = !step.slide;
        if (letter == 'G') step.enabled = !step.enabled;
        editStep(step);
        const bool on = letter == 'A' ? step.accent : letter == 'S' ? step.slide : step.enabled;
        announce("Step " + String(selected + 1) + (letter == 'A' ? " accent" : letter == 'S' ? " slide" : "")
                 + (on ? " on" : " off"));
    } else if (key.isKeyCode('[') || key.isKeyCode(']'))
        selectStep((selected + (key.isKeyCode('[') ? Pattern::capacity - 1 : 1)) % Pattern::capacity);
    else
        return false;
    return true;
}

bool Panel::keyStateChanged(bool down) {
    if (!down && !KeyPress::isKeyCurrentlyDown(KeyPress::spaceKey)) spaceHeld = false;
    if (!down && playingView && playingView->isVisible()) playingView->checkKeys();
    return false;
}

void Panel::launchDialog(DialogWindow::LaunchOptions& options) {
    const auto opener = SafePointer<Component>(Component::getCurrentlyFocusedComponent());
    dialog = options.launchAsync();
    if (dialog == nullptr) return;
    dialog->setTitle(options.dialogTitle);
    ModalComponentManager::getInstance()->attachCallback(dialog.getComponent(),
        ModalCallbackFunction::create([safe = SafePointer<Panel>(this), opener](int) {
            MessageManager::callAsync([safe, opener] {
                if (safe && Component::getCurrentlyModalComponent() == nullptr)
                    safe->restoreFocus(opener.getComponent());
            });
        }));
}

namespace {
class AudioSetup final : public AudioDeviceSelectorComponent {
public:
    explicit AudioSetup(AudioDeviceManager& manager)
        : AudioDeviceSelectorComponent(manager, 0, 0, 1, 2, false, false, false, false) {
        setTitle("Audio setup");
        nameControls(*this);
    }
    void resized() override {
        AudioDeviceSelectorComponent::resized();
        nameControls(*this);
    }
private:
    static void nameControls(Component& owner) {
        for (auto* child : owner.getChildren()) {
            if (auto* label = dynamic_cast<Label*>(child))
                if (auto* target = label->getAttachedComponent())
                    target->setTitle(label->getText().trimCharactersAtEnd(":"));
            nameControls(*child);
        }
    }
};
}

void Panel::showSettings() {
    if (dialog != nullptr) {
        dialog->setVisible(true);
        dialog->toFront(true);
        return;
    }
    DialogWindow::LaunchOptions options;
    auto* selector = new AudioSetup(device.manager);
    selector->setSize(510, 340);
    options.content.setOwned(selector);
    options.dialogTitle = "Audio setup";
    options.dialogBackgroundColour = surface;
    options.componentToCentreAround = this;
    options.resizable = false;
    launchDialog(options);
}

void Panel::announce(const String& text) {
    if (announcementListener) announcementListener(text);
    AccessibilityHandler::postAnnouncement(text, AccessibilityHandler::AnnouncementPriority::medium);
}

void Panel::timerCallback() { pollUi(); }

void Panel::pollUi() {
    SafePointer<Component> before(Component::getCurrentlyFocusedComponent());
    const bool hadFocus = before && isParentOf(before);
    playingView->poll();
    live->poll();
    timelineView->poll();
    sampler->poll();
    if (roll->isVisible()) roll->poll();
    if (sound->isVisible()) sound->poll();
    if (chip && chip->isVisible()) chip->poll();
    pollWorkspace();
    if (performance->isVisible()) performance->poll();
    const bool ready = device.ready();
    transport->poll(ready);
    const auto previousStatus = status;
    if (device.updateStatus(status)) {
        if (!ready && status != previousStatus && getPeer() != nullptr) announce(status);
        header->setStatus(status, ready);
        footerUi->setStatus(status, ready);
    }
    drumUi->poll();
    patternUi->poll();
    if (hadFocus && Component::getCurrentlyFocusedComponent() == nullptr) {
        restoreFocus(before);
    }
}

void Panel::paint(Graphics& g) {
    g.fillAll(base);
}
}
