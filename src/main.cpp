#include "dashboard.hpp"
#include "platform.hpp"
#include "ui_runtime.hpp"

#include <algorithm>
#include <csignal>
#include <cstring>
#include <iostream>
#include <thread>

namespace {
volatile std::sig_atomic_t interrupted = 0;
void stop(int) { interrupted = 1; }
uint32_t ticks() {
    const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
}
}

int main(int argc, char** argv) {
    for(int i = 1; i < argc; ++i) {
        if(std::strcmp(argv[i], "--help") == 0) {
            std::cout << evcc::usage();
            return 0;
        }
    }
    try {
        const auto options = evcc::parse_options(argc, argv);
        std::signal(SIGINT, stop);
        std::signal(SIGTERM, stop);
        evcc::UiRuntime runtime;
        auto* display = evcc::create_display(options);
        lv_tick_set_cb(ticks);
        {
            evcc::Worker worker(options);
            evcc::Dashboard dashboard(worker, runtime, options.demo, options.language);
            const auto start = std::chrono::steady_clock::now();
            auto next_update = start;
            std::clog << "Display ready: 800x480 " << (options.demo ? "DEMO" : "LIVE") << '\n';
            while(!interrupted && evcc::display_is_open(display)) {
                const auto now = std::chrono::steady_clock::now();
                if(now >= next_update) {
                    dashboard.update(worker.snapshot());
                    next_update = now + std::chrono::milliseconds(100);
                }
                const auto delay = lv_timer_handler();
                if(!evcc::display_is_open(display)) break;
                if(options.run_for > 0 && now - start >= std::chrono::seconds(options.run_for)) {
                    if(!options.screenshot.empty()) evcc::save_screenshot(display, options.screenshot);
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(std::min(delay, 10u)));
            }
        }
        return 0;
    } catch(const std::exception& exception) {
        std::cerr << "evcc-display: " << exception.what() << '\n';
        return 1;
    }
}
