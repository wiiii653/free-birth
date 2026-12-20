#include "project/Settings.h"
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
    patternBankUi->syncWorkspace(isKit(), SoundView::presets(), pasteOk, patternPage, page());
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
    trackControlsUi->setLengthValue(t.steps());
    refreshEditor();
}

void Panel::setupRecovery() {
    const bool custom = recoveryRoot != File{};
    const auto dir = custom
        ? recoveryRoot
        : File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile(settingsFolder);
    const auto folder = pathOf(dir);
    const auto lockName = custom ? "Natterjack-Recovery-" + std::to_string(std::hash<std::string>{}(folder.string()))
                                 : std::string("Natterjack-Recovery-1");
    recoveryStore = std::make_unique<RecoveryStore>(folder, lockName);
    std::optional<Project> loaded;
    switch (recoveryStore->open(loaded)) {
        case RecoveryStore::OpenResult::none: return;
        case RecoveryStore::OpenResult::locked:
            showError("Another instance owns crash recovery. Save edits in this window manually.");
            return;
        case RecoveryStore::OpenResult::failed:
            showError("Cannot read the recovery files. Automatic recovery is paused to preserve them. Save manually.");
            return;
        case RecoveryStore::OpenResult::recovered:
            recovered = true;
            install(std::move(*loaded), {});
            announce("Recovered project. Use Save as to keep it.");
            return;
    }
}

void Panel::discardRecovery() {
    recovered = false;
    if (recoveryStore) recoveryStore->discard();
}

void Panel::checkpoint(const Project& state) {
    if (!recoveryStore) return;
    if (recoveryStore->checkpoint(state, dirty))
        showError("Automatic recovery copy failed. Save your changes manually.");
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
    if (exporter && exporter->running()) {
        if (exporter->joinIfComplete()) {
            projectUi->setExporting(false, 0);
            const auto errorText = exporter->errorMessage();
            const auto error = String::fromUTF8(errorText.c_str());
            message = error.isEmpty() ? "Exported" : "";
            if (error == "Cancelled") {
                message = error;
                announce("Export cancelled");
            } else if (error.isNotEmpty()) showError("Export failed. " + error);
            else announce("WAV export finished");
        } else projectUi->setExporting(true, exporter->progress());
    }
    syncProjectPanel();
    syncSidePanelHeader();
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
    syncSidePanelHeader();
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
    if (exporter && exporter->running()) {
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon, "Export running",
                                         "Wait for the render or cancel it before closing.");
        return;
    }
    confirmDiscard([this] { discardRecovery(); JUCEApplication::quit(); });
}

void Panel::showError(const String& error) {
    announce(error);
    if (getPeer() != nullptr)
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Natterjack", error);
}

void Panel::chooseFile(Action action) {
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
    ui::focusCurrentFileName();
}

void Panel::openProject(const File& file) {
    processFile(Action::open, file);
}

void Panel::saveProject(const File& file) {
    processFile(Action::save, file);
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
            recovered = recoveryStore && pathOf(file) == recoveryStore->path();
            if (!recovered) recovered = !(file.hasFileExtension("fbproj") || file.hasFileExtension("rbnext"));
            install(std::move(project), recovered ? File{} : file);
            announce("Opened " + file.getFileNameWithoutExtension());
        } else {
            auto destination = file;
            if (action == Action::save) destination = fileOf(projectSavePath(pathOf(file)));
            if (recoveryStore && !recoveryStore->path().empty()
                && (pathOf(file) == recoveryStore->path() || pathOf(destination) == recoveryStore->path()))
                throw std::runtime_error("Choose a file outside the recovery location.");
            auto state = Project::capture(device.engine);
            state.save(pathOf(destination));
            saved = std::move(state);
            currentFile = destination;
            discardRecovery();
            dirty = false;
            message = "Saved";
            syncProjectPanel();
            announce("Saved " + destination.getFileNameWithoutExtension());
        }
    } catch (const std::exception& e) {
        const auto failure = String::fromUTF8(e.what());
        showError(action == Action::wave || action == Action::stems ? "Export failed. " + failure : failure);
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
    drumUi->reset();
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
    if (exporter && exporter->running()) return;
    const auto options = projectUi->exportOptions();
    message.clear();
    syncProjectPanel();
    if (!exporter) exporter = std::make_unique<ExportWorker>();
    exporter->start(options, pathOf(file), stems, Project::capture(device.engine));
    projectUi->setExporting(true, 0);
    syncSidePanelHeader();
}
}
