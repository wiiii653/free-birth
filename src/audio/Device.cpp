#include "Device.h"
#include <cstring>
#include "project/Project.h"

namespace fb {
Device::Device(bool openDefaultDevices) {
    loadLaunchBanks(engine);
    if (openDefaultDevices) {
        startupError = manager.initialiseWithDefaultDevices(0, 2);
        manager.addAudioCallback(this);
    }
}

void Device::replace(const Project& project) {
    manager.removeAudioCallback(this);
    try {
        project.apply(engine);
    } catch (...) {
        manager.addAudioCallback(this);
        throw;
    }
    manager.addAudioCallback(this);
}

Device::~Device() {
    manager.removeAudioCallback(this);
    manager.closeAudioDevice();
}

void Device::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    const auto rate = device->getCurrentSampleRate();
    if (rate >= 8000 && rate <= 768000) {
        engine.prepare(juce::roundToInt(rate));
        state.store(device->getActiveOutputChannels().isZero() ? offline : online);
    } else {
        engine.stop();
        state.store(unsupportedRate);
    }
    changed.store(1);
}

void Device::audioDeviceStopped() {
    int expected = online;
    state.compare_exchange_strong(expected, offline); // preserve an earlier error
    engine.stop();
    changed.store(1);
}

void Device::audioDeviceError(const juce::String& message) {
    engine.stop();
    // May run on the audio thread. Never wait for the UI or allocate a string.
    if (!copying.test_and_set()) {
        message.copyToUTF8(diagnostic, sizeof diagnostic);
        copying.clear();
        state.store(failed);
    } else {
        state.store(failedWithoutDetail);
    }
    changed.store(1);
}

bool Device::updateStatus(juce::String& text) {
    if (!changed.exchange(0))
        return false;
    const auto current = state.load();
    text = "No audio output. Select a device in Audio setup.";
    if (current == online) {
        startupError.clear();
        if (auto* out = manager.getCurrentAudioDevice()) {
            auto name = out->getName().upToFirstOccurrenceOf(" (", false, false);
            if (name.length() > 26)
                name = name.substring(0, 23) + "...";
            text = name + "   /   " + juce::String(out->getCurrentSampleRate() / 1000, 1)
                   + " kHz   /   " + juce::String(out->getCurrentBufferSizeSamples()) + " frames";
        }
    } else if (current == unsupportedRate) {
        text = "Unsupported sample rate. Check Audio setup.";
    } else if (current == failed || current == failedWithoutDetail) {
        text = "Audio error. Select a device in Audio setup.";
        if (current == failed && !copying.test_and_set()) {
            char local[sizeof diagnostic];
            std::memcpy(local, diagnostic, sizeof local);
            copying.clear();
            if (local[0] != 0)
                text = "Audio error: " + juce::String::fromUTF8(local);
        }
    } else if (startupError.isNotEmpty()) {
        text = "Audio setup failed: " + startupError;
    }
    return true;
}

void Device::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* outputs,
                                              int channels, int frames,
                                              const juce::AudioIODeviceCallbackContext&) noexcept {
    juce::ScopedNoDenormals noDenormals;
    engine.render(outputs, channels, frames, -1, std::uint64_t(juce::Time::getMillisecondCounterHiRes() * 1000));
}
}
