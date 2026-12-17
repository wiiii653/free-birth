#pragma once
#include "Split.h"
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fb::midi {
// Small fake-able device boundary. Port.h adapts juce::MidiOutput here.
class OutputDevice {
public:
    virtual ~OutputDevice() = default;
    // Called by the owning worker thread only. It may block indefinitely.
    virtual void send(const Output::Message& message) = 0;
};

struct WorkerInfo {
    std::string id, name;
};

using ClockFn = Output::Time (*)() noexcept;

// One worker consumes one port queue and keeps its own sent-note ledger.
class PortChannel {
public:
    PortChannel(std::shared_ptr<Output::PortQueue> sourceQueue, PortMap destinationMap, unsigned portNumber)
        : source(std::move(sourceQueue)), destinations(std::move(destinationMap)), target(portNumber) {}

    template<class Send>
    void pump(Output::Time now, Send&& send, const std::atomic<bool>* stop = nullptr) {
        if (halted(stop)) return;
        sync(send);
        for (unsigned i = 0; i < Output::capacity; ++i) {
            if (halted(stop)) return;
            Output::Event event;
            if (!source->pop(now,event)) break;
            if (halted(stop)) return;
            if (!sync(send)) continue; // faulted output drops everything until route() advances it
            if (event.generation != session) continue;
            if (!(destinations.destinations(event.data) & (1u << target))) continue;
            send(event.data);
            ledger.record(event.data);
            if (halted(stop)) return;
            sync(send); // Stop may have arrived while the driver was sending.
        }
    }

    template<class Send>
    void flush(Send&& send) {
        ledger.flush(send);
    }

    const std::shared_ptr<Output::PortQueue>& queue() const noexcept { return source; }
    unsigned port() const noexcept { return target; }

private:
    static bool halted(const std::atomic<bool>* stop) noexcept {
        return stop && stop->load(std::memory_order_acquire);
    }

    template<class Send>
    bool sync(Send&& send) {
        const unsigned currentEpoch = source->generation->load(std::memory_order_acquire);
        const bool failed = source->fault.load(std::memory_order_acquire);
        if (failed) {
            if (!faulted) {
                ledger.flush(send);
                faulted = true;
                faultEpoch = currentEpoch;
            }
            return false;
        }
        if (faulted) {
            ledger.flush(send);
            if (currentEpoch == faultEpoch) return false; // wait for the route that advances past the fault
            faulted = false;
            session = currentEpoch;
        } else if (currentEpoch != session) {
            ledger.flush(send);
            session = currentEpoch;
        }
        return true;
    }

    std::shared_ptr<Output::PortQueue> source;
    const PortMap destinations;
    const unsigned target;
    Sender ledger;
    unsigned session{};
    unsigned faultEpoch{};
    bool faulted{};
};

class Worker {
public:
    Worker(std::shared_ptr<Output::PortQueue> sourceQueue,
           std::unique_ptr<OutputDevice> outputDevice,
           PortMap destinationMap,
           unsigned portNumber,
           WorkerInfo workerName,
           ClockFn clockFunction);
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void requestStop() noexcept;
    // Returns true and joins if done before the shared deadline; the healthy
    // device handle is moved into outputDevice for reuse.
    bool waitUntil(std::chrono::steady_clock::time_point deadline,
                   std::unique_ptr<OutputDevice>& outputDevice);
    // Detaches the thread and gives up ownership of its self-contained state.
    std::weak_ptr<void> abandon() noexcept;
    const WorkerInfo& info() const noexcept { return details; }

private:
    struct State;
    static void run(std::shared_ptr<State> statePtr);
    std::shared_ptr<State> workerState;
    std::thread workerThread;
    WorkerInfo details;
};

class WorkerBank {
public:
    static constexpr std::chrono::milliseconds stopBound{500};
    // Active plus abandoned workers are limited together so no stop can leave
    // more abandoned workers than this budget.
    static constexpr unsigned maxWorkers = 4;
    enum class StartError { ok, slotBusy, heldByAbandoned, limitReached, spawnFailed };

    explicit WorkerBank(ClockFn clockFunction,
                        std::chrono::milliseconds bound = stopBound);
    ~WorkerBank();
    WorkerBank(const WorkerBank&) = delete;
    WorkerBank& operator=(const WorkerBank&) = delete;

    StartError start(unsigned port,
                     std::shared_ptr<Output::PortQueue> sourceQueue,
                     std::unique_ptr<OutputDevice> outputDevice,
                     PortMap destinationMap,
                     WorkerInfo workerName);
    bool running(unsigned port) const noexcept;
    bool anyActive() const noexcept;
    unsigned activeCount() const noexcept;
    unsigned abandonedCount();
    bool holds(const std::string& identifier);
    bool canStart(unsigned additional = 1);
    // One shared deadline for every active worker, never one bound per port.
    std::array<bool,2> stopAll(std::unique_ptr<OutputDevice>* reclaimed);
    std::array<bool,2> stopAll(std::unique_ptr<OutputDevice>* reclaimed,
                               std::chrono::steady_clock::time_point deadline);

private:
    struct AbandonedRecord {
        std::weak_ptr<void> token;
        WorkerInfo details;
    };
    void prune();
    ClockFn clockFn;
    std::chrono::milliseconds boundMs;
    std::array<std::unique_ptr<Worker>,2> workers;
    std::vector<AbandonedRecord> abandoned;
};
} // namespace fb::midi
