#pragma once
#include "i18n.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace evcc {

enum class Mode { Smart, Slow, Fast, Off };

struct State {
    std::string title = "Garage";
    std::string vehicle;
    std::string raw_mode;
    std::string always_charge;
    Mode mode = Mode::Off;
    bool modern_api = true;
    bool connected = false;
    bool charging = false;
    double charge_power = 0;
    std::optional<double> vehicle_soc;
    std::optional<double> battery_soc;
    std::optional<double> priority_soc;
    std::optional<double> pv_power;
    std::optional<double> grid_power;
    std::optional<double> battery_power;
    std::optional<double> home_power;
    std::optional<double> energy;
    std::optional<double> duration;
    std::optional<double> solar_percentage;
    std::string pv_action;
    double pv_remaining = 0;
};

struct Snapshot {
    std::optional<State> state;
    std::chrono::steady_clock::time_point updated{};
    std::string network_error;
    std::string command_error;
    bool pending = false;
};

State parse_state(const nlohmann::json& document, int loadpoint);
State demo_state(const std::string& scenario, Mode mode);
std::vector<std::string> mode_paths(const State& state, int loadpoint, Mode mode);
bool mode_matches(const State& state, Mode mode);
bool is_stale(const Snapshot& snapshot, std::chrono::steady_clock::time_point now);
std::string mode_name(Mode mode, Language language = Language::English);
std::string status_text(const State& state, Language language = Language::English);
std::string power_text(const std::optional<double>& watts, Language language = Language::English);
std::optional<double> surplus_power(const State& state);

}
