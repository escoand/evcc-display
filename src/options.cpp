#include "options.hpp"

#include <charconv>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace evcc {
namespace {
int positive(const std::string& text, const std::string& flag) {
    int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if(result.ec != std::errc{} || result.ptr != text.data() + text.size() || value < 1)
        throw std::invalid_argument(flag + " requires a positive integer");
    return value;
}
}

Options parse_options(int argc, char** argv) {
    Options result;
    std::string language = "en";
    if(const char* value = std::getenv("EVCC_LANGUAGE")) language = value;
    if(const char* key = std::getenv("EVCC_API_KEY")) result.api_key = key;
    if(const char* url = std::getenv("EVCC_URL")) {
        result.url = url;
        result.demo = false;
    }
    for(int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        const auto argument = [&]() -> std::string {
            if(i + 1 >= argc) throw std::invalid_argument("Missing value for " + flag);
            return argv[++i];
        };
        if(flag == "--demo") result.demo = true;
        else if(flag == "--url") { result.url = argument(); result.demo = false; }
        else if(flag == "--loadpoint") result.loadpoint = positive(argument(), flag);
        else if(flag == "--demo-state") result.demo_scenario = argument();
        else if(flag == "--language") language = argument();
        else if(flag == "--drm-device") result.drm_device = argument();
        else if(flag == "--connector") result.connector = positive(argument(), flag);
        else if(flag == "--touch-device") result.touch_device = argument();
        else if(flag == "--touch-swap") result.touch_swap = true;
        else if(flag == "--run-for") result.run_for = positive(argument(), flag);
        else if(flag == "--screenshot") result.screenshot = argument();
        else throw std::invalid_argument("Unknown option: " + flag);
    }
    result.language = parse_language(language);
    if(result.demo_scenario != "charging" && result.demo_scenario != "idle" &&
       result.demo_scenario != "waiting" && result.demo_scenario != "offline")
        throw std::invalid_argument("--demo-state must be charging, idle, waiting or offline");
    if(!result.screenshot.empty() && result.run_for == 0)
        throw std::invalid_argument("--screenshot requires --run-for");
    if(!result.demo) {
        while(!result.url.empty() && result.url.back() == '/') result.url.pop_back();
        if(result.url.rfind("http://", 0) != 0 && result.url.rfind("https://", 0) != 0)
            throw std::invalid_argument("evcc URL must start with http:// or https://");
        const auto host = result.url.substr(result.url.find("://") + 3);
        if(host.empty() || host.find_first_of("/?#@ \r\n\t") != std::string::npos)
            throw std::invalid_argument("Use an evcc origin such as http://evcc.local:7070 (no path or credentials)");
    }
    if(result.api_key.find_first_of("\r\n") != std::string::npos)
        throw std::invalid_argument("Invalid EVCC_API_KEY");
    return result;
}

std::string usage() {
    return
        "evcc-display [--demo | --url http://evcc.local:7070] [options]\n"
        "  --loadpoint N          1-based evcc loadpoint (default 1)\n"
        "  --demo-state STATE     charging | idle | waiting | offline\n"
        "  --language en|de       UI language (default: en; overrides EVCC_LANGUAGE)\n"
        "  --drm-device PATH      DRM card (default: auto-discovery)\n"
        "  --connector N          DRM connector ID (default: first connected)\n"
        "  --touch-device PATH    evdev touchscreen (required for DRM)\n"
        "  --touch-swap           Swap touch X and Y axes\n"
        "  --run-for SECONDS      Exit after a bounded smoke run\n"
        "  --screenshot PATH      Save SDL BMP at end of bounded run\n"
        "Environment: EVCC_URL, EVCC_API_KEY (Bearer token; never logged), EVCC_LANGUAGE.\n";
}
}
