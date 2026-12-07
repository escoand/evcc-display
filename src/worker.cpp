#include "worker.hpp"

#include <iostream>

namespace evcc {
using namespace std::chrono_literals;

Worker::Worker(const Options& options) : options_(options) {
    thread_ = std::thread(&Worker::run, this);
}

Worker::~Worker() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    cv_.notify_all();
    thread_.join();
}

Snapshot Worker::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

bool Worker::request_mode(Mode mode) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(stopping_ || snapshot_.pending || !snapshot_.network_error.empty() ||
           is_stale(snapshot_, std::chrono::steady_clock::now())) return false;
        request_ = mode;
        snapshot_.pending = true;
        snapshot_.command_error.clear();
    }
    cv_.notify_all();
    return true;
}

bool Worker::wait(std::chrono::milliseconds duration) {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait_for(lock, duration, [&] { return stopping_ || request_.has_value(); });
    return !stopping_;
}

void Worker::publish(State state) {
    std::lock_guard<std::mutex> lock(mutex_);
    snapshot_.state = std::move(state);
    snapshot_.updated = std::chrono::steady_clock::now();
    if(!snapshot_.network_error.empty()) std::clog << "evcc connection recovered\n";
    snapshot_.network_error.clear();
}

void Worker::network_failure(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if(snapshot_.network_error != message) std::cerr << message << '\n';
    snapshot_.network_error = message;
}

void Worker::run() {
    try {
        std::optional<Client> client;
        if(!options_.demo) client.emplace(options_);
        Mode demo_mode = Mode::Smart;
        do {
            std::optional<Mode> command;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if(stopping_) return;
                command = request_;
                request_.reset();
            }
            if(options_.demo) {
                if(command) demo_mode = *command;
                if(options_.demo_scenario == "offline") {
                    network_failure(translate(Text::DemoUnreachable, options_.language));
                } else publish(demo_state(options_.demo_scenario, demo_mode));
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    snapshot_.pending = false;
                }
            } else if(command) {
                std::string error;
                try {
                    const auto previous = snapshot();
                    client->set_mode(*previous.state, *command);
                    const auto deadline = std::chrono::steady_clock::now() + 6s;
                    bool confirmed = false;
                    do {
                        auto state = client->fetch();
                        confirmed = mode_matches(state, *command);
                        publish(std::move(state));
                        if(confirmed || std::chrono::steady_clock::now() >= deadline) break;
                        if(!wait(300ms)) return;
                    } while(true);
                    if(!confirmed) error = std::string(translate(Text::ModeNotConfirmed, options_.language)) +
                                           mode_name(*command, options_.language);
                } catch(const std::exception& exception) {
                    error = std::string(translate(Text::ModeFailed, options_.language)) + exception.what();
                    // A two-step command may have changed state before failing.
                    // Read back reality, without retrying any mutation.
                    try { publish(client->fetch()); }
                    catch(const std::exception& refresh_error) { network_failure(refresh_error.what()); }
                }
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    snapshot_.command_error = error;
                    snapshot_.pending = false;
                }
                if(!error.empty()) std::cerr << error << '\n';
            } else {
                try { publish(client->fetch()); }
                catch(const std::exception& exception) { network_failure(exception.what()); }
            }
        } while(wait(3s));
    } catch(const std::exception& exception) {
        network_failure(std::string("evcc worker stopped: ") + exception.what());
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot_.pending = false;
    }
}
}
