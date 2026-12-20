#include "TestSupport.h"
#include "ui/Layout.h"
#include <cmath>

using namespace fb;
using namespace fb::ui;

namespace {
Rect content(const Rect& r) { return {r.x + 2, r.y + 2, r.w - 4, r.h - 4}; }
bool inside(const Rect& outer, const Rect& inner) {
    return inner.x >= outer.x && inner.y >= outer.y
        && inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}
bool roughly(float a, float b, float eps = 1e-4f) { return std::abs(a - b) <= eps; }

struct Problems {
    int count = 0;
    std::vector<juce::String> first;
    void check(bool ok, const juce::String& message) {
        if (ok) return;
        ++count;
        if (first.size() < 12) first.push_back(message);
    }
    juce::String summary() const {
        juce::String s;
        for (const auto& line : first) s << line << "\n";
        if (count > int(first.size())) s << "and " << (count - int(first.size())) << " more\n";
        return s;
    }
};

void checkBasePanels(const Layout& l, Problems& p) {
    const Rect window = l.designWindow();
    for (const Rect* r : {&l.header, &l.transport, &l.footer, &l.synthVoice, &l.synthPattern,
                          &l.drumPanel, &l.trackControls, &l.roll, &l.sampler, &l.playing,
                          &l.sound, &l.chip, &l.live, &l.timeline, &l.performance})
        p.check(inside(window, *r), "part outside design window");
    for (const Rect* r : {&l.project, &l.patternBank, &l.mixer})
        p.check(inside(window, *r), "sidebar part outside design window");
    p.check(inside(window, l.sidePanel), "side panel outside design window");
    p.check(!l.sidePanel.empty(), "empty side panel");

    // The visible, non-overlapping panels: header, transport, active editor
    // area, footer and the docked or open sidebar. When the side panel is open
    // it deliberately covers the right edge of the editor; header, transport,
    // footer and sidebar stay clear of each other, and the editor stays usable
    // to the left of the side panel.
    std::vector<Rect> panels{content(l.header), content(l.transport)};
    if (!l.sidePanelOpen)
        panels.push_back(content(l.drumPanel));
    panels.push_back(l.footer);
    if (l.sidebarDocked || l.sidePanelOpen) {
        panels.push_back(l.project);
        panels.push_back(l.patternBank);
        panels.push_back(l.mixer);
    }
    for (size_t i = 0; i < panels.size(); ++i)
        for (size_t j = i + 1; j < panels.size(); ++j) {
            juce::String s;
            s << "overlap " << panels[i].x << "," << panels[i].y << " " << panels[i].w << "x"
              << panels[i].h << " / " << panels[j].x << "," << panels[j].y << " "
              << panels[j].w << "x" << panels[j].h;
            p.check(!panels[i].intersects(panels[j]), s);
        }
    for (const Rect* r : {&l.roll, &l.sampler, &l.playing, &l.sound, &l.chip, &l.live,
                          &l.timeline, &l.performance}) {
        p.check(r->w == 920 && r->h == 488, "overlay design size");
        p.check(*r == l.roll, "overlay position");
    }
    p.check(!l.project.intersects(l.patternBank), "project overlaps pattern bank");
    p.check(!l.patternBank.intersects(l.mixer), "pattern bank overlaps mixer");
    p.check(!l.project.intersects(l.mixer), "project overlaps mixer");
}
}

TEST_CASE("Layout switches modes at the exact readable limits") {
    const Layout minimum = layoutWindow(minimumWindowWidth, minimumWindowHeight);
    CHECK(minimum.mode == LayoutMode::narrowShort);
    CHECK(minimum.scale >= minimumScale - 1e-6f);
    CHECK(minimum.scale <= minimumScale + 0.01f);

    // Standard canvas fits horizontally from 1155 px and vertically from 666 px.
    CHECK(layoutWindow(1154, 700).narrow);
    CHECK(layoutWindow(1155, 700).mode == LayoutMode::standard);
    CHECK_FALSE(layoutWindow(1155, 700).narrow);
    CHECK(layoutWindow(1400, 665).mode == LayoutMode::shortMode);
    CHECK(layoutWindow(1400, 666).mode == LayoutMode::standard);
    CHECK(layoutWindow(1155, 666).mode == LayoutMode::standard);
    CHECK(layoutWindow(1154, 666).mode == LayoutMode::narrow);
    CHECK(layoutWindow(1155, 665).mode == LayoutMode::shortMode);
    CHECK(layoutWindow(1154, 665).mode == LayoutMode::narrowShort);

    const Layout standard = layoutWindow(1260, 726);
    CHECK(standard.scale == 1.f);
    CHECK(standard.offsetX == 0.f);
    CHECK(standard.offsetY == 0.f);
    CHECK(standard.header == (Rect{0, 0, 952, 66}));
    CHECK(standard.transport == (Rect{18, 64, 924, 86}));
    CHECK(standard.footer == (Rect{0, 648, 952, 78}));
    CHECK(standard.synthVoice == (Rect{18, 158, 924, 186}));
    CHECK(standard.synthPattern == (Rect{18, 352, 924, 298}));
    CHECK(standard.drumPanel == (Rect{18, 158, 924, 492}));
    CHECK(standard.trackControls == (Rect{20, 160, 920, 235}));
    CHECK(standard.project == (Rect{952, 14, 288, 134}));
    CHECK(standard.patternBank == (Rect{952, 160, 288, 182}));
    CHECK(standard.mixer == (Rect{952, 354, 288, 358}));
    CHECK(standard.roll == (Rect{20, 160, 920, 488}));

    // Larger standard windows scale uniformly and centre.
    const Layout big = layoutWindow(1890, 1089);
    CHECK(big.mode == LayoutMode::standard);
    CHECK(roughly(big.scale, 1.5f));
    CHECK(roughly(big.offsetX, 0.f));
    CHECK(roughly(big.offsetY, 0.f));
    const Layout wide = layoutWindow(2600, 1500);
    CHECK(wide.mode == LayoutMode::standard);
    CHECK(roughly(wide.scale, std::min(2600.f / 1260.f, 1500.f / 726.f)));
    CHECK(wide.offsetX >= 0);
    CHECK(wide.offsetY >= 0);
    CHECK(roughly(2.f * wide.offsetX + 1260.f * wide.scale, 2600.f, 1.01f));
    CHECK(roughly(2.f * wide.offsetY + 726.f * wide.scale, 1500.f, 1.01f));
}

TEST_CASE("Layout fits every swept window size without overlap or unreadable scale") {
    Problems p;
    for (int w = minimumWindowWidth; w <= 2600; w += 7) {
        for (int h = minimumWindowHeight; h <= 1500; h += 7) {
            const Layout l = layoutWindow(w, h);
            juce::String where;
            where << w << "x" << h << ": ";
            p.check(l.scale >= minimumScale - 1e-6f, where + "scale " + juce::String(l.scale));
            p.check(roughly(l.designWidth * l.scale + 2 * l.offsetX, float(w), 1.01f),
                    where + "width fit");
            p.check(roughly(l.designHeight * l.scale + 2 * l.offsetY, float(h), 1.01f),
                    where + "height fit");
            p.check(l.offsetX >= -0.01f && l.offsetY >= -0.01f, where + "negative margin");
            checkBasePanels(l, p);
        }
    }
    // Also sweep both edges in single-pixel steps around every threshold.
    for (int w = 1148; w <= 1162; ++w) {
        for (int h = 600; h <= 700; ++h) {
            const Layout l = layoutWindow(w, h);
            const auto expected = (w < 1155) ? (h < 666 ? LayoutMode::narrowShort : LayoutMode::narrow)
                                             : (h < 666 ? LayoutMode::shortMode : LayoutMode::standard);
            juce::String where;
            where << w << "x" << h << ": mode";
            p.check(l.mode == expected, where);
            checkBasePanels(l, p);
        }
    }
    CHECK_MESSAGE(p.count == 0, p.summary().toStdString());
}

TEST_CASE("Layout is continuous inside a mode and keeps parts still") {
    Problems p;
    const std::array<std::pair<int, int>, 4> bases{{
        {880, 600}, {1250, 700}, {1400, 620}, {1920, 1080}}};
    for (const auto& item : bases) {
        const int baseW = item.first, baseH = item.second;
        const Layout first = layoutWindow(baseW, baseH);
        Layout previous = first;
        auto checkSame = [&](const Layout& l, int w, int h, const char* axis) {
            juce::String where;
            where << w << "x" << h << ": " << axis;
            p.check(l.mode == first.mode, where + " mode");
            p.check(l.designWidth == first.designWidth, where + " designWidth");
            p.check(l.designHeight == first.designHeight, where + " designHeight");
            p.check(l.header == first.header, where + " header");
            p.check(l.footer == first.footer, where + " footer");
            p.check(l.synthVoice == first.synthVoice, where + " voice");
            p.check(l.project == first.project, where + " project");
        };
        for (int w = baseW; w < baseW + 40; ++w) {
            const Layout l = layoutWindow(w, baseH);
            checkSame(l, w, baseH, "width");
            p.check(l.scale >= previous.scale - 1e-6f, "scale decreased with width");
            p.check(l.scale - previous.scale <= 2.f / 960.f, "scale jumped with width");
            previous = l;
        }
        previous = first;
        for (int h = baseH; h < baseH + 40; ++h) {
            const Layout l = layoutWindow(baseW, h);
            checkSame(l, baseW, h, "height");
            p.check(l.scale >= previous.scale - 1e-6f, "scale decreased with height");
            p.check(l.scale - previous.scale <= 2.f / 640.f, "scale jumped with height");
            previous = l;
        }
    }
    CHECK_MESSAGE(p.count == 0, p.summary().toStdString());
}

TEST_CASE("Layout fits the named work areas and keeps header and footer clear of the side panel") {
    const std::array<std::pair<int, int>, 4> areas{{
        {1024, 600}, {1280, 720}, {1366, 768}, {1920, 1080}}};
    Problems p;
    for (const auto& area : areas) {
        const Layout l = layoutWindow(area.first, area.second);
        juce::String where;
        where << area.first << "x" << area.second << ": ";
        p.check(l.scale >= minimumScale - 1e-6f, where + "scale");
        const auto expected = area.first < 1155
            ? (area.second < 666 ? LayoutMode::narrowShort : LayoutMode::narrow)
            : (area.second < 666 ? LayoutMode::shortMode : LayoutMode::standard);
        p.check(l.mode == expected, where + "mode");
        checkBasePanels(l, p);
    }
    const std::array<std::pair<int, int>, 4> openSizes{{
        {880, 600}, {880, 700}, {1024, 600}, {1260, 660}}};
    for (const auto& size : openSizes) {
        const Layout half = layoutWindow(size.first, size.second, false);
        if (!half.narrow) continue;
        const Layout open = layoutWindow(size.first, size.second, true);
        p.check(open.mode == half.mode, "open changed mode");
        p.check(open.scale == half.scale, "open changed scale");
        p.check(open.sidePanelOpen, "open flag");
        p.check(open.header.right() <= open.project.x, "header under side panel");
        p.check(open.transport.right() <= open.project.x, "transport under side panel");
        p.check(open.footer.right() <= open.project.x, "footer under side panel");
        checkBasePanels(open, p);
    }
    const Layout desktop = layoutWindow(1024, 600);
    p.check(desktop.mode == LayoutMode::narrowShort && !desktop.sidePanelOpen, "1024x600 mode");
    const Layout narrow = layoutWindow(1024, 700);
    p.check(narrow.mode == LayoutMode::narrow && narrow.scale > minimumScale, "1024x700 mode");
    const Layout shortWide = layoutWindow(1400, 650);
    p.check(shortWide.mode == LayoutMode::shortMode && shortWide.sidebarDocked
            && shortWide.project.x >= 952, "1400x650 mode");
    CHECK_MESSAGE(p.count == 0, p.summary().toStdString());
}
