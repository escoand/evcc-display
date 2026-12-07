#include "model.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace evcc {
namespace {
std::optional<double> number(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if(it == object.end() || it->is_null()) return std::nullopt;
    if(!it->is_number()) throw std::runtime_error(std::string("Invalid numeric field: ") + key);
    const double value = it->get<double>();
    if(!std::isfinite(value)) throw std::runtime_error(std::string("Non-finite field: ") + key);
    return value;
}

std::optional<double> percentage(const nlohmann::json& object, const char* key) {
    const auto value = number(object, key);
    if(!value || *value < 0 || *value > 100) return std::nullopt;
    return value;
}

std::optional<double> meter(const nlohmann::json& root, const char* group, const char* legacy) {
    const auto it = root.find(group);
    if(it != root.end() && it->is_object()) return number(*it, "power");
    return number(root, legacy);
}
}

State parse_state(const nlohmann::json& document, int loadpoint) {
    const auto& root = document.contains("result") ? document.at("result") : document;
    const auto& points = root.at("loadpoints");
    if(!points.is_array() || loadpoint < 1 || static_cast<std::size_t>(loadpoint) > points.size())
        throw std::runtime_error("Configured loadpoint is missing from /api/state");
    const auto& point = points.at(static_cast<std::size_t>(loadpoint - 1));
    State state;
    state.title = point.at("title").get<std::string>();
    state.connected = point.at("connected").get<bool>();
    state.charging = point.at("charging").get<bool>();
    const auto power = number(point, "chargePower");
    if(!power || *power < 0) throw std::runtime_error("Missing or negative chargePower");
    state.charge_power = *power;
    state.raw_mode = point.at("mode").get<std::string>();
    state.modern_api = point.contains("alwaysCharge") || state.raw_mode == "smart";
    state.always_charge = point.value("alwaysCharge", std::string{});
    if(state.raw_mode == "now") state.mode = Mode::Fast;
    else if(state.raw_mode == "off") state.mode = Mode::Off;
    else if(state.raw_mode == "pv") state.mode = Mode::Smart;
    else if(state.raw_mode == "minpv") state.mode = Mode::Slow;
    else if(state.raw_mode == "smart") {
        if(state.always_charge != "off" && state.always_charge != "on" && state.always_charge != "once")
            throw std::runtime_error("Missing or unsupported alwaysCharge in smart mode");
        state.mode = state.always_charge == "off" ? Mode::Smart : Mode::Slow;
    } else throw std::runtime_error("Unsupported evcc mode: " + state.raw_mode);
    state.vehicle = point.value("vehicleTitle", std::string{});
    state.vehicle_soc = percentage(point, "vehicleSoc");
    const auto energy_wh = number(point, "chargedEnergy");
    if(energy_wh) state.energy = *energy_wh / 1000.0;
    state.duration = number(point, "chargeDuration");
    state.solar_percentage = percentage(point, "sessionSolarPercentage");
    state.pv_action = point.value("pvAction", std::string{});
    state.pv_remaining = number(point, "pvRemaining").value_or(0);
    state.pv_power = meter(root, "pv", "pvPower");
    state.grid_power = meter(root, "grid", "gridPower");
    state.battery_power = meter(root, "battery", "batteryPower");
    state.home_power = number(root, "homePower");
    state.priority_soc = percentage(root, "prioritySoc");
    if(root.contains("battery") && root.at("battery").is_object())
        state.battery_soc = percentage(root.at("battery"), "soc");
    else state.battery_soc = percentage(root, "batterySoc");
    return state;
}

std::vector<std::string> mode_paths(const State& state, int loadpoint, Mode mode) {
    if(loadpoint < 1) throw std::invalid_argument("Loadpoint must be positive");
    const auto base = "/api/loadpoints/" + std::to_string(loadpoint);
    if(mode == Mode::Off) return {base + "/mode/off"};
    if(mode == Mode::Fast) return {base + "/mode/now"};
    if(!state.modern_api) return {base + (mode == Mode::Smart ? "/mode/pv" : "/mode/minpv")};
    return {base + (mode == Mode::Smart ? "/alwayscharge/off" : "/alwayscharge/on"),
            base + "/mode/smart"};
}

bool mode_matches(const State& state, Mode mode) {
    if(state.mode != mode) return false;
    // "once" is not the persistent always-charge setting requested by Slow.
    return mode != Mode::Slow || !state.modern_api || state.always_charge == "on";
}

bool is_stale(const Snapshot& snapshot, std::chrono::steady_clock::time_point now) {
    return !snapshot.state || now - snapshot.updated >= std::chrono::seconds(10);
}

std::string mode_name(Mode mode, Language language) {
    switch(mode) {
        case Mode::Smart: return translate(Text::Smart, language);
        case Mode::Slow: return translate(Text::Slow, language);
        case Mode::Fast: return translate(Text::Fast, language);
        case Mode::Off: return translate(Text::Off, language);
    }
    throw std::logic_error("Invalid mode");
}

std::string status_text(const State& state, Language language) {
    if(!state.connected) return translate(Text::NoVehicle, language);
    if(state.mode == Mode::Off) return translate(Text::ChargingOff, language);
    if(state.charging) return translate(Text::Charging, language);
    if(state.pv_action == "enable" && state.pv_remaining > 0) {
        const auto seconds = static_cast<int>(std::min(state.pv_remaining, 86400.0));
        std::ostringstream text;
        text.imbue(std::locale::classic());
        text << translate(Text::SolarReady, language) << seconds / 60 << ':'
             << std::setfill('0') << std::setw(2) << seconds % 60;
        return text.str();
    }
    if(state.mode == Mode::Smart) return translate(Text::WaitingSmart, language);
    return translate(Text::WaitingVehicle, language);
}

std::string power_text(const std::optional<double>& watts, Language language) {
    return decimal_text(watts ? std::optional<double>(*watts / 1000.0) : std::nullopt, " kW", language);
}

std::optional<double> surplus_power(const State& state) {
    // Adapted from upstream ui.cpp surplus(); MIT, Tobias Marks and contributors.
    const bool battery_yields = state.battery_soc && state.priority_soc &&
                                *state.battery_soc >= *state.priority_soc;
    const double battery = battery_yields ? state.battery_power.value_or(0)
        : std::max(0.0, state.battery_power.value_or(0));
    if(state.grid_power) return std::max(0.0, -(*state.grid_power + battery));
    if(state.pv_power && state.home_power)
        return std::max(0.0, *state.pv_power - *state.home_power);
    return std::nullopt;
}

State demo_state(const std::string& scenario, Mode mode) {
    State state;
    state.title = "Garage";
    state.vehicle = "Family EV";
    state.raw_mode = mode == Mode::Fast ? "now" : mode == Mode::Off ? "off" : "smart";
    state.always_charge = mode == Mode::Slow ? "on" : "off";
    state.mode = mode;
    state.connected = scenario != "idle";
    state.charging = state.connected && scenario != "waiting" && mode != Mode::Off;
    state.charge_power = state.charging ? (mode == Mode::Fast ? 11000 : 7400) : 0;
    state.vehicle_soc = 64;
    state.battery_soc = 78;
    state.priority_soc = 50;
    state.pv_power = 5900;
    state.home_power = 900;
    state.battery_power = state.charging ? 300 : -4700;
    state.grid_power = state.charging ? state.charge_power - 5300 : -300;
    state.energy = 12.8;
    state.duration = 6240;
    state.solar_percentage = 72;
    if(scenario == "waiting") {
        state.pv_action = "enable";
        state.pv_remaining = 45;
    }
    return state;
}
}
