#include "ui/Panel.h"
#include <memory>

namespace fb {
class Window final : public juce::DocumentWindow {
public:
    explicit Window(Device& device)
        : DocumentWindow("FreeBirth", juce::Colour(0xff121417),
                         minimiseButton | closeButton) {
        setUsingNativeTitleBar(true);
        auto* frame = new juce::Component;
        panel = std::make_unique<Panel>(device);
        frame->addAndMakeVisible(*panel);
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        const auto scale = juce::jlimit(0.5f, 1.f, juce::jmin((area.getWidth() - 12) / 1260.f,
                                                              (area.getHeight() - 40) / 726.f));
        panel->setTransform(juce::AffineTransform::scale(scale));
        frame->setSize(juce::roundToInt(1260 * scale), juce::roundToInt(726 * scale));
        setContentOwned(frame, true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
        panel->grabKeyboardFocus();
    }

    std::unique_ptr<Panel> panel;
    bool keyPressed(const juce::KeyPress& key) override {
        return panel->keyPressed(key) || DocumentWindow::keyPressed(key);
    }

    void closeButtonPressed() override {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class Application final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "FreeBirth"; }
    const juce::String getApplicationVersion() override { return FREEBIRTH_VERSION; }
    void initialise(const juce::String&) override {
        device = std::make_unique<Device>();
        window = std::make_unique<Window>(*device);
    }
    void systemRequestedQuit() override { window->panel->requestClose(); }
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
