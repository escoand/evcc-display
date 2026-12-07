#include "model.hpp"
#include "options.hpp"

#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition, const char* message) {
    if(!condition) throw std::runtime_error(message);
}
template<typename Function> void rejects(Function function, const char* message) {
    bool rejected = false;
    try { function(); }
    catch(const std::exception&) { rejected = true; }
    check(rejected, message);
}
}

int main() {
    try {
        using namespace evcc;
        auto point = nlohmann::json{
            {"title", "Garage"}, {"connected", true}, {"charging", true},
            {"chargePower", 7400}, {"mode", "smart"}, {"alwaysCharge", "off"},
            {"vehicleSoc", -1}, {"chargedEnergy", 12800}, {"chargeDuration", 6240},
            {"sessionSolarPercentage", 72}};
        nlohmann::json document{{"loadpoints", {point}}, {"pv", {{"power", 5900}}},
                                {"battery", {{"soc", 78}, {"power", -200}}}};
        auto state = parse_state(document, 1);
        check(state.mode == Mode::Smart && state.pv_power == 5900, "Modern state parsing");
        check(!state.vehicle_soc && !state.grid_power, "Unknown readings must stay absent");
        check(state.battery_soc == 78 && state.battery_power == -200, "Battery sign and SoC");
        check(state.energy == 12.8, "Session energy must convert Wh to kWh");
        state.grid_power = -300;
        state.priority_soc = 80;
        check(surplus_power(state) == 300, "Battery below priority is not available surplus");
        state.priority_soc = 50;
        check(surplus_power(state) == 500, "Battery above priority can yield charging power");
        state.grid_power = 400;
        check(surplus_power(state) == 0, "Import offsets available surplus");
        check(parse_state({{"result", document}}, 1).charge_power == 7400, "Result wrapper");
        rejects([&] { parse_state(document, 2); }, "Missing loadpoint must fail");
        rejects([&] { parse_state(document, 0); }, "Zero loadpoint must fail");
        document["loadpoints"][0]["chargePower"] = "7400";
        rejects([&] { parse_state(document, 1); }, "Wrong type must fail");
        document["loadpoints"][0] = point;
        document["loadpoints"][0]["alwaysCharge"] = "once";
        state = parse_state(document, 1);
        check(state.mode == Mode::Slow && !mode_matches(state, Mode::Slow), "Once is not persistent Slow");
        const auto paths = mode_paths(state, 2, Mode::Slow);
        check(paths == std::vector<std::string>{"/api/loadpoints/2/alwayscharge/on",
              "/api/loadpoints/2/mode/smart"}, "Modern mode command ordering");
        point.erase("alwaysCharge");
        point["mode"] = "minpv";
        document = {{"loadpoints", {point}}, {"pvPower", 2500}};
        state = parse_state(document, 1);
        check(!state.modern_api && state.mode == Mode::Slow && state.pv_power == 2500, "Legacy state");
        check(mode_paths(state, 1, Mode::Smart).at(0) == "/api/loadpoints/1/mode/pv", "Legacy command");
        point["mode"] = "unexpected";
        document["loadpoints"][0] = point;
        rejects([&] { parse_state(document, 1); }, "Unknown modes must fail");
        Snapshot snapshot;
        const auto now = std::chrono::steady_clock::now();
        check(is_stale(snapshot, now), "Empty snapshot is stale");
        snapshot.state = demo_state("waiting", Mode::Smart);
        snapshot.updated = now;
        check(!is_stale(snapshot, now + std::chrono::milliseconds(9999)), "Fresh threshold");
        check(is_stale(snapshot, now + std::chrono::seconds(10)), "Exact stale threshold");
        check(status_text(*snapshot.state).find("0:45") != std::string::npos, "Countdown formatting");
        check(!demo_state("idle", Mode::Fast).charging, "Idle demo must not charge");
        check(!demo_state("charging", Mode::Off).charging, "Off demo must not charge");
        char program[] = "display", flag[] = "--loadpoint", invalid[] = "1junk";
        char* args[]{program, flag, invalid};
        rejects([&] { parse_options(3, args); }, "CLI must reject partial integers");
        std::cout << "Model parsing, modes, demo, CLI and stale-boundary checks passed\n";
        return 0;
    } catch(const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
