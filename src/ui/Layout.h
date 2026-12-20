#pragma once
#include <algorithm>
#include <cmath>

namespace fb::ui {

// Pure window layout for the main Natterjack window. No GUI objects live here:
// the window size and side panel state go in, and the mode, uniform scale,
// centring offset and design-space rectangle of every part come out.
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;

    constexpr int right() const { return x + w; }
    constexpr int bottom() const { return y + h; }
    constexpr bool empty() const { return w <= 0 || h <= 0; }
    constexpr bool contains(int px, int py) const {
        return px >= x && py >= y && px < right() && py < bottom();
    }
    constexpr bool intersects(const Rect& other) const {
        return x < other.right() && other.x < right() && y < other.bottom() && other.y < bottom();
    }
    friend constexpr bool operator==(const Rect& a, const Rect& b) {
        return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
    }
    friend constexpr bool operator!=(const Rect& a, const Rect& b) { return !(a == b); }
};

enum class LayoutMode { standard, narrow, shortMode, narrowShort };

constexpr bool isNarrow(LayoutMode mode) {
    return mode == LayoutMode::narrow || mode == LayoutMode::narrowShort;
}
constexpr bool isShort(LayoutMode mode) {
    return mode == LayoutMode::shortMode || mode == LayoutMode::narrowShort;
}

inline constexpr int standardWidth = 1260;
inline constexpr int standardHeight = 726;
inline constexpr int narrowWidth = 960;
inline constexpr int shortWidth = 1260;
inline constexpr int narrowShortWidth = 960;
inline constexpr int shortHeight = 644;
inline constexpr int narrowShortHeight = 654;
// Every design font is at least 12 px high. The readable minimum is 11 px,
// so the uniform scale must never drop below 11/12.
inline constexpr float minimumReadableText = 11.f;
inline constexpr float smallestDesignText = 12.f;
inline constexpr float minimumScale = minimumReadableText / smallestDesignText;
// Smallest window that still shows every part at the readable minimum.
inline constexpr int minimumWindowWidth = 880;
inline constexpr int minimumWindowHeight = 600;

struct Layout {
    LayoutMode mode = LayoutMode::standard;
    float scale = 1.f;
    float offsetX = 0.f, offsetY = 0.f;
    int designWidth = standardWidth, designHeight = standardHeight;
    int windowWidth = 0, windowHeight = 0;
    bool narrow = false, shortMode = false;
    bool sidebarDocked = true;
    bool sidePanelOpen = false;

    Rect header, transport, footer;
    Rect synthVoice, synthPattern, drumPanel, trackControls;
    Rect project, patternBank, mixer;
    Rect sidePanel;
    Rect roll, sampler, playing, sound, chip, live, timeline, performance;

    Rect designWindow() const { return {0, 0, designWidth, designHeight}; }
};

inline Layout layoutWindow(int width, int height, bool sidePanelOpen = false) {
    const int w = std::max(width, 1);
    const int h = std::max(height, 1);
    // Thresholds are exact: the standard canvas fits at the readable minimum
    // when w / 1260 >= 11/12 and h / 726 >= 11/12.
    const bool narrow = w * 12 < standardWidth * 11;
    const bool shortMode = h * 12 < standardHeight * 11;

    Layout out;
    if (narrow && shortMode) out.mode = LayoutMode::narrowShort;
    else if (narrow) out.mode = LayoutMode::narrow;
    else if (shortMode) out.mode = LayoutMode::shortMode;
    else out.mode = LayoutMode::standard;
    out.narrow = narrow;
    out.shortMode = shortMode;
    out.sidebarDocked = !narrow;
    out.sidePanelOpen = narrow && sidePanelOpen;
    out.windowWidth = w;
    out.windowHeight = h;

    if (narrow)
        out.designWidth = shortMode ? narrowShortWidth : narrowWidth;
    else
        out.designWidth = shortMode ? shortWidth : standardWidth;
    out.designHeight = !shortMode ? standardHeight
                      : narrow ? narrowShortHeight : shortHeight;

    out.scale = std::min(float(w) / float(out.designWidth),
                         float(h) / float(out.designHeight));
    out.offsetX = (float(w) - float(out.designWidth) * out.scale) * 0.5f;
    out.offsetY = (float(h) - float(out.designHeight) * out.scale) * 0.5f;

    const int leftWidth = narrow && sidePanelOpen ? 664 : 952;
    const int transportWidth = narrow && sidePanelOpen ? 628 : 924;
    const int transportX = 18;

    out.header = {0, 0, leftWidth, 66};
    if (shortMode) {
        out.transport = {transportX, 64, transportWidth, 44};
        out.synthVoice = {18, 108, 924, 186};
        out.synthPattern = {18, 294, 924, 298};
        out.drumPanel = {18, 108, 924, 492};
        out.trackControls = {20, 110, 920, 235};
        out.footer = {0, 598, leftWidth, narrow ? 56 : 38};
    } else {
        out.transport = {transportX, 64, transportWidth, 86};
        out.synthVoice = {18, 158, 924, 186};
        out.synthPattern = {18, 352, 924, 298};
        out.drumPanel = {18, 158, 924, 492};
        out.trackControls = {20, 160, 920, 235};
        out.footer = {0, 648, leftWidth, 78};
    }

    const Rect overlay = shortMode ? Rect{20, 110, 920, 488} : Rect{20, 160, 920, 488};
    out.roll = out.sampler = out.playing = out.sound = out.chip = out.live =
        out.timeline = out.performance = overlay;

    const int sideX = narrow ? 664 : 952;
    out.project = {sideX, 14, 288, 134};
    out.patternBank = {sideX, 160, 288, 182};
    out.mixer = {sideX, 354, 288, shortMode ? 284 : 358};
    out.sidePanel = {sideX, out.project.y, 288, out.mixer.bottom() - out.project.y};
    return out;
}

// Maps a design-space rectangle to window pixels through the layout's uniform
// scale and centring offset. Used by tests and hit testing.
inline Rect toWindow(const Layout& layout, const Rect& r) {
    const int left = int(std::lround(float(r.x) * layout.scale + layout.offsetX));
    const int top = int(std::lround(float(r.y) * layout.scale + layout.offsetY));
    const int right = int(std::lround(float(r.right()) * layout.scale + layout.offsetX));
    const int bottom = int(std::lround(float(r.bottom()) * layout.scale + layout.offsetY));
    return {left, top, right - left, bottom - top};
}

} // namespace fb::ui
