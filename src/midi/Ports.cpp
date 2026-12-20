#include "Ports.h"

namespace fb::midi {
Ports::Ports(Output& queue, DeviceFactory& deviceFactory, ClockFn clockFunction,
             std::chrono::milliseconds bound)
    : output(queue), factory(deviceFactory), workers(clockFunction,bound) {}

Ports::~Ports() {
    close();
}

bool Ports::presentIn(const std::vector<DeviceInfo>& found, const DeviceInfo& device) {
    return std::any_of(found.begin(),found.end(),[&](const DeviceInfo& candidate) {
        return candidate.id == device.id && candidate.name == device.name;
    });
}

std::string Ports::label(unsigned port, const DeviceInfo& device) {
    const std::string shown = device.name.empty() ? std::string("unknown device") : device.name;
    return "MIDI output " + std::to_string(port+1) + " (" + shown + ")";
}

void Ports::addError(std::string message) {
    if (pendingError.empty()) pendingError = std::move(message);
    else if (pendingError.find(message) == std::string::npos) pendingError += "\n" + message;
}

void Ports::noteStopped(unsigned port, const DeviceInfo& device) {
    addError(label(port,device) + " stopped responding and was closed.");
}

std::string Ports::takeError() {
    std::string result;
    result.swap(pendingError);
    return result;
}

int Ports::overloaded() const noexcept {
    for (unsigned p = 0; p < 2; ++p)
        if (present[p] && output.overloaded(p)) return int(p+1);
    return 0;
}

int Ports::takeOverload() noexcept {
    for (unsigned p = 0; p < 2; ++p) {
        if (!present[p] || reportedOverload[p] || !output.overloaded(p)) continue;
        reportedOverload[p] = true;
        return int(p+1);
    }
    return 0;
}

std::string Ports::deviceName(unsigned port) const {
    return port < 2 ? info[port].name : std::string{};
}

bool Ports::available() {
    if (!present[0]) return false;
    const auto found = factory.available();
    if (!presentIn(found,info[0])) return false;
    if (present[1] && !presentIn(found,info[1])) return false;
    return true;
}

std::array<bool,2> Ports::stopActive() {
    output.route(0,{});
    std::array<std::unique_ptr<OutputDevice>,2> reclaimed;
    const auto flags = workers.stopAll(reclaimed.data());
    for (unsigned p = 0; p < 2; ++p) {
        if (flags[p]) {
            output.renewQueue(p);
            noteStopped(p,info[p]);
        } else if (reclaimed[p]) {
            held[p] = std::move(reclaimed[p]);
        }
    }
    return flags;
}

void Ports::clearState() {
    for (auto& device : held) device.reset();
    for (unsigned p = 0; p < 2; ++p) {
        present[p] = false;
        info[p] = {};
    }
    layout = {};
    map = PortMap{};
    reportedOverload = {};
}

void Ports::close() {
    stopActive();
    clearState();
}

bool Ports::ensureWorkers() {
    for (unsigned p = 0; p < 2; ++p) {
        if (!present[p] || workers.running(p)) continue;
        if (!held[p]) {
            addError(label(p,info[p]) + " stopped responding.");
            return false;
        }
        const auto result = workers.start(p,output.queue(p),std::move(held[p]),map,
                                          WorkerInfo{info[p].id,info[p].name});
        if (result != WorkerBank::StartError::ok) {
            if (result == WorkerBank::StartError::heldByAbandoned)
                addError(label(p,info[p]) + " is still busy after a previous stall.");
            else if (result == WorkerBank::StartError::limitReached)
                addError(label(p,info[p]) + " not opened: too many MIDI outputs have stopped responding.");
            else
                addError("Could not start " + label(p,info[p]) + ".");
            return false;
        }
    }
    return true;
}

bool Ports::open(const DeviceInfo& primary, unsigned selection, const Routing& routing) {
    close();
    if (workers.holds(primary.id)) {
        addError(label(0,primary) + " is still busy after a previous stall. Wait or restart Natterjack.");
        return false;
    }
    if (!workers.canStart(1)) {
        addError(label(0,primary) + " not opened: too many MIDI outputs have stopped responding. Restart Natterjack.");
        return false;
    }
    auto candidate = factory.open(primary);
    if (!candidate) return false;
    present[0] = true;
    info[0] = primary;
    held[0] = std::move(candidate);
    layout = {};
    map = PortMap{};
    if (!route(selection,routing)) {
        close();
        return false;
    }
    return true;
}

bool Ports::setSplit(const DeviceInfo* port, Split next, unsigned selection, const Routing& routing) {
    if (!present[0] || !next.valid() || (port && *port == info[0])) return false;
    const bool reuse = port && present[1] && *port == info[1];
    std::unique_ptr<OutputDevice> candidate;
    if (port && !reuse) {
        if (workers.holds(port->id)) {
            addError(label(1,*port) + " is still busy after a previous stall. Wait or restart Natterjack.");
            return false;
        }
        if (!workers.canStart(1)) {
            addError(label(1,*port) + " not opened: too many MIDI outputs have stopped responding. Restart Natterjack.");
            return false;
        }
        candidate = factory.open(*port);
        if (!candidate) return false;
    }
    const auto found = factory.available();
    if (!presentIn(found,info[0]) || (present[1] && !presentIn(found,info[1]))) {
        close();
        return false;
    }
    if (!reuse) {
        if (port && candidate && !presentIn(found,*port)) return false;
        stopActive();
        if (!held[0]) {
            candidate.reset();
            clearState();
            return false;
        }
        held[1].reset();
        if (port) {
            held[1] = std::move(candidate);
            present[1] = true;
            info[1] = *port;
        } else {
            present[1] = false;
            info[1] = {};
        }
    }
    layout = port ? next : Split{};
    if (!route(selection,routing)) {
        clearState();
        return false;
    }
    return true;
}

bool Ports::route(unsigned selection, const Routing& routing) {
    if (!present[0]) return false;
    const auto next = present[1] ? PortMap(routing,layout) : PortMap{};
    if (!(next == map)) {
        stopActive();
        if (!held[0] || (present[1] && !held[1])) {
            clearState();
            return false;
        }
        map = next;
    }
    output.route(selection,routing,map.destination(routing.offsetMs()));
    reportedOverload = {};
    if (!ensureWorkers()) {
        stopActive();
        clearState();
        return false;
    }
    return true;
}
} // namespace fb::midi
