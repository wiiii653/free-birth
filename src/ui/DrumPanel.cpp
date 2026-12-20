#include "DrumPanel.h"

namespace fb {
using namespace juce;

DrumPanel::DrumPanel(Engine& e, std::function<void()> onChanged) : engine(e) {
    setComponentID("DrumEditor");
    setTitle("Drum editor");
    for (int i = 0; i < 2; ++i) {
        grids[size_t(i)] = std::make_unique<DrumGrid>(engine.kits[size_t(i)], i + 2);
        addChildComponent(*grids[size_t(i)]);
        grids[size_t(i)]->setLookAndFeel(&style);
        grids[size_t(i)]->changed = onChanged;
        grids[size_t(i)]->setBounds(2, 47, 920, 438);
    }
    setVisible(false);
}

void DrumPanel::resized() {
    for (auto& g : grids) g->setBounds(2, 47, 920, 438);
}

void DrumPanel::paint(Graphics& g) {
    ui::box(g, {2, 2, 920, 488}, ui::surface, ui::rim);
    ui::label(g, currentTrack == 2 ? "DRUM / 08" : "DRUM / 09", 22, 11, 120, 32, 18, ui::mint);
}

void DrumPanel::setTrack(int track) {
    const bool kit = track >= 2;
    setVisible(kit);
    if (!kit) return;
    if (track != currentTrack) {
        currentTrack = track;
        repaint(0, 0, 924, 44);
    }
    for (int j = 0; j < 2; ++j)
        grids[size_t(j)]->setVisible(track == j + 2);
}

DrumGrid& DrumPanel::activeGrid() {
    return *grids[size_t(std::clamp(currentTrack - 2, 0, 1))];
}

void DrumPanel::reset() {
    for (auto& g : grids) g->reset();
    currentTrack = 2;
    repaint();
}

void DrumPanel::poll() {
    if (!isVisible()) return;
    const auto& t = engine.tracks[size_t(currentTrack)];
    activeGrid().setPosition(engine.playing() && t.sounding.load() == t.selected()
                                 ? t.position.load() : -1, t.steps());
}
}
