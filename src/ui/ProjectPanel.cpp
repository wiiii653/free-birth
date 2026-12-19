#include "ProjectPanel.h"

namespace fb {
using namespace juce;

ProjectPanel::ProjectPanel(Actions actions) {
    setComponentID("Project");
    setTitle("Project");
    setOpaque(true);
    ui::addButton(style, *this, empty, {}, ui::mint);
    ui::addButton(style, *this, open, {}, ui::mint);
    ui::addButton(style, *this, save, {}, ui::mint);
    ui::addButton(style, *this, saveAs, {}, ui::mint);
    empty.onClick = std::move(actions.onNew);
    open.onClick = std::move(actions.onOpen);
    save.onClick = std::move(actions.onSave);
    saveAs.onClick = std::move(actions.onSaveAs);
    auto configure = [this](ComboBox& box, const String& name) {
        addAndMakeVisible(box);
        box.setName(name);
        box.setTitle(name);
        box.setTooltip(name);
        box.setColour(ComboBox::backgroundColourId, ui::ink);
        box.setColour(ComboBox::outlineColourId, ui::rim);
    };
    configure(rate, "Export sample rate");
    for (int hz : {44100, 48000, 96000}) rate.addItem(String(hz) + " Hz", hz);
    rate.setSelectedId(48000, dontSendNotification);
    configure(depth, "Export resolution");
    depth.addItem("16-bit PCM", 16);
    depth.addItem("24-bit PCM", 24);
    depth.addItem("32-bit float", 32);
    depth.addItem("16-bit dithered", 17);
    depth.setSelectedId(24, dontSendNotification);
    depth.setTooltip("Export resolution. 16-bit dithered adds TPDF dither.");
    configure(bars, "Duration in 4/4 bars");
    bars.setLookAndFeel(&style);
    for (int n : {1, 2, 4, 8, 16, 32, 64, 128}) bars.addItem(String(n) + (n == 1 ? " bar" : " bars"), n);
    bars.setSelectedId(4, dontSendNotification);
    ui::addButton(style, *this, tail, {}, ui::mint);
    tail.setButtonText("Tail");
    tail.setClickingTogglesState(true);
    tail.setName("Export tail");
    tail.setTitle("Export tail");
    tail.setTooltip("Keep delay, reverb, send and release tails, up to 30 seconds.");
    bounce.setTitle("Export WAV");
    bounce.readValue = [this] { return shownExporting ? bounce.getButtonText() : String{}; };
    ui::addButton(style, *this, bounce, {}, ui::mint);
    bounce.setColour(TextButton::buttonColourId, Colour{0xff246457});
    bounce.setTooltip("Render from step one with the current mix, including mutes, solos and sends.");
    bounce.onClick = std::move(actions.onExport);
}

void ProjectPanel::resized() {
    empty.setBounds(14, 28, 56, 30);
    open.setBounds(71, 28, 62, 30);
    save.setBounds(134, 28, 60, 30);
    saveAs.setBounds(195, 28, 80, 30);
    rate.setBounds(15, 64, 112, 27);
    depth.setBounds(131, 64, 145, 27);
    bars.setBounds(15, 97, 110, 28);
    tail.setBounds(129, 97, 44, 28);
    bounce.setBounds(177, 95, 99, 32);
}

void ProjectPanel::paint(Graphics& g) {
    g.fillAll(ui::base);
    ui::box(g, {0, 0, 288, 134}, ui::surface, ui::rim);
    ui::label(g, (shownDirty ? "*  " : "") + (shownFile.isEmpty() ? String("Untitled") : shownFile),
              16, 1, 169, 26, 15, shownDirty ? ui::amber : ui::bright);
    ui::label(g, shownMessage, 186, 1, 91, 26, 15, ui::mint);
}

void ProjectPanel::setProject(const String& fileName, bool dirty, const String& message) {
    if (fileName == shownFile && dirty == shownDirty && message == shownMessage) return;
    shownFile = fileName;
    shownDirty = dirty;
    shownMessage = message;
    repaint(0, 0, 288, 34);
}

void ProjectPanel::setExporting(bool running, int progress) {
    if (running == shownExporting && (!running || progress == shownProgress)) return;
    shownExporting = running;
    shownProgress = running ? progress : 0;
    if (running) {
        empty.setEnabled(false);
        open.setEnabled(false);
        bounce.setButtonText("Cancel " + String(progress) + "%");
    } else {
        empty.setEnabled(true);
        open.setEnabled(true);
        bounce.setButtonText("Export WAV");
    }
}

Wave ProjectPanel::exportOptions() const {
    const int selectedDepth = depth.getSelectedId();
    const bool useDither = selectedDepth == 17;
    Wave options{rate.getSelectedId(), useDither ? 16 : selectedDepth,
                 std::max(1, bars.getSelectedId())};
    options.dither = useDither;
    options.tail = tail.getToggleState();
    return options;
}

void ProjectPanel::updateSongBars(bool song, const String& text, int& patternBars) {
    if (bars.isEnabled()) patternBars = bars.getSelectedId();
    if (song) bars.setText("Song " + text, dontSendNotification);
    else bars.setSelectedId(patternBars, dontSendNotification);
    // The label keeps its old font until the look-and-feel changes.
    bars.setLookAndFeel(nullptr);
    bars.setLookAndFeel(&style);
    bars.setEnabled(!song);
    bars.setTooltip(song ? "Export one complete song" : "Export duration in bars");
}
}
