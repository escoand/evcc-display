#pragma once

#include <optional>
#include <string>

namespace evcc {
enum class Language { English, German };
enum class Text {
    Connecting, NoData, Demo, Connected, Offline, Stale, Applying,
    InvalidCommand, ModeUnavailable, LastKnown, Vehicle, NoVehicle, Surplus,
    Energy, Home, Duration, Solar, SolarMetric, AverageSolar, Battery, SiteSupply,
    Smart, Slow, Fast, Off, SmartDetail, SlowDetail, FastDetail,
    BatteryIn, BatteryOut, Grid, Export, ChargingOff, Charging,
    SolarReady, WaitingSmart, WaitingVehicle, ModeNotConfirmed, ModeFailed,
    DemoUnreachable
};

Language parse_language(const std::string& value);
const char* translate(Text text, Language language);
std::string decimal_text(std::optional<double> value, const char* unit,
                         Language language, int digits = 1);
}
