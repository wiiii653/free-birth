#pragma once
#include "Split.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <algorithm>
#include <chrono>
#include <memory>
#include <thread>

namespace fb::midi {
// The message thread owns both device lifetimes. Only the worker sends.
class Port {
public:
    explicit Port(Output& queue) : output(queue) {}
    ~Port() { close(); }
    bool open(const juce::MidiDeviceInfo& port, unsigned selection, const Routing& routing) {
        close();
        device = openChecked(port);
        return device && route(selection,routing);
    }
    bool connected() const { return device != nullptr; }
    bool dual() const { return second != nullptr; }
    Split split() const { return layout; }
    void linkOffsets() { layout.offsetMs.reset(); } // Recompute map on the next route().
    juce::String secondId() const { return second ? second->getIdentifier() : juce::String{}; }
    bool available() const {
        const auto found = juce::MidiOutput::getAvailableDevices();
        return device && present(found,*device) && (!second || present(found,*second));
    }
    // A null port explicitly returns to one output. A failed addition must
    // never send the proposed second device's notes to the first one.
    bool setSplit(const juce::MidiDeviceInfo* port, Split next,
                  unsigned selection, const Routing& routing) {
        if (!device || !next.valid() || (port && port->identifier == device->getIdentifier()))
            return false;
        const bool reuse = port && second && port->identifier == secondId()
                           && port->name == second->getName();
        auto candidate = port && !reuse ? openChecked(*port) : nullptr;
        const auto found = juce::MidiOutput::getAvailableDevices();
        // Loss of an existing device closes the pair. A failed new choice
        // leaves both the previous assignment and its worker untouched.
        if (!present(found,*device) || (second && !present(found,*second))) {
            close();
            return false;
        }
        if (!reuse) {
            if (port && (!candidate || !present(found,*candidate))) return false;
            stopWorker();
            second = std::move(candidate);
        }
        layout = port ? next : Split{};
        return route(selection,routing);
    }
    bool route(unsigned selection, const Routing& routing) {
        if (!device) return false;
        const auto next = second ? PortMap(routing,layout) : PortMap{};
        if (next != map) stopWorker();
        output.route(selection,routing);
        if (thread.joinable()) return true;
        map = next;
        try {
            closing.store(false);
            thread = std::thread([this] {
                SplitSender sender(map);
                auto send = [this](unsigned targets, Output::Message m) {
                    const juce::uint8 bytes[]{juce::uint8(m.status),juce::uint8(m.note),juce::uint8(m.velocity)};
                    const juce::MidiMessage message(bytes,m.status >= 0xf0 ? 1 : 3);
                    if (targets & 1) device->sendMessageNow(message);
                    if (targets & 2) second->sendMessageNow(message);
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
        stopWorker();
        second.reset();
        device.reset();
        layout = {};
    }
private:
    static bool present(const juce::Array<juce::MidiDeviceInfo>& found, const juce::MidiOutput& d) {
        return std::any_of(found.begin(),found.end(),[&](const auto& p) {
            return p.identifier == d.getIdentifier() && p.name == d.getName();
        });
    }
    static std::unique_ptr<juce::MidiOutput> openChecked(const juce::MidiDeviceInfo& info) {
        auto result = juce::MidiOutput::openDevice(info.identifier);
        if (result && (result->getName() != info.name || result->getIdentifier() != info.identifier))
            result.reset();
        return result;
    }
    void stopWorker() {
        output.route(0,{});
        if (thread.joinable()) {
            closing.store(true);
            thread.join();
        }
    }
    Output& output;
    std::unique_ptr<juce::MidiOutput> device, second;
    Split layout;
    PortMap map;
    std::atomic<bool> closing{};
    std::thread thread;
};
}
