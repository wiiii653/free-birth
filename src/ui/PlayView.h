#pragma once
#include "UiStyle.h"
#include "sequencer/NoteBank.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;
class PlayView final : public ui::Group {
public:
    explicit PlayView(Panel&);
    void paint(juce::Graphics&) override;
    juce::Component& anchor() { return record; }
    void poll();
    void sync();
    void finish();
    bool inTake() const { return bank.recording(); }
    void reset() { bank.reset(); status.clear(); }
    void history(bool redo);
    void recordPass();
    bool shortcut(int key);
    void releaseKeys();
    void checkKeys();
    void importFile(const std::filesystem::path&);
    void exportFile(const std::filesystem::path&);
private:
    struct Key final : juce::Button, juce::FileDragAndDropTarget {
        bool isInterestedInFileDrag(const juce::StringArray&) override;
        void filesDropped(const juce::StringArray&, int, int) override;
        int row = 0;
        Key() : Button("Note") {}
        void paintButton(juce::Graphics&, bool, bool) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void buttonStateChanged() override;
        int strike = 0;
        PlayView* owner = nullptr;
        bool black = false, pad = false, pressed = false, lit = false;
        int note = 0;
        juce::String letter, name;
    };
    void send(int note, int value);
    void panicNow();
    Panel& panel;
    Engine& engine;
    NoteBank bank;
    std::array<Key, 25> keys;
    std::array<bool, 13> typing{};
    ui::Button poly, record, overdub, count, undo, redo, panic, mode, down, up, ports, read, write;
    juce::ComboBox channel, quantize, click;
    ui::Slider velocity, volume, bar;
    juce::Label report;
    juce::String status;
    int base = 36, flash = 0, last = 0;
    unsigned long long paintState = 0;
};
}
