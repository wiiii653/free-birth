#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>

namespace fb::ui {
inline const juce::Colour base{0xff121417}, surface{0xff202328}, rim{0xff373b42}, ink{0xff090c0e},
    bright{0xfff0f3f5}, dim{0xffa9b1bd}, mint{0xff63ebc1}, amber{0xffffb24f},
    lilac{0xffb7a4ff}, violet{0xffb7a4ff}, keyFill{0xff343941};

inline void focus(juce::Component& c) {
    if (c.isShowing() || c.isOnDesktop()) c.grabKeyboardFocus();
}

inline int columnX(int i) { return 116 + 50 * i + 6 * (i / 4); }

inline juce::String noteName(int n) {
    return juce::MidiMessage::getMidiNoteName(n, true, true, 4);
}

inline juce::String trackName(int track) {
    static constexpr const char* names[]{"Acid A", "Acid B", "Drum 08", "Drum 09"};
    return names[size_t(std::clamp(track, 0, 3))];
}

using TextHook = void (*)(const juce::String&, juce::Rectangle<int>, bool fitted);
inline TextHook& textHook() {
    static TextHook hook = nullptr;
    return hook;
}
inline void noteText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, bool fitted) {
    juce::ignoreUnused(g);
    if (auto hook = textHook()) hook(text, area, fitted);
}
inline void drawText(juce::Graphics& g, const juce::String& text, int x, int y, int w, int h,
                     juce::Justification align = juce::Justification::centredLeft) {
    noteText(g, text, {x, y, w, h}, false);
    g.drawText(text, x, y, w, h, align);
}
inline void drawText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                     juce::Justification align) {
    noteText(g, text, area, false);
    g.drawText(text, area, align);
}
inline void drawFittedText(juce::Graphics& g, const juce::String& text, int x, int y, int w, int h,
                           juce::Justification align, int lines = 1, float minimumScale = 0.8f) {
    noteText(g, text, {x, y, w, h}, true);
    g.drawFittedText(text, x, y, w, h, align, lines, minimumScale);
}

inline void label(juce::Graphics& g, juce::String text, int x, int y, int w, int h, float size,
                  juce::Colour colour, juce::Justification align = juce::Justification::centredLeft) {
    g.setColour(colour);
    g.setFont(juce::FontOptions(size, juce::Font::bold));
    drawText(g, text, x, y, w, h, align);
}

inline void showLicense() {
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
        "FreeBirth " FREEBIRTH_VERSION,
        "Copyright (c) 2026 Ognjen. Original FreeBirth source is MIT licensed.\n\n"
        "This application includes JUCE and is distributed under GNU AGPL version 3, "
        "without warranty. You may redistribute and modify it under those terms. "
        "See AGPL-3.0.txt, NOTICE.md and the source directory in the download.\n\n"
        "https://github.com/wiiii653/free-birth");
}

inline void box(juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour fill,
                juce::Colour stroke, float corner = 10) {
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, corner);
    g.setColour(stroke);
    g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1);
}

struct Style final : juce::LookAndFeel_V4 {
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float,
                          juce::Slider&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
};

inline void Style::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& colour,
                                        bool hover, bool down) {
    const auto fill = down ? colour.darker(0.2f) : hover ? colour.brighter(0.13f) : colour;
    box(g, b.getLocalBounds().toFloat().reduced(1), fill,
        b.hasKeyboardFocus(true) ? bright : fill.brighter(0.12f), 6);
}

inline void Style::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const auto text = b.getButtonText();
    if (b.getName() == "Side panel") {
        const bool exporting = b.getProperties()["exportProgress"].toString().isNotEmpty();
        const auto progress = b.getProperties()["exportProgress"].toString();
        const auto textColour = b.getToggleState() ? ink : bright;
        if (exporting) {
            label(g, text, 0, 2, b.getWidth(), 17, 12.f, textColour, juce::Justification::centred);
            label(g, progress, 0, 17, b.getWidth(), 15, 12.f, amber, juce::Justification::centred);
        } else {
            label(g, text, 0, 0, b.getWidth(), b.getHeight(), 12.f, textColour,
                  juce::Justification::centred);
        }
        if (bool(b.getProperties()["unsavedDot"])) {
            g.setColour(amber);
            g.fillEllipse(float(b.getWidth() - 10), 4.f, 5.f, 5.f);
        }
        return;
    }
    if (b.getName() == "Scene range") {
        const auto playing = b.getProperties()["playing"].toString();
        if (playing.isEmpty()) {
            g.setColour(b.isEnabled() ? bright : dim);
            g.setFont(juce::FontOptions(12.f, juce::Font::bold));
            drawFittedText(g, text, 4, 0, b.getWidth() - 8, b.getHeight(), juce::Justification::centred, 1, 0.8f);
        } else {
            g.setColour(bright);
            g.setFont(juce::FontOptions(12.f, juce::Font::bold));
            drawFittedText(g, text, 1, 1, b.getWidth() - 2, 15, juce::Justification::centred, 1, 0.8f);
            g.setColour(amber);
            g.setFont(juce::FontOptions(12.f, juce::Font::bold));
            drawFittedText(g, playing, 1, 15, b.getWidth() - 2, 16, juce::Justification::centred, 1, 0.8f);
        }
        return;
    }
    if (b.getName() == "Lock selector") {
        g.setColour(b.isEnabled() ? bright : dim);
        g.setFont(juce::FontOptions(12.f, juce::Font::bold));
        drawText(g, text, 0, 0, b.getWidth(), b.getHeight(), juce::Justification::centred);
        if (bool(b.getProperties()["hiddenLock"])) {
            g.setColour(lilac);
            g.fillEllipse(float(b.getWidth() - 9), 3.f, 5.f, 5.f);
        }
        return;
    }
    if (b.getName() == "Mixer view") {
        g.setColour(b.getToggleState() ? ink : b.isEnabled() ? bright : dim);
        g.setFont(juce::FontOptions(15.f, juce::Font::bold));
        drawText(g, text, 0, 0, b.getWidth(), b.getHeight(), juce::Justification::centred);
        if (bool(b.getProperties()["sendDot"])) {
            g.setColour(lilac);
            g.fillEllipse(float(b.getWidth() - 10), 4.f, 5.f, 5.f);
        }
        return;
    }
    const bool compact = bool(b.getProperties()["compactText"]);
    const bool isPlay = text == "Play";
    const bool icon = isPlay || text == "Stop";
    const auto colour = isPlay || b.getToggleState() ? ink : b.isEnabled() ? bright : dim;
    const float x = b.getWidth() * 0.5f - (compact ? 24 : 32), y = b.getHeight() * 0.5f;
    g.setColour(colour);
    if (isPlay) {
        juce::Path p;
        if (compact) p.addTriangle(x, y - 5, x + 9, y, x, y + 5);
        else p.addTriangle(x, y - 7, x + 12, y, x, y + 7);
        g.fillPath(p);
    } else if (icon) {
        if (compact) g.fillRoundedRectangle(x, y - 5, 10, 10, 1.5f);
        else g.fillRoundedRectangle(x, y - 6, 12, 12, 1.5f);
    }
    label(g, text, icon ? (compact ? 13 : 20) : 0, 0,
          b.getWidth() - (icon ? (compact ? 13 : 20) : 0), b.getHeight(),
          icon ? (compact ? 12.f : 18.f) : (compact ? 12.f : 15.f), colour,
          juce::Justification::centred);
}

inline juce::Font Style::getComboBoxFont(juce::ComboBox& box) {
    auto font = juce::LookAndFeel_V4::getComboBoxFont(box);
    if (box.getName() != "Duration in 4/4 bars") return font;
    const auto text = box.getText();
    if (text.isEmpty()) return font;
    const float available = float(std::max(1, box.getWidth() - 30));
    const float width = juce::GlyphArrangement::getStringWidth(font, text);
    if (width <= available * 1.17f) return font;
    return font.withHeight(std::max(12.f, font.getHeight() * available / width));
}

inline void Style::drawLabel(juce::Graphics& g, juce::Label& l) {
    noteText(g, l.getText(), l.getBounds(), false);
    juce::LookAndFeel_V4::drawLabel(g, l);
}

inline juce::Label* Style::createSliderTextBox(juce::Slider& s) {
    auto* l = juce::LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(juce::FontOptions(s.getName() == "Tempo" ? 23.f : 15.f, juce::Font::bold));
    // Fonts differ in width between systems. Leave the text all the room there is.
    l->setBorderSize({1, 1, 1, 1});
    return l;
}

inline void Style::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h,
                                    float position, float start, float end, juce::Slider& slider) {
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, radius = std::min(w, h) * 0.5f - 5;
    const float angle = start + position * (end - start);
    auto arc = [&](float finish, juce::Colour colour) {
        juce::Path path;
        path.addCentredArc(cx, cy, radius, radius, 0, start, finish, true);
        g.setColour(colour);
        g.strokePath(path, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc(end, ink);
    arc(angle, slider.isEnabled() ? slider.findColour(juce::Slider::thumbColourId) : rim);
    const auto face = juce::Rectangle<float>(cx - radius, cy - radius, 2 * radius, 2 * radius).reduced(5);
    g.setGradientFill(juce::ColourGradient(juce::Colour{0xff454b55}, cx, face.getY(), base,
                                           cx, face.getBottom(), false));
    g.fillEllipse(face);
    g.setColour(slider.hasKeyboardFocus(true) ? bright : rim);
    g.drawEllipse(face, 1);
    g.setColour(bright);
    const auto centre = face.getCentre();
    g.drawLine({centre.getPointOnCircumference(radius * 0.32f, angle),
                centre.getPointOnCircumference(radius - 7, angle)}, 2.5f);
}

inline void addButton(Style& style, juce::Component& parent, juce::TextButton& b,
                      juce::Rectangle<int> bounds, juce::Colour on, juce::Colour fill = keyFill) {
    parent.addAndMakeVisible(b);
    b.setLookAndFeel(&style);
    b.setBounds(bounds);
    b.setColour(juce::TextButton::buttonColourId, fill);
    b.setColour(juce::TextButton::buttonOnColourId, on);
    b.setWantsKeyboardFocus(true);
}

inline void addSlider(Style& style, juce::Component& parent, juce::Slider& s,
                      juce::Rectangle<int> bounds, const juce::String& name,
                      int low, int high, int initial, const juce::String& unit,
                      bool rotary = false, const juce::String& tooltipText = {}) {
    parent.addAndMakeVisible(s);
    s.setName(name);
    s.setTitle(name);
    s.setTooltip(tooltipText.isNotEmpty() ? tooltipText
        : name + "   " + juce::String(low) + " to " + juce::String(high) + unit
          + ". Type a value or double-click the control to reset.");
    s.setLookAndFeel(&style);
    s.setSliderStyle(rotary ? juce::Slider::RotaryHorizontalVerticalDrag : juce::Slider::LinearHorizontal);
    s.setWantsKeyboardFocus(true);
    s.setColour(juce::Slider::thumbColourId, mint);
    s.setColour(juce::Slider::trackColourId, mint.darker(0.2f));
    s.setColour(juce::Slider::backgroundColourId, ink);
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour(juce::Slider::textBoxTextColourId, bright);
    s.setRange(low, high, 1);
    s.setTextBoxStyle(rotary ? juce::Slider::TextBoxBelow : juce::Slider::TextBoxRight,
                      false, rotary ? 90 : unit.isEmpty() ? 52 : 64, 26);
    s.setTextValueSuffix(unit);
    s.setDoubleClickReturnValue(true, initial);
    s.setValue(initial, juce::dontSendNotification);
    s.setBounds(bounds);
}
}
