#include "Panel.h"
#include <iterator>

namespace fb {
using namespace juce;
namespace {
const Colour mint{0xff63ebc1}, violet{0xffb7a4ff}, amber{0xffffb24f}, dim{0xffbac4cd},
             graphite{0xff202328}, rim{0xff414853}, ink{0xff101316};
constexpr fx::bus::Patch chains[]{
    fx::bus::defaults,
    {8, 52, 23, 5, 28, 17, -15, 2, 24, 180, 2, 60, 0},
    {4, 76, 11, 9, 74, 82, -16, 3, 32, 215, 2, 46, 0},
    {17, 74, 38, 17, 36, 16, -19, 6, 8, 96, 4, 74, 1},
    {12, 62, 31, 4, 55, 39, -21, 4, 12, 165, 3, 68, 2}
};

void tenths(Slider& s) {
    s.textFromValueFunction = [](double x) { return String(x / 10, 1); };
    s.valueFromTextFunction = [](const String& value) { return value.getDoubleValue() * 10; };
    s.setTooltip(s.getName() + " in Hz. Type a frequency or double-click to reset.");
    s.updateText();
}
}

StringArray SoundView::presets() {
    return {"Acid A", "Acid B", "Deep pulse", "Bright wire", "Sub cellar", "Twin saw", "Needle",
            "Slow tide", "Square lead", "Thin pulse", "Chord ladder", "Grit bass", "Buzz bass",
            "Noise sweep"};
}

void Panel::showSound(bool visible) {
    if (!sound || visible == sound->isVisible()) return;
    if (visible) {
        showEffects(false);
        showChip(false);
        if (isKit()) selectTrack(0, true);
    }
    if (visible) startView(*sound);
    coverEditor(visible);
    if (!visible) endView(*sound, footerUi->soundOpener());
    sound->setVisible(visible);
    if (visible) {
        sound->toFront(false);
        raiseSidePanel();
        sound->sync();
    } else refreshEditor();
    footerPanel().setSoundActive(visible);
    footerPanel().setHint(visible ? "Raise the mix for each effect to hear it. Pulse width needs Pulse. V returns to steps." : String());
    viewChanged(*sound, visible, &footerUi->soundOpener());
    repaint();
}

SoundView::SoundView(Panel& parent) : panel(parent), engine(parent.engine()) {
    setTitle("Sound");
    setOpaque(true);
    for (auto& choice : voices) choice.setChoice();
    for (auto& choice : waves) choice.setChoice();
    bypass.setToggleable(true);
    auto button = [&](TextButton& b, int x, int y, int w, Colour c, String text, String hint) {
        ui::addButton(panel.style(), *this, b, {x, y, w, 32}, c);
        addAndMakeVisible(b);
        b.setButtonText(text);
        b.setTitle(text);
        b.setTooltip(hint);
    };
    auto combo = [&](ComboBox& b, int y, String hint, StringArray items) {
        addAndMakeVisible(b);
        b.setBounds(17, y, 176, 31);
        b.setTitle(hint);
        b.setTooltip(hint);
        b.setTextWhenNothingSelected(hint);
        b.setColour(ComboBox::backgroundColourId, ink);
        b.setColour(ComboBox::outlineColourId, rim);
        b.addItemList(items, 1);
    };
    auto knob = [&](Slider& s, int i, int y, const auto& spec, Colour c) {
        ui::addSlider(panel.style(), *this, s, {211 + 116 * i, y, 108, 108}, spec.name,
                        spec.low, spec.high, spec.initial, spec.unit, true);
        s.setColour(Slider::thumbColourId, c);
        addAndMakeVisible(s);
    };
    for (int i = 0; i < 2; ++i) {
        button(voices[i], 16 + i * 90, 38, 87, mint, i ? "Acid B" : "Acid A", i ? "Edit Acid B" : "Edit Acid A");
        voices[i].onClick = [this, i] { panel.selectTrack(i); };
        button(waves[i], 16 + i * 90, 75, 87, mint, i ? "Pulse" : "Saw", i ? "Use pulse and enable width" : "Use sawtooth");
        waves[i].onClick = [this, i] {
            if (panel.isKit()) return;
            panel.bass().synth.set(acid::square, i);
            panel.syncVoice();
            sync();
        };
    }
    combo(patches, 114, "Voice preset...", presets());
    patches.onChange = [this] {
        if (patches.getSelectedId() < 1) return;
        preset(engine, panel.trackIndex(), patches.getSelectedId() - 1);
        panel.syncVoice();
        sync();
    };
    for (int i = 0; i < int(layer.size()); ++i) {
        const auto id = acid::Param(acid::sub + i);
        auto& control = layer[i];
        knob(control, i, 35, acid::ranges[id], mint);
        if (id == acid::lfoRate) tenths(control);
        control.onValueChange = [this, id, i] {
            if (panel.isKit()) return;
            panel.bass().synth.set(id, roundToInt(layer[i].getValue()));
            if (id == acid::width) panel.syncVoice();
        };
    }
    combo(mode, 203, "Distortion curve", {"Soft saturation", "Hard clip", "Wavefold"});
    mode.onChange = [this] { engine.effects.sound.set(fx::bus::shape, mode.getSelectedId() - 1); };
    combo(character, 241, "Master preset...", {"Clean", "Warm glue", "Wide drift", "Redline", "Folded glass"});
    character.setTooltip("Replace the distortion, chorus and compressor settings. Clean resets these three processors.");
    character.onChange = [this] {
        const int index = character.getSelectedId() - 1;
        if (index < 0 || index >= int(std::size(chains))) return;
        engine.effects.sound.apply(chains[index]);
        sync();
    };
    button(bypass, 16, 278, 178, amber, "Bypass FX", "Bypass the entire master effects rack, including EQ, delay and reverb.");
    bypass.onClick = [this] {
        engine.effects.bypass.store(!engine.effects.bypass.load());
        panel.performancePanel().syncKnobs();
        sync();
    };
    for (int i = 0; i < int(bus.size()); ++i) {
        auto& control = bus[i];
        knob(control, i % 6, i < 6 ? 199 : 364, fx::bus::specs[i], i < 3 || i >= 6 ? amber : violet);
        if (i == fx::bus::rate) tenths(control);
        if (i < 2) control.setTooltip("Set Dirt mix above zero to hear distortion gain and tone.");
        if (i == fx::bus::mix) control.setTooltip("Blend the compressed signal with the dry mix. Zero bypasses compression.");
        if (i == fx::bus::attack || i == fx::bus::release)
            control.setSkewFactorFromMidPoint(fx::bus::specs[i].initial);
        control.onValueChange = [this, i] {
            engine.effects.sound.set(fx::bus::Param(i), roundToInt(bus[i].getValue()));
        };
    }
    button(undo, 16, 439, 87, amber, "Undo", "Undo the last sound, mix or song edit");
    button(redo, 106, 439, 87, amber, "Redo", "Redo a sound, mix or song edit");
    undo.onClick = [this] { panel.timelinePanel().history(false); };
    redo.onClick = [this] { panel.timelinePanel().history(true); };
    addAndMakeVisible(reduction);
    reduction.setBounds(12, 386, 184, 30);
    reduction.setColour(Label::textColourId, amber);
    reduction.setFont(FontOptions(16.f, Font::bold));
    reduction.setAccessible(false);
}

Component& SoundView::anchor() { return voices[panel.trackIndex() == 1 ? 1 : 0]; }

void SoundView::sync() {
    if (!isVisible() || panel.isKit()) return;
    const auto patch = panel.bass().synth.read();
    for (int i = 0; i < 2; ++i) {
        voices[i].setTitle(ui::trackName(i) + " sound track");
        voices[i].setToggleState(i == panel.trackIndex(), dontSendNotification);
        waves[i].setToggleState(patch[acid::square] == i, dontSendNotification);
    }
    for (int i = 0; i < int(layer.size()); ++i) {
        layer[i].setValue(patch[i + acid::sub], dontSendNotification);
        layer[i].setTitle(voices[panel.trackIndex()].getButtonText() + " " + layer[i].getName());
    }
    layer[acid::width - acid::sub].setEnabled(patch[acid::square] != 0);
    const auto controls = engine.effects.sound.read();
    for (int i = 0; i < int(bus.size()); ++i) bus[i].setValue(controls[i], dontSendNotification);
    mode.setSelectedId(controls[fx::bus::shape] + 1, dontSendNotification);
    character.setSelectedId(0, dontSendNotification);
    patches.setSelectedId(0, dontSendNotification);
    bypass.setToggleState(engine.effects.bypass.load(), dontSendNotification);
    bypass.setButtonText(engine.effects.bypass.load() ? "FX bypassed" : "Bypass FX");
    poll();
}

void SoundView::poll() {
    undo.setEnabled(panel.timelinePanel().canUndo());
    redo.setEnabled(panel.timelinePanel().canRedo());
    const float db = engine.playing() ? engine.reductionDb.load() : 0;
    meter = jmax(db, meter * 0.88f);
    if (meter < 0.05f) meter = 0;
    reduction.setText(String(meter, 1) + " dB reduction", dontSendNotification);
    repaint(16, 416, 180, 16);
}

void SoundView::paint(Graphics& g) {
    g.fillAll(ink);
    for (int row = 0; row < 3; ++row) {
        g.setColour(graphite);
        g.fillRoundedRectangle(0, float(row * 164), 920, 160, 10);
        g.setColour(rim);
        g.drawVerticalLine(203, float(row * 164 + 15), float(row * 164 + 145));
    }
    auto label = [&](String s, int x, int y, Colour c) {
        g.setColour(c);
        g.setFont(FontOptions(16.f, Font::bold));
        ui::drawText(g, s, x, y, 185, 28, Justification::centredLeft);
    };
    label("VOICE LAYERS", 18, 5, mint);
    label("MASTER  /  COLOUR", 18, 169, violet);
    label("COMPRESSOR", 18, 336, amber);
    for (int i = 0; i < 6; ++i) {
        const int x = 211 + 116 * i;
        for (int row = 0; row < 3; ++row) {
            g.setColour(row == 0 ? mint : row == 1 && i >= 3 ? violet : amber);
            g.setFont(FontOptions(15.f, Font::bold));
            const auto name = row == 0 ? acid::ranges[acid::sub + i].name : fx::bus::specs[i + (row - 1) * 6].name;
            ui::drawText(g, name, x, 9 + 164 * row, 108, 24, Justification::centred);
        }
    }
    g.setColour(dim);
    g.setFont(FontOptions(14.f, Font::bold));
    ui::drawText(g, "Stereo linked", 18, 362, 176, 25, Justification::centredLeft);
    for (int i = 0; i < 22; ++i) {
        g.setColour(meter > i ? (i > 12 ? Colour{0xffff8279} : amber) : rim);
        g.fillRoundedRectangle(18.f + i * 8.f, 418, 6, 10, 1);
    }
}
}
