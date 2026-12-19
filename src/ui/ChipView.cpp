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
constexpr int chipOnX = 80, chipOnW = 50, chipWaveX = 134, chipWaveW = 120,
              chipClockX = 258, chipClockW = 86, chipVolumeX = 348, chipVolumeW = 92,
              chipFadeX = 444, chipFadeW = 108, chipArpX = 556, chipArpW = 104,
              chipSpeedX = 664, chipSpeedW = 104, chipFilterX = 772, chipFilterW = 62;
constexpr int chipRowY(int synth) { return synth == 0 ? 324 : 376; }
constexpr int chipBandY(int synth) { return synth == 0 ? 318 : 370; }
}

ChipView::ChipView(Panel& parent) : panel(parent), engine(parent.engine()) {
    setTitle("Chip");
    setOpaque(true);
    for (auto& toggle : filter) toggle.setToggleable(true);
    for (auto& toggle : chipOn) toggle.setToggleable(true);
    for (auto& toggle : chipFilter) toggle.setToggleable(true);
    auto button = [&](ui::Button& b, Rectangle<int> bounds, Colour c, String text,
                      String name, String hint) {
        ui::addButton(panel.style(), *this, b, bounds, c);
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
        ui::addSlider(panel.style(), *this, s, bounds, name, lo, hi, initial, unit, false, hint);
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
    const char* synthNames[]{"Acid A", "Acid B"};
    for (int synth = 0; synth < 2; ++synth) {
        const String prefix = String(synthNames[synth]) + " chip ";
        const int y = chipRowY(synth);
        button(chipOn[synth], {chipOnX, y, chipOnW, 30}, mint, "On", prefix + "on",
               prefix + "source on or off. Off keeps the normal saw and pulse voice. Click to toggle; a change waits for the next note.");
        chipOn[synth].setClickingTogglesState(true);
        chipOn[synth].onClick = [this, synth] {
            engine.bass[synth].chip.set(chip::on, chipOn[synth].getToggleState() ? 1 : 0);
            panel.synthVoice().refreshChipNotice();
        };
        combo(chipWave[synth], {chipWaveX, y, chipWaveW, 30}, prefix + "wave",
              prefix + "wave: square, 25% or 12.5% pulse, 15- or 31-step grit, 17-bit noise, buzz saw or buzz triangle.",
              {"Square", "Pulse 25%", "Pulse 12.5%", "Grit short", "Grit long", "Noise", "Buzz saw", "Buzz tri"});
        chipWave[synth].onChange = [this, synth] {
            const int id = chipWave[synth].getSelectedId();
            if (id >= 1) engine.bass[synth].chip.set(chip::wave, id - 1);
        };
        combo(chipClock[synth], {chipClockX, y, chipClockW, 30}, prefix + "clock",
              prefix + "divider clock: fine or coarse, snapped to an integer divider.",
              {"Fine", "Coarse"});
        chipClock[synth].onChange = [this, synth] {
            const int id = chipClock[synth].getSelectedId();
            if (id >= 1) engine.bass[synth].chip.set(chip::clock, id - 1);
        };
        combo(chipVolume[synth], {chipVolumeX, y, chipVolumeW, 30}, prefix + "volume",
              prefix + "volume: smooth envelope or 15 levels 3 dB apart held for one 20 ms frame.",
              {"Smooth", "Stepped"});
        chipVolume[synth].onChange = [this, synth] {
            const int id = chipVolume[synth].getSelectedId();
            if (id >= 1) engine.bass[synth].chip.set(chip::volume, id - 1);
        };
        slider(chipFade[synth], {chipFadeX, y, chipFadeW, 30}, prefix + "fade", 0, 100, 0, "%",
               prefix + "fade, 0 to 100%: how far the Decay envelope pulls volume down while the gate is held. Double-click to reset to 0%.");
        chipFade[synth].onValueChange = [this, synth] {
            engine.bass[synth].chip.set(chip::fade, roundToInt(chipFade[synth].getValue()));
        };
        combo(chipArp[synth], {chipArpX, y, chipArpW, 30}, prefix + "arp",
              prefix + "arpeggio: off, octave, minor, major, fourth, seventh; chord in Poly plays held notes in turn on one voice, and equals off in Mono.",
              {"Off", "Octave", "Minor", "Major", "Fourth", "Seventh", "Chord"});
        chipArp[synth].onChange = [this, synth] {
            const int id = chipArp[synth].getSelectedId();
            if (id >= 1) engine.bass[synth].chip.set(chip::arp, id - 1);
        };
        slider(chipSpeed[synth], {chipSpeedX, y, chipSpeedW, 30}, prefix + "speed", 1, 6, 1, "",
               prefix + "speed, 1 to 6 twenty-millisecond frames per arpeggio note. Double-click to reset to 1 frame.");
        chipSpeed[synth].textFromValueFunction = [](double value) {
            return String(roundToInt(value)) + (roundToInt(value) == 1 ? " frame" : " frames");
        };
        chipSpeed[synth].setTextBoxStyle(Slider::TextBoxRight, false, 60, 26);
        chipSpeed[synth].updateText();
        chipSpeed[synth].onValueChange = [this, synth] {
            engine.bass[synth].chip.set(chip::speed, roundToInt(chipSpeed[synth].getValue()));
        };
        button(chipFilter[synth], {chipFilterX, y, chipFilterW, 30}, mint, "Off", prefix + "filter",
               prefix + "filter. Off skips Drive, the low-pass, Sub, Saw II and the filter LFO; On runs the chip through them.");
        chipFilter[synth].setClickingTogglesState(true);
        chipFilter[synth].onClick = [this, synth] {
            engine.bass[synth].chip.set(chip::filter, chipFilter[synth].getToggleState() ? 1 : 0);
            panel.synthVoice().refreshChipNotice();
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

void ChipView::readChip(int synth, bool force) {
    const auto settings = engine.bass[synth].chip.read();
    auto combo = [&](ComboBox& box, int value) {
        const int id = value + 1;
        if (force || (!box.isPopupActive() && box.getSelectedId() != id))
            box.setSelectedId(id, dontSendNotification);
    };
    combo(chipWave[synth], settings.values[chip::wave]);
    combo(chipClock[synth], settings.values[chip::clock]);
    combo(chipVolume[synth], settings.values[chip::volume]);
    combo(chipArp[synth], settings.values[chip::arp]);
    auto sliderActive = [](Slider& s) {
        if (s.isMouseButtonDown()) return true;
        auto* focused = Component::getCurrentlyFocusedComponent();
        return focused && s.isParentOf(focused) && dynamic_cast<TextEditor*>(focused) != nullptr;
    };
    Slider* sliders[2]{&chipFade[synth], &chipSpeed[synth]};
    const int values[2]{settings.values[chip::fade], settings.values[chip::speed]};
    for (int k = 0; k < 2; ++k)
        if ((force && !sliderActive(*sliders[k]))
            || (!sliderActive(*sliders[k]) && roundToInt(sliders[k]->getValue()) != values[k]))
            sliders[k]->setValue(values[k], dontSendNotification);
    const bool on = settings.values[chip::on] != 0;
    if (chipOn[synth].getToggleState() != on)
        chipOn[synth].setToggleState(on, dontSendNotification);
    chipOn[synth].setButtonText(on ? "On" : "Off");
    const bool filtered = settings.values[chip::filter] != 0;
    if (chipFilter[synth].getToggleState() != filtered)
        chipFilter[synth].setToggleState(filtered, dontSendNotification);
    chipFilter[synth].setButtonText(filtered ? "On" : "Off");
}

void ChipView::sync() {
    for (int t = 0; t < 4; ++t) readTrack(t, true);
    for (int s = 0; s < 2; ++s) readChip(s, true);
    panel.repaint();
    if (isVisible()) panel.synthVoice().refreshChipNotice();
    repaint();
}

void ChipView::poll() {
    for (int t = 0; t < 4; ++t) readTrack(t, false);
    for (int s = 0; s < 2; ++s) readChip(s, false);
}

void ChipView::paint(Graphics& g) {
    g.fillAll(ink);
    auto label = [&](const String& text, int x, int y, int w, int h, Colour colour, float size,
                     Justification align = Justification::centredLeft) {
        g.setColour(colour);
        g.setFont(FontOptions(size, Font::bold));
        ui::drawText(g, text, x, y, w, h, align);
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
    label("CHIP  /  VOICE  ACID A + B", 18, 284, 360, 20, mint, 14.f);
    label("ON", chipOnX, 305, chipOnW, 15, dim, 12.f, Justification::centred);
    label("WAVE", chipWaveX, 305, chipWaveW, 15, dim, 12.f, Justification::centred);
    label("CLOCK", chipClockX, 305, chipClockW, 15, dim, 12.f, Justification::centred);
    label("VOLUME", chipVolumeX, 305, chipVolumeW, 15, dim, 12.f, Justification::centred);
    label("FADE", chipFadeX, 305, chipFadeW, 15, dim, 12.f, Justification::centred);
    label("ARP", chipArpX, 305, chipArpW, 15, dim, 12.f, Justification::centred);
    label("SPEED", chipSpeedX, 305, chipSpeedW, 15, dim, 12.f, Justification::centred);
    label("FILTER", chipFilterX, 305, chipFilterW, 15, dim, 12.f, Justification::centred);
    for (int s = 0; s < 2; ++s) {
        const int y = chipBandY(s);
        g.setColour(graphite);
        g.fillRoundedRectangle(14.f, float(y), 892.f, 44.f, 8.f);
        g.setColour(rim);
        g.drawRoundedRectangle(14.5f, float(y) + 0.5f, 891.f, 43.f, 8.f, 1.f);
        label(trackNames[s], nameX, chipRowY(s), 58, 30, bright, 14.f);
    }
    label("Crunch Mix 0 skips Crunch. Push, tone, filter and mix smooth over 5 ms.",
          18, 420, 884, 20, dim, 13.f);
    label("Chip runs on a 20 ms frame. Cutoff, Resonance, Env mod and Drive are ignored while Filter is Off.",
          18, 444, 884, 20, amber, 13.f);
}

Component& ChipView::anchor() { return filter[size_t(panel.trackIndex())]; }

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
    if (visible) startView(*chip);
    if (visible) placeChipButton();
    coverEditor(visible);
    if (!visible) endView(*chip, trackControlsUi->chip());
    chip->setVisible(visible);
    trackControlsUi->setChipActive(visible);
    if (visible) {
        chip->toFront(false);
        trackControlsUi->chip().toFront(false);
        raiseSidePanel();
        chip->sync();
    } else {
        trackControlsUi->dockChip();
        refreshEditor();
    }
    footerPanel().setHint(visible ? "Crunch shapes each track before its fader. Stems include it. C or Esc returns to steps." : String());
    viewChanged(*chip, visible, &trackControlsUi->chip());
    repaint();
}
}
