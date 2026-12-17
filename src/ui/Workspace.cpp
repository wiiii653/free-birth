#include "Panel.h"
#include <filesystem>

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, dim{0xffa9b1bd}, bright{0xfff0f3f5},
             violet{0xffb7a4ff}, ink{0xff090c0e}, rim{0xff373b42}, surface{0xff202328};
std::filesystem::path pathOf(const File& file) {
#ifdef _WIN32
    return file.getFullPathName().toWideCharPointer();
#else
    return file.getFullPathName().toStdString();
#endif
}
File fileOf(const std::filesystem::path& path) {
#ifdef _WIN32
    return File(String(path.c_str()));
#else
    return File(String::fromUTF8(path.c_str()));
#endif
}
}

void Panel::setupWorkspace() {
    saved = Project::capture(device.engine);
    addButton(empty, {966, 42, 56, 30}, mint);
    addButton(open, {1023, 42, 62, 30}, mint);
    addButton(save, {1086, 42, 60, 30}, mint);
    addButton(saveAs, {1147, 42, 80, 30}, mint);
    blank = saved;
    for (auto& t : blank.tracks) {
        t.delaySend = 0;
        t.reverbSend = 0;
        for (auto& bank : t.banks) {
            bank.length = 16;
            for (auto& lane : bank.lanes) lane = {};
        }
    }
    empty.onClick = [this] { confirmDiscard([this] { recovered = false; install(blank, {}); }); };
    open.onClick = [this] { confirmDiscard([this] { choose(Action::open); }); };
    save.onClick = [this] {
        if (currentFile == File{}) choose(Action::save);
        else processFile(Action::save, currentFile);
    };
    saveAs.onClick = [this] { choose(Action::save); };
    auto combo = [this](ComboBox& box, Rectangle<int> bounds, String name) {
        addAndMakeVisible(box);
        box.setBounds(bounds);
        box.setName(name);
        box.setTitle(name);
        box.setTooltip(name);
        box.setColour(ComboBox::backgroundColourId, ink);
        box.setColour(ComboBox::outlineColourId, rim);
    };
    combo(rate, {967, 78, 112, 27}, "Export sample rate");
    for (int hz : {44100, 48000, 96000}) rate.addItem(String(hz) + " Hz", hz);
    rate.setSelectedId(48000, dontSendNotification);
    combo(depth, {1083, 78, 145, 27}, "Export resolution");
    depth.addItem("16-bit PCM", 16);
    depth.addItem("24-bit PCM", 24);
    depth.addItem("32-bit float", 32);
    depth.addItem("16-bit dithered", 17);
    depth.setSelectedId(24, dontSendNotification);
    depth.setTooltip("Export resolution. 16-bit dithered adds TPDF dither.");
    combo(bars, {967, 111, 110, 28}, "Duration in 4/4 bars");
    bars.setLookAndFeel(&style);
    for (int n : {1, 2, 4, 8, 16, 32, 64, 128}) bars.addItem(String(n) + (n == 1 ? " bar" : " bars"), n);
    bars.setSelectedId(4, dontSendNotification);
    addButton(tail, {1081, 111, 44, 28}, mint);
    tail.setButtonText("Tail");
    tail.setClickingTogglesState(true);
    tail.setName("Export tail");
    tail.setTitle("Export ringing effect tail");
    tail.setTooltip("Keep delay, reverb, send and release tails, up to 30 seconds.");
    addButton(bounce, {1129, 109, 99, 32}, mint);
    bounce.setColour(TextButton::buttonColourId, Colour{0xff246457});
    bounce.setTooltip("Render from step one with the current mix, including mutes, solos and sends.");
    bounce.onClick = [this] {
        if (worker.joinable() && !complete.load()) {
            cancel.store(true);
            return;
        }
        if (worker.joinable()) pollWorkspace();
        choose(Action::wave);
    };
    combo(patches, {1040, 172, 186, 30}, "Apply a factory sound to this instrument");
    patches.onChange = [this] {
        if (patches.getSelectedId() == 0) return;
        preset(device.engine, track, patches.getSelectedId() - 1);
        selectTrack(track);
    };
    addButton(patternPrev, {966, 209, 18, 33}, violet);
    addButton(patternNext, {1002, 209, 18, 33}, violet);
    patternPrev.setButtonText("<");
    patternNext.setButtonText(">");
    patternPrev.setName("Previous pattern page");
    patternNext.setName("Next pattern page");
    patternPrev.setTitle("Previous pattern page");
    patternNext.setTitle("Next pattern page");
    patternPrev.onClick = [this] { changePatternPage(-1); };
    patternNext.onClick = [this] { changePatternPage(1); };
    addAndMakeVisible(patternPageLabel);
    patternPageLabel.setBounds({984, 209, 18, 33});
    patternPageLabel.setJustificationType(Justification::centred);
    patternPageLabel.setFont(FontOptions(15.f, Font::bold));
    patternPageLabel.setColour(Label::textColourId, bright);
    patternPageLabel.setColour(Label::backgroundColourId, Colours::transparentBlack);
    patternPageLabel.setInterceptsMouseClicks(false, false);
    for (int i = 0; i < 4; ++i) {
        auto& b = bankButtons[i];
        addButton(b, {1021 + i * 52, 209, 50, 33}, mint);
        b.setButtonText(String(Pattern::label(i)));
        b.onClick = [this, i] {
            editor().endDrag();
            playingView->finish();
            device.engine.selectSlot(track, patternPage * Pattern::pageSize + i);
            if (!playingView->isVisible()) selectPage(0);
            selectTrack(track);
        };
        auto& pageButton = pages[i];
        addButton(pageButton, {966 + i * 66, 249, 64, 32}, violet);
        pageButton.setButtonText(String(16 * i + 1) + "-" + String(16 * i + 16));
        const auto stepInfo = "View steps " + String(16 * i + 1) + " to " + String(16 * i + 16)
                            + ". Raise Length to include dimmed steps in playback.";
        pageButton.setName("Steps " + String(16 * i + 1) + " to " + String(16 * i + 16));
        pageButton.setTitle("Steps " + String(16 * i + 1) + " to " + String(16 * i + 16));
        pageButton.setTooltip(stepInfo);
        pageButton.onClick = [this, i] { selectPage(i); };
        const int y = 390 + i * 79;
        addButton(channelMute[i], {1151, y, 37, 28}, amber);
        addButton(solo[i], {1190, y, 37, 28}, violet);
        channelMute[i].setButtonText("M");
        solo[i].setButtonText("S");
        channelMute[i].setTooltip("Mute " + tabs[i].getButtonText());
        solo[i].setTooltip("Solo " + tabs[i].getButtonText() + ". Mute takes priority.");
        for (auto* button : {&channelMute[i], &solo[i]}) {
            button->setTitle(button->getTooltip());
            button->setClickingTogglesState(true);
        }
        channelMute[i].onClick = [this, i] {
            trackMutes[i].setToggleState(channelMute[i].getToggleState(), dontSendNotification);
            device.engine.tracks[i].muted.store(channelMute[i].getToggleState());
        };
        solo[i].onClick = [this, i] { device.engine.tracks[i].solo.store(solo[i].getToggleState()); };
        addSlider(channelGain[i], {964, y + 32, 144, 30}, "Gain", -60, 6, 0, " dB");
        channelGain[i].setSkewFactorFromMidPoint(-12);
        channelGain[i].setTitle(tabs[i].getButtonText() + " gain");
        addSlider(pan[i], {1111, y + 32, 119, 30}, "Pan", -100, 100, 0, "");
        pan[i].setTitle(tabs[i].getButtonText() + " pan");
        pan[i].setTooltip("Pan from -100 (left) to +100 (right). Double-click to centre.");
        channelGain[i].onValueChange = [this, i] {
            device.engine.tracks[i].gain.store(roundToInt(channelGain[i].getValue()));
        };
        pan[i].onValueChange = [this, i] {
            device.engine.tracks[i].pan.store(roundToInt(pan[i].getValue()));
        };
        const String delayHelp = "Delay send, 0 to 100%, after gain, pan, mute and solo. Follows Time and Feedback automation. WAV and Tail include sends; stems stay dry.";
        addSlider(sendDelay[i], {964, y + 32, 144, 30}, "Delay send", 0, 100, 0, "%", false, delayHelp);
        sendDelay[i].setColour(Slider::thumbColourId, violet);
        sendDelay[i].setColour(Slider::trackColourId, violet.darker(0.2f));
        sendDelay[i].setTitle(tabs[i].getButtonText() + " delay send");
        sendDelay[i].onValueChange = [this, i] {
            device.engine.tracks[i].delaySend.store(roundToInt(sendDelay[i].getValue()));
        };
        const String reverbHelp = "Reverb send, 0 to 100%, after gain, pan, mute and solo. Follows Decay automation. WAV and Tail include sends; stems stay dry.";
        addSlider(sendReverb[i], {1111, y + 32, 119, 30}, "Reverb send", 0, 100, 0, "%", false, reverbHelp);
        sendReverb[i].setColour(Slider::thumbColourId, violet);
        sendReverb[i].setColour(Slider::trackColourId, violet.darker(0.2f));
        sendReverb[i].setTitle(tabs[i].getButtonText() + " reverb send");
        sendReverb[i].onValueChange = [this, i] {
            device.engine.tracks[i].reverbSend.store(roundToInt(sendReverb[i].getValue()));
        };
    }
    addButton(mixerButton, {966, 357, 80, 28}, violet);
    mixerButton.setName("Mixer view");
    mixerButton.setClickingTogglesState(false);
    mixerButton.onClick = [this] { sendView = !sendView; applyMixerView(); };
    addButton(copy, {966, 292, 80, 34}, mint);
    addButton(paste, {1048, 292, 80, 34}, mint);
    addButton(twice, {1130, 292, 98, 34}, mint);
    copy.setTooltip("Copy this pattern, including all drum rows and its length.");
    paste.setTooltip("Paste into this slot. Undo edits per row.");
    twice.setTooltip("Repeat the current loop twice in this slot, up to 64 steps.");
    copy.onClick = [this] { copyBank(); };
    paste.onClick = [this] { playingView->finish(); pasteBank(false); };
    twice.onClick = [this] { playingView->finish(); pasteBank(true); };
    applyMixerView();
    syncWorkspace();
}

void Panel::applyMixerView() {
    for (int i = 0; i < 4; ++i) {
        channelGain[i].setVisible(!sendView);
        pan[i].setVisible(!sendView);
        sendDelay[i].setVisible(sendView);
        sendReverb[i].setVisible(sendView);
    }
    refreshMixerButton();
    repaint(952, 354, 288, 60);
}

void Panel::refreshMixerButton() {
    bool anySend = false;
    for (int i = 0; i < 4; ++i)
        anySend |= device.engine.tracks[i].delaySend.load() > 0
                || device.engine.tracks[i].reverbSend.load() > 0;
    const bool dot = !sendView && anySend;
    const int state = (sendView ? 2 : 0) + (dot ? 1 : 0);
    if (state == mixerButtonState) return;
    mixerButtonState = state;
    mixerButton.setButtonText(sendView ? "Sends" : "Mixer");
    mixerButton.setToggleState(sendView, dontSendNotification);
    mixerButton.setTitle(sendView ? "Sends view: show gain and pan" : "Mixer view: show delay and reverb sends");
    mixerButton.setTooltip(state == 2
        ? "Showing Delay and Reverb sends. Click to show gain and pan. WAV and Tail include sends; stems stay dry."
        : state == 1
            ? "The lilac dot means a send is above zero. Click to show Delay and Reverb sends. WAV and Tail include sends; stems stay dry."
            : "Show Delay and Reverb sends. A lilac dot marks a send above zero. WAV and Tail include sends; stems stay dry.");
    mixerButton.getProperties().set("sendDot", dot);
    mixerButton.repaint();
}

void Panel::syncWorkspace() {
    patches.clear(dontSendNotification);
    patches.setTextWhenNothingSelected("Load preset...");
    patches.addItemList(isKit() ? StringArray{"Original", "Tight", "Sub room", "High voltage"}
                                : SoundView::presets(), 1);
    syncPatternPage();
    paste.setEnabled(clipboard.lanes.size() == size_t(isKit() ? device.engine.kits[track - 2].size() : bass().voices()));
    syncPages();
}

void Panel::syncPatternPage() {
    const int selectedSlot = device.engine.tracks[track].selected();
    for (int i = 0; i < Pattern::pageSize; ++i) {
        const int slot = patternPage * Pattern::pageSize + i;
        const auto patternName = String(Pattern::label(slot));
        auto& b = bankButtons[i];
        b.setButtonText(patternName);
        b.setToggleState(slot == selectedSlot, dontSendNotification);
        b.setName("Edit pattern " + patternName);
        b.setTitle("Edit pattern " + patternName);
        b.setTooltip("Edit pattern " + patternName + ". In Pattern mode it plays on the next sixteenth.");
    }
    patternPageLabel.setText(String(patternPage + 1), dontSendNotification);
    const auto pageInfo = "Pattern page " + String(patternPage + 1) + " of " + String(Pattern::pages);
    patternPageLabel.setName(pageInfo);
    patternPageLabel.setTitle(pageInfo + ". Comma and full stop change pages.");
    patternPageLabel.setTooltip(pageInfo + ". Comma and full stop change pages.");
    patternPrev.setTooltip("Previous pattern page (comma). Current: " + pageInfo + ".");
    patternNext.setTooltip("Next pattern page (full stop). Current: " + pageInfo + ".");
    patternPrev.setTitle("Previous pattern page");
    patternNext.setTitle("Next pattern page");
}

void Panel::changePatternPage(int delta) {
    int next = (patternPage + delta) % Pattern::pages;
    if (next < 0) next += Pattern::pages;
    patternPage = next;
    syncPatternPage();
    if (live && live->isVisible()) live->poll();
    repaint();
}

void Panel::syncPages() {
    for (int i = 0; i < 4; ++i)
        pages[i].setToggleState(i == page(), dontSendNotification);
    twice.setEnabled(device.engine.tracks[track].steps() <= 32);
}

void Panel::selectPage(int i) {
    if (roll && roll->isVisible()) { roll->page(i); return; }
    showEffects(false);
    editor().endDrag();
    if (isKit()) grid().setPage(i);
    else selectStep(i * Clock::steps + selected % Clock::steps);
}

void Panel::copyBank() {
    clipboard.length = device.engine.tracks[track].steps();
    const int rows = isKit() ? device.engine.kits[track - 2].size() : bass().voices();
    clipboard.lanes.resize(rows);
    for (int i = 0; i < rows; ++i)
        clipboard.lanes[i] = isKit() ? grid().lane(i).copy() : editor().copyVoice(i);
    paste.setEnabled(true);
}

void Panel::pasteBank(bool duplicate) {
    showEffects(false);
    auto& t = device.engine.tracks[track];
    const int n = t.steps();
    if (n < 1 || (duplicate && n > Pattern::capacity / 2)) return;
    const int rows = isKit() ? device.engine.kits[track - 2].size() : bass().voices();
    if (!duplicate && clipboard.lanes.size() != size_t(rows)) return;
    if (!isKit()) {
        if (rows < 1 || rows > Poly::count) return;
        auto parts = editor().parts();
        for (int r = 0; r < rows; ++r) {
            if (duplicate) {
                for (int j = 0; j < n; ++j) parts[r][j+n] = parts[r][j];
            }
            else parts[r] = clipboard.lanes[r];
        }
        editor().pasteParts(parts);
    } else for (int k = 0; k < rows; ++k) {
        auto& ed = grid().lane(k);
        if (duplicate) {
            auto steps = ed.copy();
            std::copy_n(steps.begin(), n, steps.begin() + n);
            ed.paste(steps);
        } else ed.paste(clipboard.lanes[k]);
    }
    t.setLength(duplicate ? 2 * n : clipboard.length);
    length.setValue(t.steps(), dontSendNotification);
    refreshEditor();
}

void Panel::paintWorkspace(Graphics& g) {
    auto label = [&](const String& s, int x, int y, int w, Colour colour, float size = 15.f, int height = 26) {
        g.setColour(colour);
        g.setFont(FontOptions(size, Font::bold));
        g.drawText(s, x, y, w, height, Justification::centredLeft);
    };
    for (auto rect : {Rectangle<float>{952, 14, 288, 134}, {952, 160, 288, 182}, {952, 354, 288, 358}}) {
        g.setColour(surface);
        g.fillRoundedRectangle(rect, 10);
        g.setColour(rim);
        g.drawRoundedRectangle(rect.reduced(0.5f), 10, 1);
    }
    label((dirty ? "*  " : "") + (currentFile == File{} ? String("Untitled") : currentFile.getFileName()),
          968, 15, 169, dirty ? amber : bright);
    label(message, 1138, 15, 91, mint);
    label(tabs[track].getButtonText(), 968, 174, 72, mint, 14.f);
    const int sounding = device.engine.tracks[track].sounding.load();
    const int selectedSlot = device.engine.tracks[track].selected();
    const bool inSong = device.engine.playing() && device.engine.timeline.position.load() >= 0;
    const String patternStatus = inSong
        ? (sounding == Scene::rest ? String("Live rest") : "Live " + String(Pattern::label(sounding)))
        : "Selected " + String(Pattern::label(selectedSlot));
    label(patternStatus, 968, 327, 200, inSong ? amber : dim, 13.f, 14);
    if (sendView) {
        label("Delay", 1053, 360, 57, dim);
        label("Reverb", 1113, 360, 64, dim);
    } else {
        label("Gain", 1053, 360, 57, dim);
        label("Pan", 1119, 360, 52, dim);
    }
    label("M / S", 1182, 360, 49, dim);
    for (int i = 0; i < 4; ++i) {
        const int y = 390 + i * 79;
        g.setColour(rim);
        g.drawHorizontalLine(y - 4, 968, 1225);
        label(tabs[i].getButtonText(), 968, y, 72, track == i ? mint : bright, 14.f);
        const float db = Decibels::gainToDecibels(peaks[i]);
        for (int j = 0; j < 18; ++j) {
            g.setColour(db < -54 + j * 3 ? ink : j >= 16 ? amber : mint);
            g.fillRoundedRectangle(1040 + 6.f * j, float(y + 9), 4, 9, 1);
        }
    }
}

void Panel::setupRecovery() {
    if (!recoveryLock.enter(0)) {
        showError("Another instance owns crash recovery. Save edits in this window manually.");
        return;
    }
    const auto dir = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("FreeBirth");
    recovery = dir.getChildFile("Recovery.fbproj");
    const auto folder = pathOf(dir);
    if (recoveryCandidates(folder).empty()) return;
    try {
        if (auto loaded = loadRecovery(folder)) {
            recovered = true;
            install(std::move(*loaded), {});
            return;
        }
    } catch (const std::exception&) {}
    recoveryLock.exit();
    recovery = File{};
    showError("Cannot read the recovery files. Automatic recovery is paused to preserve them. Save manually.");
}

void Panel::discardRecovery() {
    recovered = false;
    previousCopy.reset();
    if (recovery == File{}) return;
    clearRecovery(pathOf(recovery.getParentDirectory()));
}

void Panel::checkpoint(const Project& state) {
    if (recovery == File{}) return;
    if (!dirty) {
        if (previousCopy) discardRecovery();
        return;
    }
    if (previousCopy && state == *previousCopy) return;
    try {
        if (recovery.getParentDirectory().createDirectory().failed())
            throw std::runtime_error("Cannot create the recovery directory.");
        state.save(pathOf(recovery));
        previousCopy = state;
        recoveryWarning = false;
    } catch (const std::exception&) {
        if (!recoveryWarning) showError("Automatic recovery copy failed. Save your changes manually.");
        recoveryWarning = true;
    }
}

void Panel::pollWorkspace() {
    for (int i = 0; i < 4; ++i) {
        auto& t = device.engine.tracks[i];
        channelMute[i].setToggleState(t.muted.load(), dontSendNotification);
        const int sounding = t.sounding.load();
        if (i == track) {
            for (int k = 0; k < 4; ++k)
                bankButtons[k].setColour(TextButton::buttonOnColourId,
                    device.engine.playing() && sounding == patternPage * Pattern::pageSize + k ? amber : mint);
        }
        peaks[i] = jmax(t.peak.exchange(0), peaks[i] * 0.83f);
        if (peaks[i] < 0.00001f) peaks[i] = 0;
    }
    refreshMixerButton();
    if (++tick == 10) {
        tick = 0;
        const auto state = Project::capture(device.engine);
        dirty = recovered || saved != state;
        if (++checkpointTick >= 9) {
            checkpointTick = 0;
            checkpoint(state);
        }
        if (dirty && message == "Saved") message.clear();
    }
    if (worker.joinable()) {
        if (complete.load()) {
            worker.join();
            empty.setEnabled(true);
            open.setEnabled(true);
            bounce.setButtonText("Export WAV");
            message = exportError.isEmpty() ? "Exported" : "";
            if (exportError == "Cancelled") message = exportError;
            else if (exportError.isNotEmpty()) showError(exportError);
        } else bounce.setButtonText("Cancel " + String(progress.load()) + "%");
    }
    repaint(952, 14, 288, 700);
}

void Panel::confirmDiscard(std::function<void()> action) {
    if (!playingView->inTake() && !live->inTake() && !recovered && saved == Project::capture(device.engine)) {
        action();
        return;
    }
    AlertWindow::showOkCancelBox(MessageBoxIconType::WarningIcon, "Unsaved changes",
        "Discard changes to this project? Cancel to return and save first.", "Discard", "Cancel", this,
        ModalCallbackFunction::create([safe = SafePointer<Panel>(this), action](int ok) {
            if (safe && ok) {
                safe->playingView->finish();
                safe->live->finish();
                action();
            }
        }));
}

void Panel::requestClose() {
    if (isCurrentlyBlockedByAnotherModalComponent()) {
        inputAttemptWhenModal();
        return;
    }
    sampler->poll();
    if (sampler->busy()) {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon, "Sampler busy",
                                         "Wait for the current file operation before closing.");
        return;
    }
    if (worker.joinable()) {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon, "Export running",
                                         "Wait for the render or cancel it before closing.");
        return;
    }
    confirmDiscard([this] { discardRecovery(); JUCEApplication::quit(); });
}

void Panel::showError(const String& error) {
    AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "FreeBirth", error);
}

void Panel::choose(Action action) {
    playingView->finish();
    live->finish();
    const bool midi = action == Action::readMidi || action == Action::writeMidi;
    const bool reading = action == Action::open || action == Action::readMidi;
    const bool audio = action == Action::wave, stems = action == Action::stems;
    auto file = currentFile == File{} ? File::getSpecialLocation(File::userDocumentsDirectory)
                                          .getChildFile("Untitled.fbproj") : currentFile;
    if (midi) file = file.withFileExtension(".mid");
    if (audio) file = file.withFileExtension(".wav");
    if (stems) file = file.withFileExtension(".stems");
    if (reading) file = file.getParentDirectory();
    chooser = std::make_unique<FileChooser>(midi ? (reading ? "Import MIDI" : "Export MIDI") : reading ? "Open project" : stems ? "Export stems" : audio ? "Export WAV" : "Save project",
                                            file, midi ? "*.mid;*.midi" : stems ? "*.stems" : audio ? "*.wav" : reading ? "*.fbproj;*.fbproj.bak;*.rbnext;*.rbnext.bak" : "*.fbproj", false);
    int browserFlags = FileBrowserComponent::canSelectFiles |
                (reading ? FileBrowserComponent::openMode : FileBrowserComponent::saveMode);
    chooser->launchAsync(browserFlags, [safe = SafePointer<Panel>(this), action, reading, audio, stems, midi](const FileChooser& fc) {
        auto result = fc.getResult();
        if (!safe || result == File{}) return;
        if (!reading) {
            result = result.withFileExtension(midi ? ".mid" : stems ? ".stems" : audio ? ".wav" : ".fbproj");
            if (stems && result.exists()) {
                safe->showError("Choose a new name. The stem folder already exists.");
                return;
            }
            if (result.exists()) {
                AlertWindow::showOkCancelBox(MessageBoxIconType::WarningIcon, "Replace existing file?",
                    result.getFullPathName(), "Replace", "Cancel", safe.getComponent(),
                    ModalCallbackFunction::create([safe, action, result](int ok) {
                        if (safe && ok) safe->processFile(action, result);
                    }));
                return;
            }
        }
        safe->processFile(action, result);
    });
}

void Panel::processFile(Action action, const File& file) {
    playingView->finish();
    live->finish();
    try {
        if (action == Action::readMidi) playingView->importFile(pathOf(file));
        else if (action == Action::writeMidi) playingView->exportFile(pathOf(file));
        else if (action == Action::wave || action == Action::stems) startExport(file, action == Action::stems);
        else if (action == Action::open) {
            auto project = Project::load(pathOf(file));
            recovered = file == recovery || !(file.hasFileExtension("fbproj") || file.hasFileExtension("rbnext"));
            install(std::move(project), recovered ? File{} : file);
        } else {
            auto destination = file;
            if (action == Action::save) destination = fileOf(projectSavePath(pathOf(file)));
            if (file == recovery || destination == recovery)
                throw std::runtime_error("Choose a file outside the recovery location.");
            auto state = Project::capture(device.engine);
            state.save(pathOf(destination));
            saved = std::move(state);
            currentFile = destination;
            discardRecovery();
            dirty = false;
            message = "Saved";
        }
    } catch (const std::exception& e) {
        showError(String::fromUTF8(e.what()));
    }
}

void Panel::install(Project state, File file) {
    showRoll(false);
    showPlaying(false);
    playingView->reset();
    sampler->reset();
    device.replace(state);
    if (!recovered) discardRecovery();
    timelineView->reset();
    performance->reset();
    saved = std::move(state);
    currentFile = file;
    clipboard = {};
    dirty = recovered;
    message = recovered ? "Recovered" : "";
    for (auto& ed : editors) ed.reset();
    for (auto& g : grids) g->reset();
    monitor.setToggleState(false, dontSendNotification);
    mute.setToggleState(saved.mute, dontSendNotification);
    gain.setValue(saved.master, dontSendNotification);
    tempo.setValue(saved.tempo, dontSendNotification);
    for (int i = 0; i < 4; ++i) {
        const auto& t = saved.tracks[i];
        channelGain[i].setValue(t.gain, dontSendNotification);
        pan[i].setValue(t.pan, dontSendNotification);
        sendDelay[i].setValue(t.delaySend, dontSendNotification);
        sendReverb[i].setValue(t.reverbSend, dontSendNotification);
        trackMutes[i].setToggleState(t.mute, dontSendNotification);
        channelMute[i].setToggleState(t.mute, dontSendNotification);
        solo[i].setToggleState(t.solo, dontSendNotification);
    }
    peaks = {};
    meter = 0;
    selections = {};
    selected = 0;
    selectTrack(0);
    refreshMixerButton();
    if (saved.missing()) {
        for (int k = 0; k < 2; ++k)
            for (int row = 0; row < device.engine.kits[k].size(); ++row)
                if (saved.samples[k][row].missing()) {
                    selectTrack(2 + k);
                    grid().selectRow(row);
                    showSampler(true);
                    showError("Missing or damaged samples are silent. Select each marked pad and choose Relink, or restore its built-in sound.");
                    return;
                }
    }
}

void Panel::startExport(File file, bool stems) {
    if (worker.joinable()) return;
    const int selectedDepth = depth.getSelectedId();
    const bool useDither = selectedDepth == 17;
    Wave options{rate.getSelectedId(), useDither ? 16 : selectedDepth, std::max(1, bars.getSelectedId())};
    options.dither = useDither;
    options.tail = tail.getToggleState();
    progress.store(0);
    complete.store(false);
    cancel.store(false);
    exportError.clear();
    message.clear();
    worker = std::thread([this, options, file, stems, state = Project::capture(device.engine)] {
        try {
            ScopedNoDenormals denormals;
            const bool ok = stems ? options.stems(state, pathOf(file), &cancel, &progress)
                                  : options.render(state, pathOf(file), &cancel, &progress);
            if (!ok) exportError = "Cancelled";
        } catch (const std::exception& e) {
            exportError = String::fromUTF8(e.what());
        }
        complete.store(true);
    });
    empty.setEnabled(false);
    open.setEnabled(false);
}
}
