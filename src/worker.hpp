#pragma once

#include "client.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace evcc {
class Worker {
public:
    explicit Worker(const Options& options);
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    Snapshot snapshot() const;
    bool request_mode(Mode mode);
private:
    void run();
    void publish(State state);
    void network_failure(const std::string& message);
    bool wait(std::chrono::milliseconds duration);
    Options options_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    Snapshot snapshot_;
    std::optional<Mode> request_;
    bool stopping_ = false;
    std::thread thread_;
};
}
