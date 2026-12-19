#include "Panel.h"
#include "sequencer/BankEdit.h"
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
    blank = saved;
    blank.chips = {chip::Settings{}, chip::Settings{}};
    for (auto& t : blank.tracks) {
        t.delaySend = 0;
        t.reverbSend = 0;
        t.crunch = fx::Crunch::Settings{};
        for (auto& bank : t.banks) {
            bank.length = 16;
            for (auto& lane : bank.lanes) lane = {};
        }
    }
    syncWorkspace();
}

void Panel::syncWorkspace() {
    const bool pasteOk = clipboard.lanes.size()
        == size_t(isKit() ? device.engine.kits[track - 2].size() : bass().voices());
    patternBankUi->setTrack(track);
    patternBankUi->syncWorkspace(isKit(), SoundView::presets(), pasteOk, patternPage);
}

void Panel::syncPatternPage() {
    patternBankUi->setPatternPage(patternPage, device.engine.tracks[track].selected());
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
    patternBankUi->syncPages(page(), device.engine.tracks[track].steps());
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
    patternBankUi->setPasteEnabled(true);
}

void Panel::pasteBank(bool duplicate) {
    showEffects(false);
    auto& t = device.engine.tracks[track];
    const auto editorAt = [this](int row) -> PatternEditor& {
        return isKit() ? grid().lane(row) : editor();
    };
    if (!fb::pasteBank(device.engine, track, clipboard, duplicate, editorAt)) return;
    length.setValue(t.steps(), dontSendNotification);
    refreshEditor();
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
    mixerUi->poll();
    patternBankUi->poll();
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
            projectUi->setExporting(false, 0);
            message = exportError.isEmpty() ? "Exported" : "";
            if (exportError == "Cancelled") message = exportError;
            else if (exportError.isNotEmpty()) showError(exportError);
        } else projectUi->setExporting(true, progress.load());
    }
    syncProjectPanel();
}

void Panel::syncControlsFromEngine() {
    header->syncMutesFromEngine(device.engine);
    mixerUi->syncFromEngine();
    transport->syncFromEngine();
    if (performance) performance->syncKnobs();
}

void Panel::syncProjectPanel() {
    projectUi->setProject(currentFile == File{} ? String()
        : currentFile.getFileName(), dirty, message);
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
            syncProjectPanel();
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
    syncProjectPanel();
    for (auto& ed : editors) ed.reset();
    for (auto& g : grids) g->reset();
    transport->sync(saved);
    mixerUi->sync(saved);
    header->syncMutes(saved);
    transport->resetMeter();
    selections = {};
    selected = 0;
    selectTrack(0);
    mixerUi->refreshButton();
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
    const auto options = projectUi->exportOptions();
    progress.store(0);
    complete.store(false);
    cancel.store(false);
    exportError.clear();
    message.clear();
    syncProjectPanel();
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
    projectUi->setExporting(true, 0);
}
}
