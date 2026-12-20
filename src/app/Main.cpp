#include "ui/Panel.h"
#include "project/Settings.h"

namespace fb {
using namespace juce;
#if JUCE_LINUX || JUCE_BSD
namespace {
Image makeAppIcon(int size) {
    Image image(Image::ARGB, size, size, true);
    Graphics g(image);
    const float s = float(size) / 1024.f;
    g.setColour(Colour{0xff14171c});
    g.fillRoundedRectangle(64.f * s, 64.f * s, 896.f * s, 896.f * s, 206.f * s);
    Path border;
    border.addRoundedRectangle(72.f * s, 72.f * s, 880.f * s, 880.f * s, 198.f * s);
    g.setColour(Colour{0xff39404a});
    g.strokePath(border, PathStrokeType(jmax(0.75f, 16.f * s)));
    g.setColour(Colour{0xff63ebc1});
    const float heights[]{176.f, 400.f, 612.f, 400.f, 176.f};
    const float tops[]{424.f, 312.f, 206.f, 312.f, 424.f};
    for (int i = 0; i < 5; ++i)
        g.fillRoundedRectangle((190.f + 136.f * i) * s, tops[i] * s, 100.f * s, heights[i] * s, 50.f * s);
    g.setColour(Colour{0xffffb24f});
    g.fillEllipse((784.f - 52.f) * s, (256.f - 52.f) * s, 104.f * s, 104.f * s);
    return image;
}
}
#endif

class Frame final : public Component {
public:
    explicit Frame(Device& device) : panel(device) {
        setOpaque(true);
        addAndMakeVisible(panel);
    }
    void paint(Graphics& g) override { g.fillAll(Colour{0xff121417}); }
    void resized() override {
        const auto layout = ui::layoutWindow(getWidth(), getHeight(), panel.isSidePanelOpen());
        panel.applyLayout(layout);
        panel.setTransform(AffineTransform::scale(layout.scale).translated(
            layout.offsetX, layout.offsetY));
    }
    Panel panel;
};

class Window final : public DocumentWindow {
public:
    explicit Window(Device& device)
        : DocumentWindow("Natterjack", Colour(0xff121417), allButtons), frame(new Frame(device)) {
        setUsingNativeTitleBar(true);
        setResizable(true, false);
        setResizeLimits(ui::minimumWindowWidth, ui::minimumWindowHeight, 4096, 2400);
        setContentOwned(frame, false);
        const auto& displays = Desktop::getInstance().getDisplays();
        auto* display = displays.getPrimaryDisplay();
        const auto area = display ? display->userArea : Rectangle<int>{0, 0, 1260, 726};
        const int fitWidth = jmax(ui::minimumWindowWidth, area.getWidth() - 12);
        const int fitHeight = jmax(ui::minimumWindowHeight, area.getHeight() - 40);
        const int startWidth = jmin(1260, fitWidth);
        const int startHeight = jmin(726, fitHeight);
        setBounds(area.withSizeKeepingCentre(startWidth, startHeight));
        setVisible(true);
#if JUCE_LINUX || JUCE_BSD
        // Windows and macOS take every size from the icon in the app itself.
        if (auto* peer = getPeer()) {
            auto* shown = displays.getDisplayForRect(getScreenBounds());
            const float desktopScale = shown ? shown->scale : 1.f;
            peer->setIcon(makeAppIcon(roundToInt(64.f * jmax(1.f, desktopScale))));
        }
#endif
        frame->panel.grabKeyboardFocus();
    }
    void zoom(int direction) {
        if (isFullScreen()) setFullScreen(false);
        const auto& displays = Desktop::getInstance().getDisplays();
        auto* display = displays.getDisplayForRect(getScreenBounds());
        if (!display) display = displays.getPrimaryDisplay();
        if (!display) return;
        const auto area = display->userArea;
        const int maxWidth = jmax(ui::minimumWindowWidth, area.getWidth() - 12);
        const int maxHeight = jmax(ui::minimumWindowHeight, area.getHeight() - 40);
        const bool standardFits = maxWidth >= 1260 && maxHeight >= 726;
        int width = 1260, height = 726;
        if (direction != 0 || standardFits) {
            const float current = jmin(getWidth() / 1260.f, getHeight() / 726.f);
            const float target = direction == 0 ? 1.f : current + direction * 0.1f;
            const float scale = jmax(0.5f, target);
            width = jmax(ui::minimumWindowWidth, roundToInt(1260 * scale));
            height = jmax(ui::minimumWindowHeight, roundToInt(726 * scale));
        }
        width = jmin(width, maxWidth);
        height = jmin(height, maxHeight);
        setBounds(area.withSizeKeepingCentre(width, height));
    }
    bool keyPressed(const KeyPress& key) override {
        if (key.getModifiers().isCommandDown()) {
            if (key.isKeyCode('=') || key.isKeyCode('+')) { zoom(1); return true; }
            if (key.isKeyCode('-')) { zoom(-1); return true; }
            if (key.isKeyCode('0')) { zoom(0); return true; }
        }
        // Unhandled keys bubble up from the panel. Only forward shortcuts
        // when the window itself has focus.
        if (!frame->panel.hasKeyboardFocus(true) && frame->panel.keyPressed(key)) return true;
        return DocumentWindow::keyPressed(key);
    }
    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    void requestClose() { frame->panel.requestClose(); }
private:
    Frame* frame; // owned by DocumentWindow
};

class Application final : public JUCEApplication {
public:
    const String getApplicationName() override { return "Natterjack"; }
    const String getApplicationVersion() override { return NATTERJACK_VERSION; }
    void initialise(const String&) override {
        const auto data = File::getSpecialLocation(File::userApplicationDataDirectory).getFullPathName();
#if JUCE_WINDOWS
        adoptOldSettings(std::filesystem::path(data.toWideCharPointer()));
#else
        adoptOldSettings(std::filesystem::path(data.toRawUTF8()));
#endif
        device = std::make_unique<Device>();
        window = std::make_unique<Window>(*device);
    }
    void systemRequestedQuit() override { if (window) window->requestClose(); }
    void shutdown() override {
        window.reset();
        device.reset();
    }
private:
    std::unique_ptr<Device> device;
    std::unique_ptr<Window> window;
};
}
START_JUCE_APPLICATION(fb::Application)
