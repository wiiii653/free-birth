#pragma once
#include "Engine.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace fb {
class Device final : private juce::AudioIODeviceCallback {
public:
    explicit Device(bool openDefaultDevices = true);
    ~Device() override;
    bool ready() const noexcept { return state.load() == online; }
    bool updateStatus(juce::String& text); // message thread only
    void replace(const struct Project&);
    Engine engine;
    juce::AudioDeviceManager manager;

private:
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String&) override;
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int,
                                         int, const juce::AudioIODeviceCallbackContext&) noexcept override;
    enum State { offline, online, failed, failedWithoutDetail, unsupportedRate };
    std::atomic<int> state{offline}, changed{1};
    std::atomic_flag copying = ATOMIC_FLAG_INIT;
    char diagnostic[256]{};
    juce::String startupError;
};
}
