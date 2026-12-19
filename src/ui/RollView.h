#pragma once
#include "UiStyle.h"
#include "sequencer/Roll.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace fb {
class Panel;
class RollView final : public ui::Group {
public:
    explicit RollView(Panel&);
    void sync();
    void leave();
    void page(int);
    void poll();
    void history(bool redo);
    juce::Component& anchor() { return grid; }
    void focusEditor() { ui::focus(grid); }
    bool shortcut(const juce::KeyPress&);
    void paint(juce::Graphics&) override;

private:
    struct Grid final : ui::CursorSurface {
        explicit Grid(RollView& owner) : view(owner) {}
        RollView& view;
        juce::String cursorValue() const override;
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    };
    enum class Drag { none, draw, move, resize, range, velocity, slider };
    Panel& panel;
    Grid grid{*this};
    Roll data, before, clipboard;
    Drag drag = Drag::none;
    bool validDrag = true;
    int origin = 0, pitch = 36, cursor = 0, pencil = 36;
    int offset = 0, bottom = 30, playing = -1;
    juce::ComboBox root, scale, zoom, length, shape, inversion;
    ui::Button poly, build;
    std::array<ui::Button,4> voices;
    int voice = 0, track = -1;
    void selectVoice(int);
    void harmonize();
    ui::Button tune, ghost, follow, down, up, undo, redo, close;
    ui::Button all, copy, paste, duplicate, erase, accent, slide, quantize, hear;
    juce::Label status;
    std::array<ui::Slider, 5> controls;
    int columns() const { return zoom.getSelectedId(); }
    int key() const { return root.getSelectedId() - 1; }
    Roll::Scale mode() const { return Roll::Scale(scale.getSelectedId() - 1); }
    void report(juce::String);
    void update();
    void publish();
    void preview(int note, bool chord = false);
    void focus(int step, int note);
    void point(int x, int y);
    void applyMove(int dx, int dy);
    void insert(bool repeat);
    void crop(int delta);
};
}
