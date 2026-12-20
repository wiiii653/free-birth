#pragma once
#include "UiStyle.h"
#include "project/Project.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>
#include <deque>
#include <future>
#include <optional>

namespace fb {
class Panel;
class Sampler final : public ui::Group, private juce::ListBoxModel, public juce::FileDragAndDropTarget {
public:
    explicit Sampler(Panel&);
    ~Sampler() override;
    void paint(juce::Graphics&) override;
    void poll();
    bool busy() const { return pending.valid(); }
    void cancelPreview();
    void sync(int index);
    void leave();
    void reset();
    void history(bool forward);
    juce::Component& anchor() { return pads[size_t(row)]; }
    void drop(const juce::File&, int index);
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    struct Waveform final : ui::CursorSurface {
        explicit Waveform(Sampler& owner) : view(owner) {}
        Sampler& view;
        int zoom = 1, left = 0;
        bool start = false;
        void magnify(int);
        bool keyPressed(const juce::KeyPress&) override;
        juce::String cursorValue() const override;
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    };
    struct Edit { int kit, row; DrumPreset before, after; };
    struct Item { juce::String key, name; int factoryIndex = -1; };
    enum class Job { folder, load, preview, relink, kit, save };
    struct Result {
        juce::Array<juce::File> files;
        drums::Sample sample;
        DrumPreset preset;
    };
    using Button = ui::Button;
    Panel& panel;
    Engine& engine;
    int kit = 0, row = 0;
    drums::Machine& machine() { return engine.kits[kit]; }
    const drums::Sample& current() { return machine().custom()[row]; }
    Waveform waveform{*this};
    std::array<Button, drums::rows> pads;
    std::array<ui::Slider, 8> controls;
    Button folder, library, mark, favorites, preview, use, loadWav, open, save, undo, redo, close;
    Button listen, reverse, normal, clear, plus, minus;
    juce::ComboBox packs;
    juce::TextEditor search;
    juce::Label status;
    juce::File favoriteFile, directory;
    juce::StringArray stars;
    juce::Array<juce::File> files;
    std::array<drums::Samples, 3> banks;
    std::vector<Item> items;
    juce::ListBox list{"Sample browser", this};
    bool factory = true;
    int getNumRows() override { return int(items.size()); }
    juce::String getNameForRow(int) override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override;
    void returnKeyPressed(int) override;
    void selectedRowsChanged(int) override;
    void filter();
    void browse(bool assign);
    void report(juce::String);
    void update();
    void commit(DrumPreset);
    void pad(int);
    void edit(int);
    void begin();
    void finish();
    void replace(drums::Sample, bool relink);
    std::deque<Edit> past, future;
    std::optional<Edit> drag;
    std::unique_ptr<juce::FileChooser> chooser;
    std::future<Result> pending;
    std::function<void(Result)> accept;
    std::function<void()> queued;
    bool previewing = false;
    void choose(Job);
    void run(Job, juce::File);
};
}
