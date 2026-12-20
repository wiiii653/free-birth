#include "Panel.h"

namespace fb {
using namespace juce;
namespace {
const Colour base{0xff121417}, surface{0xff202328}, mint{0xff63ebc1}, amber{0xffffb24f},
             bright{0xfff0f3f5}, dim{0xffbec6d1}, rim{0xff525c6c};

class Guide final : public ui::Group, private Timer {
public:
    explicit Guide(Device& d) : device(d) {
        setTitle("Natterjack keyboard and audio guide");
        setSize(670, 516);
        label(title, "Keyboard shortcuts", 24, 16, 390, 34, 23, bright);
        label(version, "Natterjack " NATTERJACK_VERSION, 420, 18, 225, 30, 16, mint);
        const char* keys[]{"F6 / Shift + F6", "Tab / Shift + Tab", "Enter", "Arrows / Backspace",
                           "1 through 4", "[  ]    /    G", "A / S       Z / X", "L/T/F/V/R/B/P/C", "Space / M",
                           "I  (narrow window)", "Ctrl + Z", "Ctrl + Alt + Z", "Ctrl + N / O / S / E",
                           "Ctrl + plus / minus / 0", "Ctrl + Shift + M"};
        const char* actions[]{"Jump from Header through Mixer, forward or back", "Move through individual controls",
                              "Press a button or type a slider value", "Move in a grid, adjust a slider or reset it",
                              "Select a track. Up and Down change drum rows", "Select a step or toggle its note or hit",
                              "Accent / synth slide, lower or raise synth note", "Live, Song, FX, Sound, Keys, Sampler, Piano roll, Chip",
                              "Play or stop  /  mute or unmute", "Open or close the project, pattern and mixer side panel",
                              "Undo in this view. Add Shift to redo",
                              "Undo song, sound and mix edits from any view", "New, open, save or export a WAV",
                              "Enlarge, shrink or restore the window. Compact sizes reflow the panels.",
                              "Open Song and focus the MIDI output port"};
        for (int i = 0; i < 15; ++i) {
            String key = keys[i];
#if JUCE_MAC
            key = key.replace("Ctrl", "Cmd").replace("Alt", "Option");
#endif
            const int y = 60 + i * 21;
            label(shortcuts[i], key, 25, y, 195, 22, 15, mint);
            label(details[i], actions[i], 220, y, 427, 22, 15, bright);
        }
        label(audio, "AUDIO OUTPUT", 26, 388, 215, 25, 14, amber);
        label(route, "", 26, 415, 619, 25, 16, bright);
        label(load, "", 26, 449, 446, 30, 15, dim);
        addAndMakeVisible(copy);
        copy.setTitle("Copy diagnostics");
        copy.setBounds(479, 450, 162, 34);
        copy.setTooltip("Copy app version, audio device, rate, buffer size, CPU load and xrun count.");
        copy.setColour(TextButton::buttonColourId, Colour{0xff246457});
        copy.onClick = [this] {
            SystemClipboard::copyTextToClipboard(version.getText() + "\n" + route.getText() + "\n" + load.getText());
            copy.setButtonText("Copied");
            copied = 4;
        };
        timerCallback();
        startTimerHz(2);
    }

    void paint(Graphics& g) override {
        g.fillAll(base);
        g.setColour(surface);
        g.fillRoundedRectangle(12, 380, 646, 121, 9);
        g.setColour(rim);
        g.drawHorizontalLine(54, 25, 645);
    }

private:
    void label(Label& l, const String& text, int x, int y, int w, int h, float height, Colour c) {
        addAndMakeVisible(l);
        l.setBounds(x, y, w, h);
        l.setColour(Label::textColourId, c);
        l.setFont(FontOptions(height, Font::bold));
        l.setText(text, dontSendNotification);
    }
    void timerCallback() override {
        auto& m = device.manager;
        if (auto* out = m.getCurrentAudioDevice(); out && device.ready()) {
            const auto info = m.getCurrentAudioDeviceType() + "   /   " + out->getName()
                            + "   /   " + String(roundToInt(out->getCurrentSampleRate())) + " Hz   /   "
                            + String(out->getCurrentBufferSizeSamples()) + " frames";
            route.setText(info, dontSendNotification);
            route.setTooltip(info);
            load.setText("Audio CPU   " + String(100.0 * m.getCpuUsage(), 1) + "%      /      Reported xruns   "
                         + String(m.getXRunCount()), dontSendNotification);
            load.setTooltip("JUCE callback load and reported overruns or underruns. Device reporting varies.");
        } else {
            route.setText("No active output. Choose a device in Audio setup.", dontSendNotification);
            route.setTooltip({});
            load.setText("Audio statistics unavailable", dontSendNotification);
        }
        if (copied > 0 && --copied == 0) copy.setButtonText("Copy diagnostics");
    }
    Device& device;
    Label title, version, audio, route, load;
    std::array<Label, 15> shortcuts, details;
    ui::Button copy{"Copy diagnostics"};
    int copied = 0;
};
}

void Panel::showGuide() {
    if (dialog != nullptr) {
        dialog->setVisible(true);
        dialog->toFront(true);
        return;
    }
    DialogWindow::LaunchOptions options;
    options.content.setOwned(new Guide(device));
    options.dialogTitle = "Natterjack help";
    options.dialogBackgroundColour = base;
    options.componentToCentreAround = this;
    options.resizable = false;
    launchDialog(options);
}

void Panel::globalFocusChanged(Component* current) {
    if (current && isParentOf(current)) {
        const auto area = getLocalArea(current, current->getLocalBounds());
        if (!current->isShowing() || !current->isEnabled()
            || (focusGroup(current) < 4 && sideBackdrop.isVisible()
                && sideBackdrop.getBounds().intersects(area)))
            restoreFocus(current);
    }
    repaint();
}

void Panel::paintOverChildren(Graphics& g) {
    auto* focused = Component::getCurrentlyFocusedComponent();
    if (!focused || !isParentOf(focused)) return;
    if (auto* slider = focused->findParentComponentOfClass<Slider>()) focused = slider;
    if (!focused->isShowing() || !focused->isEnabled()) return;
    const auto area = getLocalArea(focused, focused->getLocalBounds());
    if (sideBackdrop.isVisible() && focusGroup(focused) < 4 && sideBackdrop.getBounds().intersects(area))
        return;
    ui::drawFocusRing(g, area.toFloat());
}

// A single traversal supplies both Tab and the section jumps. Use actual
// bounds to exclude clipped controls in the overlaid side panel.
int Panel::focusGroup(const Component* control) const {
    const auto inside = [control](const Component* part) {
        return part && (part == control || part->isParentOf(control));
    };
    if (inside(header.get())) return 0;
    if (inside(transport.get())) return 1;
    if (inside(footerUi.get())) return 3;
    if (inside(projectUi.get())) return 4;
    if (inside(patternBankUi.get())) return 5;
    if (inside(mixerUi.get())) return 6;
    if (control && isParentOf(control)) return 2;
    return -1;
}

std::vector<Component*> Panel::focusStops(Component* subtree) const {
    std::array<std::vector<Component*>, 7> parts;
    auto collect = [&](auto& visit, Component& parent, Rectangle<int> clip) -> void {
        for (auto* child : parent.getChildren()) {
            if (!child->isVisible() || !child->isEnabled()) continue;
            const auto area = getLocalArea(child, child->getLocalBounds());
            auto visible = area.getIntersection(clip);
            if (visible.isEmpty()) continue;
            const int section = focusGroup(child);
            if (section < 4 && sideBackdrop.isVisible()
                && visible.intersects(sideBackdrop.getBounds()))
                visible = visible.withRight(std::max(visible.getX(), sideBackdrop.getX()));
            if (visible.isEmpty()) continue;
            if (child->getWantsKeyboardFocus()) {
                if (area == visible && (!subtree || subtree == child || subtree->isParentOf(child)))
                    parts[size_t(section)].push_back(child);
                continue; // sliders, combos and lists own their internal focus
            }
            visit(visit, *child, visible);
        }
    };
    collect(collect, const_cast<Panel&>(*this), getLocalBounds());
    std::vector<Component*> result;
    for (auto& part : parts) {
        std::stable_sort(part.begin(), part.end(), [this](const Component* a, const Component* b) {
            const auto first = getLocalArea(a, a->getLocalBounds());
            const auto second = getLocalArea(b, b->getLocalBounds());
            const auto order = [](const Component* c, Rectangle<int> area) {
                const int explicitOrder = c->getExplicitFocusOrder();
                return std::tuple(explicitOrder > 0 ? explicitOrder : 1000, area.getCentreY() / 12,
                                  area.getX(), area.getY());
            };
            return order(a, first) < order(b, second);
        });
        result.insert(result.end(), part.begin(), part.end());
    }
    return result;
}

class Panel::Traverser final : public ComponentTraverser {
public:
    explicit Traverser(Panel& owner) : panel(owner) {}
    Component* getDefaultComponent(Component* parent) override {
        const auto stops = getAllComponents(parent);
        return stops.empty() ? nullptr : stops.front();
    }
    Component* getNextComponent(Component* current) override { return move(current, 1); }
    Component* getPreviousComponent(Component* current) override { return move(current, -1); }
    std::vector<Component*> getAllComponents(Component* parent) override { return panel.focusStops(parent); }
private:
    Component* move(Component* current, int delta) {
        const auto stops = panel.focusStops();
        for (size_t i = 0; i < stops.size(); ++i)
            if (stops[i] == current || stops[i]->isParentOf(current)) {
                const int count = int(stops.size());
                return stops[size_t((int(i) + count + delta) % count)];
            }
        if (stops.empty()) return nullptr;
        return delta > 0 ? stops.front() : stops.back();
    }
    Panel& panel;
};

std::unique_ptr<ComponentTraverser> Panel::createKeyboardFocusTraverser() {
    return std::make_unique<Traverser>(*this);
}

void Panel::restoreFocus(Component* preferred) {
    if (!isShowing() || getPeer() == nullptr) return;
    const auto stops = focusStops();
    if (std::find(stops.begin(), stops.end(), preferred) != stops.end()) ui::focus(*preferred);
    else if (preferred && focusSection(focusGroup(preferred))) return;
    else if (!stops.empty()) ui::focus(*stops.front());
}

// The most useful control of each section. Arrow keys must not change a
// setting right after a view opens, so a view never names a slider or a list.
Component* Panel::sectionAnchor(int group) {
    switch (group) {
        case 0: return &header->anchor(track);
        case 1: return &transport->anchor();
        case 2:
            if (roll->isVisible()) return &roll->anchor();
            if (sampler->isVisible()) return &sampler->anchor();
            if (playingView->isVisible()) return &playingView->anchor();
            if (live->isVisible()) return &live->anchor();
            if (sound->isVisible()) return &sound->anchor();
            if (chip->isVisible()) return &chip->anchor();
            if (timelineView->isVisible()) return &timelineView->anchor();
            if (performance->isVisible()) return &performance->anchor();
            if (isKit()) return &grid().anchor();
            return &patternUi->anchor();
        case 3: return &footerUi->songOpener();
        case 4: return &projectUi->anchor();
        case 5: return &patternBankUi->anchor(device.engine.tracks[track].selected());
        case 6: return &mixerUi->anchor(track);
        default: return nullptr;
    }
}

// Focus a section's anchor, or its first control while the anchor is
// disabled or covered by the side panel.
bool Panel::focusSection(int group, Component* subtree) {
    const auto stops = focusStops(subtree);
    auto* target = sectionAnchor(group);
    if (std::find(stops.begin(), stops.end(), target) == stops.end()) {
        const auto first = std::find_if(stops.begin(), stops.end(),
            [&](const Component* stop) { return focusGroup(stop) == group; });
        if (first == stops.end()) return false;
        target = *first;
    }
    ui::focus(*target);
    return true;
}

void Panel::jump(bool backwards) {
    constexpr int count = 7;
    int group = focusGroup(Component::getCurrentlyFocusedComponent());
    if (group < 0) group = backwards ? 0 : count - 1;
    const int delta = backwards ? -1 : 1;
    for (int i = 0; i < count; ++i) {
        group = (group + count + delta) % count;
        const bool inPanel = layout.narrow && group >= 4;
        if (inPanel && !sidePanelOpen) {
            toggleSidePanel();
            f6OpenedPanel = true;
        } else if (!inPanel && sidePanelOpen && f6OpenedPanel) {
            toggleSidePanel();
        }
        if (focusSection(group)) return;
    }
}
}
