#include "ui/Panel.h"
#include <memory>

namespace fb {
class Window final : public juce::DocumentWindow {
public:
    explicit Window(Device& device)
        : DocumentWindow("FreeBirth", juce::Colour(0xff121417),
                         minimiseButton | closeButton) {
        setUsingNativeTitleBar(true);
        setContentOwned(new Panel(device), true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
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
