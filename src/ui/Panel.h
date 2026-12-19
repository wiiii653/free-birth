#pragma once
#include "audio/Device.h"
#include "UiStyle.h"
#include "Layout.h"
#include "HeaderPanel.h"
#include "TransportPanel.h"
#include "ProjectPanel.h"
#include "PatternBankPanel.h"
#include "MixerPanel.h"
#include "FooterPanel.h"
#include "SynthVoicePanel.h"
#include "SynthPatternPanel.h"
#include "TrackControls.h"
#include "DrumPanel.h"
#include "ProjectFiles.h"
#include "DrumGrid.h"
#include "Performance.h"
#include "TimelineView.h"
#include "LiveView.h"
#include "SoundView.h"
#include "ChipView.h"
#include "PlayView.h"
#include "Sampler.h"
#include "RollView.h"
#include <optional>
#include "sequencer/PatternEditor.h"
#include <array>
#include "export/Wave.h"
#include <thread>
#include <juce_audio_utils/juce_audio_utils.h>

namespace fb {
class Panel final : public juce::Component, private juce::Timer, private juce::FocusChangeListener {
public:
    enum class Action { open, save, wave, stems, readMidi, writeMidi };
    explicit Panel(Device&, juce::File recoveryFolder = {});
    ~Panel() override;
    void requestClose();
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool exportRunning() const { return exporter && exporter->running(); }
    void openProject(const juce::File&);
    void saveProject(const juce::File&);
    void selectTrack(int, bool stay = false);
    void selectStep(int);
    void selectPage(int);
    void changePatternPage(int);
    void togglePoly();
    void refreshEditor();
    void syncVoice();
    void syncControlsFromEngine();
    void showRoll(bool);
    void showSampler(bool);
    void showPlaying(bool);
    void showSound(bool);
    void showChip(bool);
    void showLive(bool);
    void showTimeline(bool);
    void showEffects(bool);
    void applyLayout(const ui::Layout&);
    const ui::Layout& currentLayout() const { return layout; }
    bool isSidePanelOpen() const { return sidePanelOpen; }
    bool sidePanelAvailable() const { return layout.narrow; }
    void toggleSidePanel();
    void placeChipButton();
    void raiseSidePanel();
    void pollWorkspace();
    std::unique_ptr<juce::ComponentTraverser> createKeyboardFocusTraverser() override;
    using AnnouncementListener = std::function<void(const juce::String&)>;
    void setAnnouncementListener(AnnouncementListener listener) { announcementListener = std::move(listener); }
    void announce(const juce::String&);
    void pollUi();
    void patternHistory(bool redo);
    Engine& engine() { return device.engine; }
    Device& audioDevice() { return device; }
    int trackIndex() const { return track; }
    int selectedStep() const { return selected; }
    int patternPageNumber() const { return patternPage; }
    bool isKit() const { return track >= 2; }
    Engine::Bass& bass() { return device.engine.bass[track]; }
    PatternEditor& editor() { return isKit() ? grid().editor() : editors[track]; }
    DrumGrid& grid() { return drumUi->activeGrid(); }
    bool hasDialog() const { return dialog != nullptr; }
    void launchDialog(juce::DialogWindow::LaunchOptions&);
    void chooseFile(Action action);
    ui::Style& style() { return look; }
    void showError(const juce::String&);
    HeaderPanel& headerPanel() { return *header; }
    TransportPanel& transportPanel() { return *transport; }
    ProjectPanel& projectPanel() { return *projectUi; }
    PatternBankPanel& patternBank() { return *patternBankUi; }
    MixerPanel& mixerPanel() { return *mixerUi; }
    FooterPanel& footerPanel() { return *footerUi; }
    SynthVoicePanel& synthVoice() { return *voiceUi; }
    SynthPatternPanel& synthPattern() { return *patternUi; }
    TrackControls& trackControls() { return *trackControlsUi; }
    DrumPanel& drumEditor() { return *drumUi; }
    TimelineView& timelinePanel() { return *timelineView; }
    Sampler& samplerPanel() { return *sampler; }
    SoundView& soundPanel() { return *sound; }
    Performance& performancePanel() { return *performance; }

private:
    void timerCallback() override;
    void syncPoly();
    std::unique_ptr<RollView> roll;
    std::unique_ptr<Sampler> sampler;
    bool keyStateChanged(bool) override;
    std::unique_ptr<PlayView> playingView;
    void coverEditor(bool);
    void viewChanged(juce::Component&, bool, juce::Component* opener);
    void startView(juce::Component&);
    void endView(juce::Component&, juce::Component& fallback);
    void restoreFocus(juce::Component*);
    juce::Component* sectionAnchor(int group);
    bool focusSection(int group, juce::Component* subtree = nullptr);
    int focusGroup(const juce::Component*) const;
    std::vector<juce::Component*> focusStops(juce::Component* subtree = nullptr) const;
    class Traverser;
    juce::Component::SafePointer<juce::Component> viewOpener;
    juce::Component::SafePointer<juce::Component> openView;
    AnnouncementListener announcementListener;
    std::unique_ptr<LiveView> live;
    void setupRecovery();
    void checkpoint(const Project&);
    void discardRecovery();
    juce::File recoveryRoot;
    std::unique_ptr<RecoveryStore> recoveryStore;
    bool recovered = false;
    int checkpointTick = 0;
    void setupStepTools();
    void syncStepTools();
    void setupWorkspace();
    void syncSidePanelHeader();
    void syncWorkspace();
    struct SideBackdrop final : juce::Component {
        void paint(juce::Graphics&) override;
    };
    SideBackdrop sideBackdrop;
    ui::Layout layout;
    bool sidePanelOpen = false;
    bool spaceHeld = false;
    bool f6OpenedPanel = false;
    bool viewHadFocus = false;
    void syncProjectPanel();
    void syncPages();
    void syncPatternPage();
    int page() { return isKit() ? grid().page() : selected / Clock::steps; }
    int patternPage = 0;
    void copyBank();
    void pasteBank(bool duplicate);
    void confirmDiscard(std::function<void()>);
    void install(Project, juce::File);
    void processFile(Action, const juce::File&);
    void startExport(juce::File, bool);
    std::unique_ptr<HeaderPanel> header;
    std::unique_ptr<TransportPanel> transport;
    std::unique_ptr<ProjectPanel> projectUi;
    std::unique_ptr<PatternBankPanel> patternBankUi;
    std::unique_ptr<MixerPanel> mixerUi;
    std::unique_ptr<FooterPanel> footerUi;
    std::unique_ptr<SynthVoicePanel> voiceUi;
    std::unique_ptr<SynthPatternPanel> patternUi;
    std::unique_ptr<TrackControls> trackControlsUi;
    std::unique_ptr<DrumPanel> drumUi;
    Bank clipboard;
    Project saved, blank;
    juce::File currentFile;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    bool dirty = false;
    int tick = 0;
    std::unique_ptr<ExportWorker> exporter;
    void showSettings();
    void showGuide();
    void globalFocusChanged(juce::Component*) override;
    void paintOverChildren(juce::Graphics&) override;
    void jump(bool backwards);
    void togglePlayback();
    void editStep(Step);
    void setupPattern();
    void updateHistory();
    ui::Style look;
    Device& device;
    std::array<PatternEditor, 2> editors;
    std::array<int, 2> selections{};
    int track = 0;
    void setupTracks();
    int selected = 0;
    std::unique_ptr<TimelineView> timelineView;
    std::unique_ptr<Performance> performance;
    std::unique_ptr<SoundView> sound;
    std::unique_ptr<ChipView> chip;
    juce::TooltipWindow tips{this, 500};
    juce::Component::SafePointer<juce::DialogWindow> dialog;
    juce::String status;
};
}
