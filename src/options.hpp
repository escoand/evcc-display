#pragma once
#include "i18n.hpp"
#include <string>

namespace evcc {
struct Options {
    bool demo = true;
    Language language = Language::English;
    std::string url;
    std::string api_key;
    int loadpoint = 1;
    std::string demo_scenario = "charging";
    std::string drm_device;
    int connector = -1;
    std::string touch_device;
    bool touch_swap = false;
    int run_for = 0;
    std::string screenshot;
};
Options parse_options(int argc, char** argv);
std::string usage();
}
