#pragma once
#include "Output.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <algorithm>
#include <chrono>
#include <memory>
#include <thread>

namespace fb::midi {
// The message thread owns the device lifetime. Only the worker sends.
class Port {
public:
    explicit Port(Output& queue) : output(queue) {}
    ~Port() { close(); }
    bool open(const juce::MidiDeviceInfo& port, unsigned selection, const Routing& routing) {
        close();
        device = juce::MidiOutput::openDevice(port.identifier);
        if (!device || device->getName() != port.name) {
            device.reset();
            return false;
        }
        output.route(selection,routing);
        try {
            closing.store(false);
            thread = std::thread([this] {
                Sender sender;
                auto send = [this](Output::Message m) {
                    const juce::uint8 bytes[]{juce::uint8(m.status),juce::uint8(m.note),juce::uint8(m.velocity)};
                    device->sendMessageNow(juce::MidiMessage(bytes,m.status >= 0xf0 ? 1 : 3));
                };
                while (!closing.load()) {
                    sender.pump(output,Output::Time(juce::Time::getMillisecondCounterHiRes()*1000),send);
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                sender.flush(send);
            });
        } catch (...) {
            close();
            return false;
        }
        return true;
    }
    void close() {
        output.route(0,{});
        if (thread.joinable()) {
            closing.store(true);
            thread.join();
        }
        device.reset();
    }
    bool connected() const { return device != nullptr; }
    bool available() const {
        if (!device) return false;
        const auto id = device->getIdentifier();
        const auto found = juce::MidiOutput::getAvailableDevices();
        return std::any_of(found.begin(),found.end(),[&](const auto& p) {
            return p.identifier == id && p.name == device->getName();
        });
    }
private:
    Output& output;
    std::unique_ptr<juce::MidiOutput> device;
    std::atomic<bool> closing{};
    std::thread thread;
};
}
