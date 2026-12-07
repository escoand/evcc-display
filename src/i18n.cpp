#include "i18n.hpp"

#include <algorithm>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace evcc {
Language parse_language(const std::string& value) {
    if(value == "en") return Language::English;
    if(value == "de") return Language::German;
    throw std::invalid_argument("Unsupported language '" + value + "'; use en or de");
}

const char* translate(Text text, Language language) {
    const auto choose = [language](const char* english, const char* german) {
        switch(language) {
            case Language::English: return english;
            case Language::German: return german;
        }
        throw std::logic_error("Invalid language");
    };
    switch(text) {
        case Text::Connecting: return choose("Connecting to evcc...", "Verbindung zu evcc...");
        case Text::NoData: return choose("No data yet", "Noch keine Daten");
        case Text::Demo: return choose("DEMO - no charger commands", "DEMO - keine Ladebefehle");
        case Text::Connected: return choose("evcc connected", "Mit evcc verbunden");
        case Text::Offline: return choose("OFFLINE - ", "OFFLINE - ");
        case Text::Stale: return choose("STALE DATA - waiting for evcc", "VERALTETE DATEN - warte auf evcc");
        case Text::Applying: return choose("Applying mode - waiting for evcc confirmation...",
                                          "Lademodus wird gesetzt - warte auf evcc...");
        case Text::InvalidCommand: return choose("UI error: invalid mode command", "UI-Fehler: ung\u00fcltiger Ladebefehl");
        case Text::ModeUnavailable: return choose("Mode unavailable: wait for a fresh evcc connection",
                                                 "Lademodus nicht verf\u00fcgbar: warte auf evcc");
        case Text::LastKnown: return choose("Last known data - controls disabled", "Letzte Daten - Bedienung gesperrt");
        case Text::Vehicle: return choose("Vehicle", "Fahrzeug");
        case Text::NoVehicle: return choose("No vehicle connected", "Kein Fahrzeug verbunden");
        case Text::Surplus: return choose("Available surplus (battery priority respected)",
                                         "Verf\u00fcgbarer \u00dcberschuss (Batterievorrang)");
        case Text::Energy: return choose("ENERGY", "ENERGIE");
        case Text::Home: return choose("HOME", "HAUS");
        case Text::Duration: return choose("DURATION", "DAUER");
        case Text::Solar: return choose("Solar", "Solar");
        case Text::SolarMetric: return choose("SOLAR", "SOLAR");
        case Text::AverageSolar: return choose("AVG. SOLAR", "MITTL. SOLAR");
        case Text::Battery: return choose("BATTERY", "BATTERIE");
        case Text::SiteSupply: return choose("SITE SUPPLY", "VERSORGUNG IM HAUS");
        case Text::Smart: return choose("Smart", "Smart");
        case Text::Slow: return choose("Slow", "Langsam");
        case Text::Fast: return choose("Fast", "Schnell");
        case Text::Off: return choose("Off", "Aus");
        case Text::SmartDetail: return choose("Solar, tariff & plan", "Solar, Tarif & Ladeplan");
        case Text::SlowDetail: return choose("Always charge", "Immer laden");
        case Text::FastDetail: return choose("Full power", "Volle Leistung");
        case Text::BatteryIn: return choose("In", "Laden");
        case Text::BatteryOut: return choose("Out", "Entladen");
        case Text::Grid: return choose("Grid", "Netz");
        case Text::Export: return choose("Export", "Export");
        case Text::ChargingOff: return choose("Charging is switched off", "Laden ausgeschaltet");
        case Text::Charging: return choose("Charging", "Ladevorgang");
        case Text::SolarReady: return choose("Solar ready - starts in ", "Solar bereit - Start in ");
        case Text::WaitingSmart: return choose("Waiting for solar, tariff or plan", "Warte auf Solar, Tarif oder Ladeplan");
        case Text::WaitingVehicle: return choose("Connected - waiting for vehicle", "Verbunden - warte auf Fahrzeug");
        case Text::ModeNotConfirmed: return choose("evcc did not confirm ", "Keine evcc-Best\u00e4tigung f\u00fcr ");
        case Text::ModeFailed: return choose("Mode change failed: ", "Lademodus fehlgeschlagen: ");
        case Text::DemoUnreachable: return choose("Demo: evcc is unreachable", "Demo: evcc ist nicht erreichbar");
    }
    throw std::logic_error("Invalid translation key");
}

std::string decimal_text(std::optional<double> value, const char* unit, Language language, int digits) {
    if(!value) return "--";
    std::ostringstream result;
    result.imbue(std::locale::classic());
    result << std::fixed << std::setprecision(digits) << *value;
    auto number = result.str();
    if(language == Language::German) std::replace(number.begin(), number.end(), '.', ',');
    return number + unit;
}
}
