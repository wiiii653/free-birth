#pragma once
#include "Ports.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace fb::midi {
// JUCE adapter. Only the worker thread calls sendMessageNow; the owning thread
// opens devices and receives healthy handles back after joining.
class JuceOutputDevice final : public OutputDevice {
public:
    explicit JuceOutputDevice(std::unique_ptr<juce::MidiOutput> output) : device(std::move(output)) {}
    ~JuceOutputDevice() override { device.reset(); }
    void send(const Output::Message& message) override {
        const juce::uint8 bytes[]{juce::uint8(message.status),juce::uint8(message.note),juce::uint8(message.velocity)};
        const juce::MidiMessage raw(bytes,message.status >= 0xf0 ? 1 : 3);
        device->sendMessageNow(raw);
    }
private:
    std::unique_ptr<juce::MidiOutput> device;
};

class JuceDeviceFactory final : public DeviceFactory {
public:
    std::vector<DeviceInfo> available() override {
        std::vector<DeviceInfo> result;
        for (const auto& port : juce::MidiOutput::getAvailableDevices())
            result.push_back({port.identifier.toStdString(),port.name.toStdString()});
        return result;
    }
    static juce::String text(const std::string& value) {
        return juce::String::fromUTF8(value.c_str());
    }
    std::unique_ptr<OutputDevice> open(const DeviceInfo& device) override {
        auto result = juce::MidiOutput::openDevice(text(device.id));
        if (!result || result->getName() != text(device.name)
            || result->getIdentifier() != text(device.id))
            return {};
        return std::make_unique<JuceOutputDevice>(std::move(result));
    }
};

// The message thread owns device lifetimes. Each output has its own worker.
class Port {
public:
    explicit Port(Output& queue) : factory(), core(queue,factory,&Port::juceClockMicros) {}
    ~Port() { close(); }
    bool open(const juce::MidiDeviceInfo& port, unsigned selection, const Routing& routing) {
        return core.open(infoOf(port),selection,routing);
    }
    bool connected() const { return core.connected(); }
    bool dual() const { return core.dual(); }
    Split split() const { return core.split(); }
    void linkOffsets() { core.linkOffsets(); }
    juce::String secondId() const { return JuceDeviceFactory::text(core.secondId()); }
    bool available() { return core.available(); }
    bool setSplit(const juce::MidiDeviceInfo* port, Split next, unsigned selection, const Routing& routing) {
        const DeviceInfo second = port ? infoOf(*port) : DeviceInfo{};
        return core.setSplit(port ? &second : nullptr,next,selection,routing);
    }
    bool route(unsigned selection, const Routing& routing) {
        return core.route(selection,routing);
    }
    void close() { core.close(); }
    juce::String takeError() { return JuceDeviceFactory::text(core.takeError()); }
    int overloaded() const { return core.overloaded(); }
    int takeOverload() { return core.takeOverload(); }
    juce::String deviceName(unsigned port) const { return JuceDeviceFactory::text(core.deviceName(port)); }
    bool hasPort(unsigned port) const { return core.hasPort(port); }
private:
    static Output::Time juceClockMicros() noexcept {
        return Output::Time(juce::Time::getMillisecondCounterHiRes()*1000);
    }
    static DeviceInfo infoOf(const juce::MidiDeviceInfo& device) {
        return {device.identifier.toStdString(),device.name.toStdString()};
    }
    JuceDeviceFactory factory;
    Ports core;
};
} // namespace fb::midi
