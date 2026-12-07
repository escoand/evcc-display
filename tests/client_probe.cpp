#include "worker.hpp"

#include <iostream>
#include <thread>

int main(int argc, char** argv) {
    try {
        if(argc != 3) throw std::invalid_argument("Usage: client-probe URL fetch|smart|slow|fast");
        evcc::Options options;
        options.demo = false;
        options.url = argv[1];
        if(const char* key = std::getenv("EVCC_API_KEY")) options.api_key = key;
        const std::string operation = argv[2];
        if(operation == "fetch") {
            evcc::Client client(options);
            const auto state = client.fetch();
            std::cout << nlohmann::json{{"mode", evcc::mode_name(state.mode)}, {"power", state.charge_power}};
            return 0;
        }
        evcc::Worker worker(options);
        const auto initial_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        while(!worker.snapshot().state) {
            const auto snapshot = worker.snapshot();
            if(!snapshot.network_error.empty()) throw std::runtime_error(snapshot.network_error);
            if(std::chrono::steady_clock::now() > initial_deadline) throw std::runtime_error("Initial state timed out");
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        const auto mode = operation == "smart" ? evcc::Mode::Smart :
                          operation == "slow" ? evcc::Mode::Slow : evcc::Mode::Fast;
        if(!worker.request_mode(mode)) throw std::runtime_error("Command rejected locally");
        if(worker.request_mode(mode)) throw std::runtime_error("Duplicate pending command was accepted");
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(13);
        while(worker.snapshot().pending) {
            if(std::chrono::steady_clock::now() > deadline) throw std::runtime_error("Worker command timed out");
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        const auto result = worker.snapshot();
        if(!result.command_error.empty()) throw std::runtime_error(result.command_error);
        if(!result.network_error.empty()) throw std::runtime_error(result.network_error);
        if(!evcc::mode_matches(*result.state, mode)) throw std::runtime_error("Incorrect confirmation");
        std::cout << nlohmann::json{{"mode", evcc::mode_name(result.state->mode)}};
        return 0;
    } catch(const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
