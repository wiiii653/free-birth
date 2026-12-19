#pragma once
#include "audio/Device.h"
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
    explicit Panel(Device&);
    ~Panel() override;
    void requestClose();
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void timerCallback() override;
    friend class Performance;
    friend class TimelineView;
    friend class LiveView;
    friend class SoundView;
    friend class ChipView;
    friend class PlayView;
    friend class RollView;
    void showRoll(bool);
    void togglePoly();
    void syncPoly();
    juce::TextButton polyButton{"Mono"};
    juce::TextButton rollButton{"Piano roll   P"};
    std::unique_ptr<RollView> roll;
    friend class Sampler;
    void showSampler(bool);
    juce::TextButton sampleButton{"Sampler   B"};
    std::unique_ptr<Sampler> sampler;
    void showPlaying(bool);
    bool keyStateChanged(bool) override;
    juce::TextButton keysButton{"Keys   R"};
    std::unique_ptr<PlayView> playingView;
    void coverEditor(bool);
    void showSound(bool);
    void showChip(bool);
    void syncVoice();
    void showLive(bool);
    juce::TextButton liveButton{"Live"};
    std::unique_ptr<LiveView> live;
    void showTimeline(bool);
    void setupRecovery();
    void checkpoint(const Project&);
    void discardRecovery();
    juce::InterProcessLock recoveryLock{"FreeBirth-Recovery-0.5"};
    juce::File recovery;
    bool recovered = false, recoveryWarning = false;
    int checkpointTick = 0;
    std::optional<Project> previousCopy;
    void setupStepTools();
    void syncStepTools();
    void showLockMenu(int);
    void selectLock(int, int);
    void showEffects(bool);
    void setupWorkspace();
    void paintWorkspace(juce::Graphics&);
    void pollWorkspace();
    void syncWorkspace();
    void applyMixerView();
    void refreshMixerButton();
    void syncPages();
    void syncPatternPage();
    void changePatternPage(int);
    void selectPage(int);
    int page() { return isKit() ? grid().page() : selected / Clock::steps; }
    int patternPage = 0;
    void copyBank();
    void pasteBank(bool duplicate);
    void confirmDiscard(std::function<void()>);
    enum class Action { open, save, wave, stems, readMidi, writeMidi };
    void choose(Action);
    void processFile(Action, const juce::File&);
    void install(Project, juce::File);
    void startExport(juce::File, bool);
    void showError(const juce::String&);
    juce::TextButton empty{"New"}, open{"Open"}, save{"Save"}, saveAs{"Save as"};
    juce::TextButton bounce{"Export WAV"}, copy{"Copy"}, paste{"Paste"}, twice{"Double"}, tail{"Tail"};
    juce::ComboBox rate, depth, bars, patches;
    std::array<juce::TextButton, 4> bankButtons, pages, solo, channelMute;
    juce::TextButton patternPrev{"<"}, patternNext{">"};
    juce::Label patternPageLabel;
    std::array<juce::Slider, 4> channelGain, pan, sendDelay, sendReverb;
    juce::TextButton mixerButton{"Mixer"};
    bool sendView = false;
    int mixerButtonState = -1;
    std::array<float, 4> peaks{};
    Bank clipboard;
    Project saved, blank;
    juce::File currentFile;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message, exportError;
    bool dirty = false;
    int tick = 0;
    std::atomic<int> progress{0};
    std::atomic<bool> complete{false}, cancel{false};
    std::thread worker;
    void showSettings();
    void showGuide();
    void globalFocusChanged(juce::Component*) override;
    void paintOverChildren(juce::Graphics&) override;
    void jump(bool backwards);
    int group = -1;
    juce::TextButton help{"Help  F1"};
    void togglePlayback();
    void selectStep(int);
    void editStep(Step);
    void setupPattern();
    void updateHistory();
    void setupVoice();
    void addButton(juce::TextButton&, juce::Rectangle<int>, juce::Colour on);
    void addSlider(juce::Slider&, juce::Rectangle<int>, const juce::String& name,
                   int low, int high, int initial, const juce::String& unit, bool rotary = false,
                   const juce::String& tooltipText = {});
    struct Style final : juce::LookAndFeel_V4 {
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                                  bool, bool) override;
        void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float,
                              juce::Slider&) override;
        juce::Label* createSliderTextBox(juce::Slider&) override;
    } style;
    Device& device;
    std::array<PatternEditor, 2> editors;
    std::array<std::unique_ptr<DrumGrid>, 2> grids;
    std::array<juce::TextButton, 4> tabs, trackMutes;
    std::array<int, 2> selections{};
    int track = 0;
    juce::Slider length;
    void setupTracks();
    void selectTrack(int, bool stay = false);
    void refreshEditor();
    bool isKit() const { return track >= 2; }
    DrumGrid& grid() { return *grids[track - 2]; }
    PatternEditor& editor() { return isKit() ? grid().editor() : editors[track]; }
    Engine::Bass& bass() { return device.engine.bass[track]; }
    juce::TextButton undo{"Undo"}, redo{"Redo"}, clear{"Clear"}, restore{"Starter"};
    juce::TextButton play{"Play"}, stop{"Stop"}, mute{"Mute"}, settings{"Audio setup"};
    juce::TextButton license{"License"};
    juce::TextButton monitor{"440 Hz"}, saw{"Saw"}, square{"Square"};
    juce::Slider tempo, gain, note, velocity, gate;
    std::array<juce::Slider, acid::square> knobs;
    struct Column { juce::TextButton pitch, on, accent, slide; };
    std::array<Column, Clock::steps> columns;
    int selected = 0;
    juce::TextButton showRack{"FX + Swing"}, showSong{"Song"};
    std::unique_ptr<TimelineView> timelineView;
    std::array<juce::Slider, 4> tools;
    std::array<juce::TextButton, 2> lockButtons;
    std::array<int, 2> synthLockChoice{0, 1}, drumLockChoice{0, 1};
    std::unique_ptr<Performance> performance;
    juce::TextButton soundButton{"Sound"};
    std::unique_ptr<SoundView> sound;
    std::unique_ptr<ChipView> chip;
    juce::TextButton chipButton{"Chip"};
    juce::TooltipWindow tips{this, 500};
    juce::Component::SafePointer<juce::DialogWindow> dialog;
    juce::String status;
    float meter = 0;
};
}
