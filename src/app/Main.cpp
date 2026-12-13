#include "ui/Panel.h"

namespace fb {
using namespace juce;

class Frame final : public Component {
public:
    explicit Frame(Device& device) : panel(device) {
        setOpaque(true);
        addAndMakeVisible(panel);
    }
    void paint(Graphics& g) override { g.fillAll(Colour{0xff121417}); }
    void resized() override {
        const float scale = jmin(getWidth() / 1260.f, getHeight() / 726.f);
        if (scale > 0) panel.setTransform(AffineTransform::scale(scale).translated(
            (getWidth() - 1260 * scale) / 2, (getHeight() - 726 * scale) / 2));
    }
    Panel panel;
};

class Window final : public DocumentWindow {
public:
    explicit Window(Device& device)
        : DocumentWindow("FreeBirth", Colour(0xff121417), allButtons), frame(new Frame(device)) {
        setUsingNativeTitleBar(true);
        setResizable(true, false);
        setResizeLimits(630, 363, 3150, 1815);
        getConstrainer()->setFixedAspectRatio(1260.0 / 726);
        setContentOwned(frame, false);
        centreWithSize(1260, 726);
        zoom(0);
        setVisible(true);
        frame->panel.grabKeyboardFocus();
    }
    void zoom(int direction) {
        if (isFullScreen()) setFullScreen(false);
        const auto& displays = Desktop::getInstance().getDisplays();
        auto* display = displays.getDisplayForRect(getScreenBounds());
        if (!display) display = displays.getPrimaryDisplay();
        if (!display) return;
        const auto area = display->userArea;
        const auto limit = jlimit(0.5f, 2.5f, jmin((area.getWidth() - 12) / 1260.f,
                                                   (area.getHeight() - 40) / 726.f));
        const auto target = direction == 0 ? 1.f : getWidth() / 1260.f + direction * 0.1f;
        const float scale = jlimit(0.5f, limit, target);
        setBounds(area.withSizeKeepingCentre(roundToInt(1260 * scale), roundToInt(726 * scale)));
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
    const String getApplicationName() override { return "FreeBirth"; }
    const String getApplicationVersion() override { return FREEBIRTH_VERSION; }
    void initialise(const String&) override {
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
