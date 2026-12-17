#include "Worker.h"
#include <algorithm>

namespace fb::midi {
Output::Time steadyClockMicros() noexcept {
    using namespace std::chrono;
    return Output::Time(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

struct Worker::State {
    State(std::shared_ptr<Output::PortQueue> sourceQueue,
          std::unique_ptr<OutputDevice> outputDevice,
          PortMap destinationMap,
          unsigned portNumber,
          ClockFn clockFunction)
        : device(std::move(outputDevice)),
          channel(std::move(sourceQueue),std::move(destinationMap),portNumber),
          clockFn(clockFunction) {}

    std::unique_ptr<OutputDevice> device;
    PortChannel channel;
    ClockFn clockFn;
    std::atomic<bool> stop{false};
    std::mutex mutex;
    std::condition_variable cv;
    bool done{};
};

Worker::Worker(std::shared_ptr<Output::PortQueue> sourceQueue,
               std::unique_ptr<OutputDevice> outputDevice,
               PortMap destinationMap,
               unsigned portNumber,
               WorkerInfo workerName,
               ClockFn clockFunction)
    : details(std::move(workerName)) {
    workerState = std::make_shared<State>(std::move(sourceQueue),std::move(outputDevice),
                                          std::move(destinationMap),portNumber,clockFunction);
    try {
        auto captured = workerState;
        workerThread = std::thread([captured] { Worker::run(captured); });
    } catch (...) {
        workerState.reset();
        throw;
    }
}

Worker::~Worker() {
    if (!workerThread.joinable()) return;
    requestStop();
    std::unique_ptr<OutputDevice> healthy;
    if (!waitUntil(std::chrono::steady_clock::now() + WorkerBank::stopBound,healthy))
        abandon();
}

void Worker::run(std::shared_ptr<State> statePtr) {
    auto send = [state = statePtr](const Output::Message& message) noexcept {
        try {
            state->device->send(message);
        } catch (...) {
        }
    };
    while (!statePtr->stop.load(std::memory_order_acquire)) {
        statePtr->channel.pump(statePtr->clockFn(),send,&statePtr->stop);
        if (statePtr->stop.load(std::memory_order_acquire)) break;
        std::unique_lock lock(statePtr->mutex);
        statePtr->cv.wait_for(lock,std::chrono::milliseconds(1),
                              [&] { return statePtr->stop.load(std::memory_order_acquire); });
    }
    // Flush exactly what this worker actually sent, through its own device.
    statePtr->channel.flush(send);
    {
        std::lock_guard lock(statePtr->mutex);
        statePtr->done = true;
    }
    statePtr->cv.notify_all();
}

void Worker::requestStop() noexcept {
    if (!workerState) return;
    {
        std::lock_guard lock(workerState->mutex);
        workerState->stop.store(true,std::memory_order_release);
    }
    workerState->cv.notify_all();
}

bool Worker::waitUntil(std::chrono::steady_clock::time_point deadline,
                       std::unique_ptr<OutputDevice>& outputDevice) {
    if (!workerState) return true;
    std::unique_lock lock(workerState->mutex);
    const bool finished = workerState->cv.wait_until(lock,deadline,[&] { return workerState->done; });
    lock.unlock();
    if (!finished) return false;
    if (workerThread.joinable()) workerThread.join();
    outputDevice = std::move(workerState->device);
    workerState.reset();
    return true;
}

std::weak_ptr<void> Worker::abandon() noexcept {
    if (workerThread.joinable()) workerThread.detach();
    std::weak_ptr<void> token;
    if (workerState) {
        token = workerState;
        workerState.reset();
    }
    return token;
}

WorkerBank::WorkerBank(ClockFn clockFunction, std::chrono::milliseconds bound)
    : clockFn(clockFunction), boundMs(bound) {}

WorkerBank::~WorkerBank() {
    if (!anyActive()) return;
    std::array<std::unique_ptr<OutputDevice>,2> reclaimed;
    stopAll(reclaimed.data(),std::chrono::steady_clock::now() + boundMs);
}

WorkerBank::StartError WorkerBank::start(unsigned port,
                                         std::shared_ptr<Output::PortQueue> sourceQueue,
                                         std::unique_ptr<OutputDevice> outputDevice,
                                         PortMap destinationMap,
                                         WorkerInfo workerName) {
    if (port >= workers.size() || workers[port]) return StartError::slotBusy;
    prune();
    if (holds(workerName.id)) return StartError::heldByAbandoned;
    if (!canStart(1)) return StartError::limitReached;
    try {
        workers[port] = std::make_unique<Worker>(std::move(sourceQueue),std::move(outputDevice),
                                                 std::move(destinationMap),port,
                                                 std::move(workerName),clockFn);
    } catch (...) {
        return StartError::spawnFailed;
    }
    return StartError::ok;
}

bool WorkerBank::running(unsigned port) const noexcept {
    return port < workers.size() && workers[port] != nullptr;
}

bool WorkerBank::anyActive() const noexcept {
    return running(0) || running(1);
}

unsigned WorkerBank::activeCount() const noexcept {
    return unsigned(running(0)) + unsigned(running(1));
}

void WorkerBank::prune() {
    abandoned.erase(std::remove_if(abandoned.begin(),abandoned.end(),
                                   [](const AbandonedRecord& record) { return record.token.expired(); }),
                    abandoned.end());
}

unsigned WorkerBank::abandonedCount() {
    prune();
    return unsigned(abandoned.size());
}

bool WorkerBank::holds(const std::string& identifier) {
    prune();
    return std::any_of(abandoned.begin(),abandoned.end(),
                       [&](const AbandonedRecord& record) { return record.details.id == identifier; });
}

bool WorkerBank::canStart(unsigned additional) {
    prune();
    return abandoned.size() + activeCount() + additional <= maxWorkers;
}

std::array<bool,2> WorkerBank::stopAll(std::unique_ptr<OutputDevice>* reclaimed) {
    return stopAll(reclaimed,std::chrono::steady_clock::now() + boundMs);
}

std::array<bool,2> WorkerBank::stopAll(std::unique_ptr<OutputDevice>* reclaimed,
                                       std::chrono::steady_clock::time_point deadline) {
    std::array<bool,2> timedOut{};
    for (auto& worker : workers)
        if (worker) worker->requestStop();
    for (unsigned p = 0; p < workers.size(); ++p) {
        if (!workers[p]) continue;
        std::unique_ptr<OutputDevice> healthy;
        if (workers[p]->waitUntil(deadline,healthy)) {
            if (reclaimed) reclaimed[p] = std::move(healthy);
        } else {
            auto token = workers[p]->abandon();
            abandoned.push_back({token,workers[p]->info()});
            timedOut[p] = true;
        }
        workers[p].reset();
    }
    return timedOut;
}
} // namespace fb::midi
