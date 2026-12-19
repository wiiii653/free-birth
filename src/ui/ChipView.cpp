#include "Panel.h"
#include <iterator>

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, amber{0xffffb24f}, violet{0xffb7a4ff}, graphite{0xff202328},
             dim{0xffbac4cd}, bright{0xfff0f3f5}, rim{0xff414853}, ink{0xff101316};
constexpr int rowY(int row) { return 69 + row * 56; }
constexpr int bandY(int row) { return 60 + row * 56; }
const char* trackNames[]{"Acid A", "Acid B", "Drum 08", "Drum 09"};
constexpr int nameX = 18, nameW = 76, levelX = 100, levelW = 102, rateX = 206, rateW = 96,
              pushX = 306, pushW = 142, lowX = 452, lowW = 128, highX = 584, highW = 128,
              filterX = 716, filterW = 64, mixX = 784, mixW = 120;
}

ChipView::ChipView(Panel& parent) : panel(parent), engine(parent.device.engine) {
    setOpaque(true);
    auto button = [&](TextButton& b, Rectangle<int> bounds, Colour c, String text,
                      String name, String hint) {
        panel.addButton(b, bounds, c);
        addAndMakeVisible(b);
        b.setButtonText(text);
        b.setName(name);
        b.setTitle(name);
        b.setTooltip(hint);
    };
    auto combo = [&](ComboBox& b, Rectangle<int> bounds, String name, String hint, StringArray items) {
        addAndMakeVisible(b);
        b.setBounds(bounds);
        b.setName(name);
        b.setTitle(name);
        b.setTooltip(hint);
        b.setColour(ComboBox::backgroundColourId, ink);
        b.setColour(ComboBox::outlineColourId, rim);
        b.addItemList(items, 1);
    };
    auto slider = [&](Slider& s, Rectangle<int> bounds, String name, int lo, int hi, int initial,
                      String unit, String hint) {
        panel.addSlider(s, bounds, name, lo, hi, initial, unit, false, hint);
        addAndMakeVisible(s);
        s.setColour(Slider::thumbColourId, violet);
        s.setColour(Slider::trackColourId, violet.darker(0.25f));
    };
    for (int t = 0; t < 4; ++t) {
        const String track = trackNames[t];
        const int y = rowY(t);
        const String levelName = track + " Crunch level steps";
        combo(levelSteps[t], {levelX, y, levelW, 32}, levelName,
              levelName + ". 8 bit (127 steps each sign), 4 bit (7 steps each sign) or 16 stepped magnitudes 3 dB apart.",
              {"8 bit", "4 bit", "16 steps"});
        levelSteps[t].onChange = [this, t] {
            const int id = levelSteps[t].getSelectedId();
            if (id >= 1) engine.tracks[t].crunch.set(fx::Crunch::levelSteps, id - 1);
        };
        const String rateName = track + " Crunch rate";
        combo(rate[t], {rateX, y, rateW, 32}, rateName,
              rateName + ". Full picks the device rate, otherwise a fixed stepped sample rate.",
              {"Full", "50066 Hz", "25033 Hz", "15700 Hz", "12517 Hz", "6258 Hz"});
        rate[t].onChange = [this, t] {
            const int id = rate[t].getSelectedId();
            if (id >= 1) engine.tracks[t].crunch.set(fx::Crunch::rate, id - 1);
        };
        auto paramHint = [&](const String& label, const String& more) {
            return track + " Crunch " + label + more;
        };
        slider(push[t], {pushX, y, pushW, 32}, track + " Crunch push", 0, 24, 0, " dB",
               paramHint("push", ", 0 to 24 dB: boost into the sampler before clamping to full scale. Double-click to reset to 0 dB."));
        slider(low[t], {lowX, y, lowW, 32}, track + " Crunch low", -12, 12, 0, " dB",
               paramHint("low", ", -12 to +12 dB: low shelf at 240 Hz. Double-click to reset to 0 dB."));
        slider(high[t], {highX, y, highW, 32}, track + " Crunch high", -12, 12, 0, " dB",
               paramHint("high", ", -12 to +12 dB: high shelf at 2700 Hz. Double-click to reset to 0 dB."));
        button(filter[t], {filterX, y, filterW, 32}, mint, "On", track + " Crunch filter",
               track + " Crunch output filter, a one-pole low-pass at 7 kHz. Click to turn it off or on.");
        filter[t].setClickingTogglesState(true);
        filter[t].onClick = [this, t] {
            engine.tracks[t].crunch.set(fx::Crunch::filter, filter[t].getToggleState() ? 1 : 0);
        };
        slider(mix[t], {mixX, y, mixW, 32}, track + " Crunch mix", 0, 100, 0, "%",
               track + " Crunch mix, 0 to 100%: blend the Crunch track insert before the fader. Stems include Crunch. Double-click to reset to 0%.");
        push[t].onValueChange = [this, t] {
            engine.tracks[t].crunch.set(fx::Crunch::push, roundToInt(push[t].getValue()));
        };
        low[t].onValueChange = [this, t] {
            engine.tracks[t].crunch.set(fx::Crunch::low, roundToInt(low[t].getValue()));
        };
        high[t].onValueChange = [this, t] {
            engine.tracks[t].crunch.set(fx::Crunch::high, roundToInt(high[t].getValue()));
        };
        mix[t].onValueChange = [this, t] {
            engine.tracks[t].crunch.set(fx::Crunch::mix, roundToInt(mix[t].getValue()));
        };
    }
    button(back, {836, 8, 68, 28}, amber, "Back", "Chip Back",
           "Return to the step editor (Esc or C).");
    back.onClick = [this] { panel.showChip(false); };
    sync();
}

void ChipView::readTrack(int track, bool force) {
    const auto settings = engine.tracks[track].crunch.read();
    auto active = [](Slider& s) {
        if (s.isMouseButtonDown()) return true;
        auto* focused = Component::getCurrentlyFocusedComponent();
        return focused && s.isParentOf(focused) && dynamic_cast<TextEditor*>(focused) != nullptr;
    };
    const int stepId = settings.values[size_t(fx::Crunch::levelSteps)] + 1;
    if (force || (!levelSteps[track].isPopupActive()
                  && levelSteps[track].getSelectedId() != stepId))
        levelSteps[track].setSelectedId(stepId, dontSendNotification);
    const int rateId = settings.values[size_t(fx::Crunch::rate)] + 1;
    if (force || (!rate[track].isPopupActive() && rate[track].getSelectedId() != rateId))
        rate[track].setSelectedId(rateId, dontSendNotification);
    const int values[4]{
        settings.values[size_t(fx::Crunch::push)],
        settings.values[size_t(fx::Crunch::low)],
        settings.values[size_t(fx::Crunch::high)],
        settings.values[size_t(fx::Crunch::mix)],
    };
    Slider* sliders[4]{&push[track], &low[track], &high[track], &mix[track]};
    for (int k = 0; k < 4; ++k)
        if ((force && !active(*sliders[k])) || (!active(*sliders[k])
                                               && roundToInt(sliders[k]->getValue()) != values[k]))
            sliders[k]->setValue(values[k], dontSendNotification);
    const bool on = settings.values[size_t(fx::Crunch::filter)] != 0;
    if (filter[track].getToggleState() != on)
        filter[track].setToggleState(on, dontSendNotification);
    filter[track].setButtonText(on ? "On" : "Off");
    const String state = String(trackNames[track]) + " Crunch filter, " + (on ? "on" : "off")
                         + ". One-pole low-pass at 7 kHz. Click to toggle.";
    filter[track].setTooltip(state);
}

void ChipView::sync() {
    for (int t = 0; t < 4; ++t) readTrack(t, true);
    repaint();
}

void ChipView::poll() {
    for (int t = 0; t < 4; ++t) readTrack(t, false);
}

void ChipView::paint(Graphics& g) {
    g.fillAll(ink);
    auto label = [&](const String& text, int x, int y, int w, int h, Colour colour, float size,
                     Justification align = Justification::centredLeft) {
        g.setColour(colour);
        g.setFont(FontOptions(size, Font::bold));
        g.drawText(text, x, y, w, h, align);
    };
    label("CHIP  /  CRUNCH", 18, 8, 300, 26, mint, 18.f);
    label("TRACK", nameX, 42, nameW, 18, dim, 12.f);
    label("LEVEL STEPS", levelX, 42, levelW, 18, dim, 12.f, Justification::centred);
    label("RATE", rateX, 42, rateW, 18, dim, 12.f, Justification::centred);
    label("PUSH", pushX, 42, pushW, 18, dim, 12.f, Justification::centred);
    label("LOW", lowX, 42, lowW, 18, dim, 12.f, Justification::centred);
    label("HIGH", highX, 42, highW, 18, dim, 12.f, Justification::centred);
    label("FILTER", filterX, 42, filterW, 18, dim, 12.f, Justification::centred);
    label("MIX", mixX, 42, mixW, 18, dim, 12.f, Justification::centred);
    for (int t = 0; t < 4; ++t) {
        const int y = bandY(t);
        g.setColour(graphite);
        g.fillRoundedRectangle(14.f, float(y), 892.f, 50.f, 8.f);
        g.setColour(rim);
        g.drawRoundedRectangle(14.5f, float(y) + 0.5f, 891.f, 49.f, 8.f, 1.f);
        label(trackNames[t], nameX, rowY(t), nameW, 32, bright, 15.f);
    }
    label("Mix 0 skips Crunch. Push, tone, filter and mix smooth over 5 ms.",
          18, 448, 884, 24, dim, 14.f);
}

void Panel::showChip(bool visible) {
    if (!chip || visible == chip->isVisible()) return;
    if (visible) {
        showRoll(false);
        showSampler(false);
        showPlaying(false);
        showSound(false);
        showLive(false);
        showTimeline(false);
        showEffects(false);
    }
    chip->setVisible(visible);
    coverEditor(visible);
    chipButton.setToggleState(visible, dontSendNotification);
    if (visible) {
        chip->toFront(false);
        chipButton.toFront(false);
        chip->sync();
        chip->focusEditor();
    } else refreshEditor();
    repaint();
}
}
