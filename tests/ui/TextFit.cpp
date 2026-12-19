#include "TestSupport.h"
#include "RecordingContext.h"
#include "ui/Panel.h"
#include <set>

using namespace fb;
using namespace fb::test;

namespace {
RecordingContext* recorder = nullptr;

void hook(const juce::String& text, juce::Rectangle<int> area, bool fitted) {
    if (recorder) recorder->expectText(text, area, fitted);
}

struct Window {
    TempDir folder{"textfit"};
    std::unique_ptr<Device> device = std::make_unique<Device>(false);
    std::unique_ptr<Panel> panel;
    Window() {
        panel = std::make_unique<Panel>(*device, juce::File(folder.path.string()));
        panel->setVisible(true);
    }
};

std::vector<RecordedText> render(Panel& panel, int w, int h, bool open) {
    if (panel.sidePanelAvailable()) {
        if (panel.isSidePanelOpen() != open) panel.toggleSidePanel();
    }
    const auto& layout = panel.currentLayout();
    RecordingContext ctx(w, h);
    recorder = &ctx;
    juce::Graphics g(ctx);
    g.addTransform(juce::AffineTransform::scale(layout.scale).translated(layout.offsetX, layout.offsetY));
    panel.paintEntireComponent(g, true);
    recorder = nullptr;
    return ctx.texts;
}

void closeAllViews(Panel& panel) {
    panel.showRoll(false);
    panel.showSampler(false);
    panel.showPlaying(false);
    panel.showSound(false);
    panel.showChip(false);
    panel.showLive(false);
    panel.showTimeline(false);
    panel.showEffects(false);
}
}

TEST_CASE("Every rendered text meets the readable minimum and fit") {
    ui::textHook() = &hook;
    struct Reset {
        ~Reset() { ui::textHook() = nullptr; }
    } reset;

    const std::array<std::pair<int, int>, 5> sizes{{
        {1260, 726}, {1890, 1089}, {880, 600}, {1024, 700}, {1400, 640}}};
    const std::array<int, 8> viewKeys{'P', 'B', 'R', 'V', 'C', 'L', 'T', 'F'};
    std::vector<juce::String> issues;
    int textsChecked = 0;

    for (const auto& size : sizes) {
        Window w;
        auto& panel = *w.panel;
        panel.applyLayout(ui::layoutWindow(size.first, size.second, false));
        for (int track = 0; track < 4; ++track) {
            panel.selectTrack(track);
            for (int view = -1; view < 8; ++view) {
                closeAllViews(panel);
                if (view >= 0) panel.keyPressed(juce::KeyPress(viewKeys[size_t(view)]));
                for (bool open : {false, true}) {
                    if (open && !panel.sidePanelAvailable()) continue;
                    const auto texts = render(panel, size.first, size.second, open);
                    const auto& layout = panel.currentLayout();
                    for (const auto& t : texts) {
                        ++textsChecked;
                        auto flag = [&](const juce::String& what) {
                            if (issues.size() < 80) {
                                juce::String line;
                                line << (open ? "open " : "closed ") << layout.windowWidth << "x"
                                     << layout.windowHeight << " mode " << int(layout.mode)
                                     << " track " << track << " view " << view << " "
                                     << what << " text \"" << t.text << "\" h=" << t.deviceHeight
                                     << " hs=" << t.horizontalScale << " glyphs " << t.glyphCount
                                     << "/" << t.expectedGlyphs << " clipU " << t.clipUser.toString()
                                     << " clipD " << t.clipDevice.toString() << " " << t.debug;
                                issues.push_back(line);
                            }
                        };
                        if (t.deviceHeight < 11.f - 0.02f) flag("small");
                        if (t.horizontalScale < 0.8f - 0.002f) flag("squeezed");
                        if (t.clipped && !open) flag("clipped");
                        if (t.truncated) flag("truncated");
                    }
                }
                if (panel.sidePanelAvailable() && panel.isSidePanelOpen()) panel.toggleSidePanel();
                closeAllViews(panel);
            }
        }
    }
    CHECK(textsChecked > 1000);
    juce::String joined;
    for (const auto& line : issues) joined << line << "\n";
    CHECK_MESSAGE(issues.empty(), joined.toStdString());
}

TEST_CASE("The longest and shortest slider values fit their boxes") {
    ui::textHook() = &hook;
    struct Reset {
        ~Reset() { ui::textHook() = nullptr; }
    } reset;
    Window w;
    auto& panel = *w.panel;
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    std::set<juce::String> issues;
    int sliders = 0;
    for (int track : {0, 2}) {
        panel.selectTrack(track);
        for (int view : std::array<int, 9>{0, 'P', 'B', 'R', 'V', 'C', 'L', 'T', 'F'}) {
            closeAllViews(panel);
            if (view != 0) panel.keyPressed(juce::KeyPress(view));
            for (bool open : {false, true})
                for (bool high : {false, true}) {
                    if (panel.isSidePanelOpen() != open) panel.toggleSidePanel();
                    for (auto* c : descendants(panel))
                        if (auto* s = dynamic_cast<juce::Slider*>(c)) {
                            ++sliders;
                            s->setValue(high ? s->getMaximum() : s->getMinimum(), juce::dontSendNotification);
                        }
                    for (const auto& t : render(panel, 880, 600, open)) {
                        if (t.horizontalScale >= 0.8f - 0.002f && !t.truncated) continue;
                        juce::String line;
                        line << "view " << view << " track " << track << " high " << int(high) << " \"" << t.text
                             << "\" hs=" << t.horizontalScale << " glyphs " << t.glyphCount << "/"
                             << t.expectedGlyphs << " clip " << t.clipDevice.toString();
                        issues.insert(line);
                    }
                }
        }
    }
    CHECK(sliders > 500);
    juce::String joined;
    for (const auto& line : issues) joined << line << "\n";
    CHECK_MESSAGE(issues.empty(), joined.toStdString());
}

TEST_CASE("Sends and poly modes render readable text at compact sizes") {
    ui::textHook() = &hook;
    struct Reset {
        ~Reset() { ui::textHook() = nullptr; }
    } reset;
    Window w;
    auto& panel = *w.panel;
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    panel.selectTrack(0);
    click(*textButton(panel.mixerPanel(), "Mixer view"));
    auto check = [&](bool poly) {
        if (panel.engine().bass[0].voices() == 1 && poly) panel.togglePoly();
        const auto texts = render(panel, 880, 600, false);
        for (const auto& t : texts) {
            CAPTURE(t.text.toStdString());
            CHECK(t.deviceHeight >= 11.f - 0.02f);
            CHECK(t.horizontalScale >= 0.8f - 0.002f);
            CHECK_FALSE(t.clipped);
            CHECK_FALSE(t.truncated);
        }
    };
    check(false);
    check(true);
    click(*textButton(panel.mixerPanel(), "Mixer view"));
}

TEST_CASE("Short mode keeps an audio error visible and in the Audio tooltip") {
    ui::textHook() = &hook;
    struct Reset {
        ~Reset() { ui::textHook() = nullptr; }
    } reset;
    Window w;
    auto& panel = *w.panel;
    panel.applyLayout(ui::layoutWindow(880, 600, false));
    panel.headerPanel().setStatus("Audio error: test device", false);
    auto* audio = textButton(panel.headerPanel(), "Audio !");
    REQUIRE(audio != nullptr);
    CHECK(audio->getTooltip().startsWith("Audio error: test device"));
    CHECK(audio->isVisible());
    const auto texts = render(panel, 880, 600, false);
    bool shown = false;
    for (const auto& t : texts)
        if (t.text == "Audio error") shown = true;
    CHECK(shown);
    // With the side panel open the footer has room for the full message.
    panel.headerPanel().setStatus("Audio error: test device", false);
    panel.footerPanel().setStatus("Audio error: test device", false);
    const auto openTexts = render(panel, 880, 600, true);
    bool full = false;
    for (const auto& t : openTexts)
        if (t.text == "Audio error: test device") full = true;
    CHECK(full);
    panel.toggleSidePanel();
}
