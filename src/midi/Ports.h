#pragma once
#include "Output.h"
#include "Split.h"
#include "Worker.h"
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace fb::midi {
struct DeviceInfo {
    std::string id, name;
    bool operator==(const DeviceInfo&) const = default;
};

class DeviceFactory {
public:
    virtual ~DeviceFactory() = default;
    virtual std::vector<DeviceInfo> available() = 0;
    virtual std::unique_ptr<OutputDevice> open(const DeviceInfo& device) = 0;
};

// Plain, JUCE-free two-output port lifetime, routing and worker ownership.
// Port.h only adapts juce::MidiOutput through DeviceFactory.
class Ports {
public:
    Ports(Output& queue, DeviceFactory& deviceFactory,
          ClockFn clockFunction,
          std::chrono::milliseconds bound = WorkerBank::stopBound);
    ~Ports();
    Ports(const Ports&) = delete;
    Ports& operator=(const Ports&) = delete;

    bool open(const DeviceInfo& primary, unsigned selection, const Routing& routing);
    bool connected() const noexcept { return present[0]; }
    bool dual() const noexcept { return present[1]; }
    Split split() const noexcept { return layout; }
    void linkOffsets() noexcept { layout.offsetMs.reset(); }
    std::string secondId() const { return present[1] ? info[1].id : std::string{}; }
    bool available();
    bool setSplit(const DeviceInfo* port, Split next, unsigned selection, const Routing& routing);
    bool route(unsigned selection, const Routing& routing);
    void close();

    std::string takeError();
    int overloaded() const noexcept;
    int takeOverload() noexcept;
    std::string deviceName(unsigned port) const;
    bool hasPort(unsigned port) const noexcept { return port < 2 && present[port]; }

private:
    bool ensureWorkers();
    std::array<bool,2> stopActive();
    void clearState();
    void addError(std::string message);
    void noteStopped(unsigned port, const DeviceInfo& device);
    static bool presentIn(const std::vector<DeviceInfo>& found, const DeviceInfo& device);
    static std::string label(unsigned port, const DeviceInfo& device);

    Output& output;
    DeviceFactory& factory;
    WorkerBank workers;
    std::array<bool,2> present{};
    std::array<DeviceInfo,2> info;
    std::array<std::unique_ptr<OutputDevice>,2> held;
    Split layout;
    PortMap map;
    std::array<bool,2> reportedOverload{};
    std::string pendingError;
};
} // namespace fb::midi
