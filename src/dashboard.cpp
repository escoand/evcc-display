#include "dashboard.hpp"
#include "icons.h"
#include "ui_runtime.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace evcc {
namespace {
constexpr uint32_t background = 0x010322;
constexpr uint32_t panel = 0x151630;
constexpr uint32_t white = 0xffffff;
constexpr uint32_t muted = 0xb5b6c3;
constexpr uint32_t green = 0x0fde41;
constexpr uint32_t amber = 0xff9000;
constexpr uint32_t grid = 0x93949e;
constexpr uint32_t battery_green = 0x0ba631;

struct ModeButton {
    const char* name;
    Mode mode;
    Text title;
    Text detail;
    int x;
};

constexpr ModeButton mode_buttons[] = {
    {"smart", Mode::Smart, Text::Smart, Text::SmartDetail, 5},
    {"slow", Mode::Slow, Text::Slow, Text::SlowDetail, 253},
    {"fast", Mode::Fast, Text::Fast, Text::FastDetail, 501},
};

std::string duration(std::optional<double> seconds) {
    if(!seconds || *seconds < 0 || *seconds > 1e9) return "--";
    const auto minutes = static_cast<long long>(*seconds / 60);
    std::ostringstream result;
    result.imbue(std::locale::classic());
    result << minutes / 60 << "h " << std::setfill('0') << std::setw(2) << minutes % 60 << "m";
    return result.str();
}

void name(lv_obj_t* object, const char* value) {
    if(!object) throw std::runtime_error(std::string("UI: unable to create ") + value);
    lv_obj_set_name(object, value);
}

lv_obj_t* object(lv_obj_t* parent, const char* object_name, int x, int y, int width, int height) {
    auto* result = lv_obj_create(parent);
    name(result, object_name);
    lv_obj_remove_style_all(result);
    lv_obj_set_pos(result, x, y);
    lv_obj_set_size(result, width, height);
    lv_obj_set_scrollable(result, false);
    lv_obj_set_style_border_width(result, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(result, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(result, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(result, LV_OPA_TRANSP, LV_PART_MAIN);
    return result;
}

lv_obj_t* label(lv_obj_t* parent, const char* object_name, const char* text, const lv_font_t* font,
                uint32_t color, int x, int y, int width, int height,
                lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    auto* result = lv_label_create(parent);
    name(result, object_name);
    lv_obj_remove_style_all(result);
    lv_label_set_text(result, text);
    lv_label_set_long_mode(result, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(result, x, y);
    lv_obj_set_size(result, width, height);
    lv_obj_set_style_text_font(result, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(result, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_align(result, align, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(result, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(result, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(result, false);
    return result;
}

void set_text(lv_obj_t* target, const std::string& value) {
    lv_label_set_text(target, value.c_str());
}

lv_obj_t* bar(lv_obj_t* parent, const char* object_name, uint32_t color) {
    auto* result = lv_bar_create(parent);
    name(result, object_name);
    lv_obj_remove_style_all(result);
    lv_obj_set_size(result, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(result, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_color(result, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(result, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(result, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(result, 0, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(result, 0, LV_PART_MAIN);
    lv_bar_set_range(result, 0, 1000);
    lv_bar_set_value(result, 0, LV_ANIM_OFF);
    lv_obj_set_clickable(result, false);
    lv_obj_set_scrollable(result, false);
    return result;
}
}

Dashboard::Dashboard(Worker& worker, const UiRuntime& runtime, bool demo, Language language)
    : worker_(worker), runtime_(runtime), demo_(demo), language_(language) {
    const auto* text_font = runtime_.font(FontRole::Text16);
    const auto* small_font = runtime_.font(FontRole::Small18);
    const auto* body_font = runtime_.font(FontRole::Body22);
    const auto* heading_font = runtime_.font(FontRole::Heading24);
    const auto* title_font = runtime_.font(FontRole::Title26);
    const auto* unit_font = runtime_.font(FontRole::Unit32);
    const auto* power_font = runtime_.font(FontRole::Power112);
    const auto* icon_font = runtime_.font(FontRole::Icon72);

    previous_screen_ = lv_screen_active();
    screen_ = lv_obj_create(nullptr);
    name(screen_, "dashboard");
    lv_obj_remove_style_all(screen_);
    lv_obj_set_size(screen_, 800, 480);
    lv_obj_set_scrollable(screen_, false);
    lv_obj_set_style_bg_color(screen_, lv_color_hex(background), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(screen_, 0, LV_PART_MAIN);

    title_ = label(screen_, "title", "Garage", title_font, white, 28, 18, 420, 32);
    battery_ = label(screen_, "battery", "", title_font, muted, 492, 18, 172, 32, LV_TEXT_ALIGN_RIGHT);
    clock_ = label(screen_, "clock", "", title_font, muted, 688, 18, 88, 32, LV_TEXT_ALIGN_RIGHT);
    connection_ = label(screen_, "connection", "", text_font, muted, 24, 52, 752, 24, LV_TEXT_ALIGN_CENTER);
    vehicle_ = label(screen_, "vehicle", "", body_font, muted, 24, 77, 752, 27, LV_TEXT_ALIGN_CENTER);

    auto* charge = object(screen_, "charge", 24, 104, 752, 110);
    lv_obj_set_flex_flow(charge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(charge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(charge, 12, LV_PART_MAIN);
    power_ = label(charge, "power", "--", power_font, muted, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    unit_ = label(charge, "unit", "kW", unit_font, muted, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    icon_ = label(charge, "icon", "", icon_font, green, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_bottom(unit_, power_font->base_line - unit_font->base_line, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(icon_,
        power_font->base_line - icon_font->base_line + icon_font->line_height / 9, LV_PART_MAIN);

    status_ = label(screen_, "status", "", body_font, muted, 24, 219, 752, 28, LV_TEXT_ALIGN_CENTER);

    auto* flow = object(screen_, "flow", 24, 254, 752, 38);
    lv_obj_set_style_radius(flow, 19, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(flow, true, LV_PART_MAIN);
    lv_obj_set_style_bg_color(flow, lv_color_hex(panel), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(flow, LV_OPA_COVER, LV_PART_MAIN);
    flow_grid_ = bar(flow, "grid", grid);
    flow_battery_ = bar(flow, "battery", battery_green);
    flow_solar_ = bar(flow, "solar", green);
    auto* readings = object(flow, "readings", 0, 0, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(readings, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(readings, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(readings, 8, LV_PART_MAIN);
    lv_obj_set_clickable(readings, false);
    source_solar_ = label(readings, "source_solar", "", body_font, background,
                          0, 0, 234, LV_PCT(100), LV_TEXT_ALIGN_CENTER);
    source_battery_ = label(readings, "source_battery", "", body_font, background,
                            0, 0, 234, LV_PCT(100), LV_TEXT_ALIGN_CENTER);
    source_grid_ = label(readings, "source_grid", "", body_font, background,
                         0, 0, 234, LV_PCT(100), LV_TEXT_ALIGN_CENTER);
    site_supply_ = label(screen_, "site_supply", "", text_font, muted, 24, 297, 752, 24, LV_TEXT_ALIGN_CENTER);

    auto* summary = object(screen_, "summary", 24, 324, 752, 64);
    const auto make_metric = [&](const char* key, int x, int width) {
        auto* card = object(summary, key, x, 0, width, 64);
        lv_obj_set_style_radius(card, 16, LV_PART_MAIN);
        lv_obj_set_style_bg_color(card, lv_color_hex(panel), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
        label(card, "label", "", small_font, muted, 14, 6, width - 28, 22);
        label(card, "value", "--", heading_font, white, 14, 29, width - 28, 30);
    };
    make_metric("metric_1", 0, 242);
    make_metric("metric_2", 254, 242);
    make_metric("metric_3", 508, 244);

    auto* modes = object(screen_, "modes", 24, 402, 752, 72);
    lv_obj_set_style_radius(modes, 36, LV_PART_MAIN);
    lv_obj_set_style_border_width(modes, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(modes, lv_color_hex(0x33354f), LV_PART_MAIN);
    lv_obj_set_style_bg_color(modes, lv_color_hex(panel), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(modes, LV_OPA_COVER, LV_PART_MAIN);
    for(const auto& item : mode_buttons) {
        auto* button = object(modes, item.name, item.x, 5, 244, 60);
        lv_obj_set_clickable(button, true);
        lv_obj_set_style_radius(button, 30, LV_PART_MAIN);
        lv_obj_set_style_bg_color(button, lv_color_hex(panel), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x2a2c4c), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_opa(button, LV_OPA_50, LV_PART_MAIN | LV_STATE_DISABLED);
        lv_obj_add_event_cb(button, clicked, LV_EVENT_CLICKED, this);
        label(button, "title", tr(item.title), heading_font, white, 12, 3, 220, 28,
              LV_TEXT_ALIGN_CENTER);
        label(button, "detail", tr(item.detail), small_font, muted, 12, 34, 220, 23,
              LV_TEXT_ALIGN_CENTER);
    }

    const struct InitialLabel {
        lv_obj_t* target;
        Text text;
    } labels[] = {
        {connection_, Text::Connecting}, {vehicle_, Text::NoData},
        {site_supply_, Text::SiteSupply},
    };
    for(const auto& item : labels) set_text(item.target, tr(item.text));
    lv_screen_load(screen_);
}

Dashboard::~Dashboard() {
    if(lv_obj_is_valid(screen_)) {
        if(lv_obj_is_valid(previous_screen_)) lv_screen_load(previous_screen_);
        lv_obj_delete(screen_);
    }
}

void Dashboard::clicked(lv_event_t* event) {
    auto& dashboard = *static_cast<Dashboard*>(lv_event_get_user_data(event));
    auto* target = lv_event_get_current_target_obj(event);
    const char* name = lv_obj_get_name(target);
    std::optional<Mode> mode;
    for(const auto& button : mode_buttons) {
        if(name && std::strcmp(name, button.name) == 0) {
            mode = button.mode;
            break;
        }
    }
    if(!mode) {
        std::cerr << "UI: invalid mode command\n";
        set_text(dashboard.connection_, dashboard.tr(Text::InvalidCommand));
    } else if(!dashboard.worker_.request_mode(*mode)) {
        set_text(dashboard.connection_, dashboard.tr(Text::ModeUnavailable));
    }
}

void Dashboard::update(const Snapshot& snapshot) {
    const bool stale = is_stale(snapshot, std::chrono::steady_clock::now());
    const bool healthy = !stale && snapshot.network_error.empty();
    const auto time = std::time(nullptr);
    const auto* local = std::localtime(&time);
    char clock[8]{};
    if(local) std::strftime(clock, sizeof(clock), "%H:%M", local);
    set_text(clock_, clock);
    std::string connection = tr(demo_ ? Text::Demo : Text::Connected);
    if(!snapshot.state && snapshot.network_error.empty()) connection = tr(Text::Connecting);
    if(!snapshot.network_error.empty()) connection = std::string(tr(Text::Offline)) + snapshot.network_error;
    else if(stale && snapshot.state) connection = tr(Text::Stale);
    else if(!snapshot.command_error.empty()) connection = snapshot.command_error;
    else if(snapshot.pending) connection = tr(Text::Applying);
    if(demo_ && connection.rfind("DEMO", 0) != 0) connection = "DEMO | " + connection;
    set_text(connection_, connection);
    lv_obj_set_style_text_color(connection_, lv_color_hex(
        !healthy || !snapshot.command_error.empty() ? amber : muted), LV_PART_MAIN);
    lv_obj_set_style_text_color(status_, lv_color_hex(
        !healthy ? amber : (snapshot.state && (!snapshot.state->connected ||
         (!snapshot.state->charging && snapshot.state->mode != Mode::Off)) ? green : muted)), LV_PART_MAIN);
    lv_obj_set_style_text_color(power_, lv_color_hex(muted), LV_PART_MAIN);
    const bool controls_enabled = healthy && !snapshot.pending;
    auto* modes = lv_obj_get_child_by_name(screen_, "modes");
    for(const auto& item : mode_buttons) {
        auto* button = lv_obj_get_child_by_name(modes, item.name);
        const bool selected = healthy && snapshot.state && snapshot.state->mode == item.mode;
        lv_obj_set_style_bg_color(button, lv_color_hex(selected ? white : panel), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(button, selected ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_state(button, LV_STATE_DISABLED, !controls_enabled);
        const auto color = selected ? background : white;
        const auto detail_color = selected ? background : muted;
        lv_obj_set_style_text_color(lv_obj_get_child_by_name(button, "title"), lv_color_hex(color), LV_PART_MAIN);
        lv_obj_set_style_text_color(lv_obj_get_child_by_name(button, "detail"),
                                    lv_color_hex(detail_color), LV_PART_MAIN);
    }
    if(!snapshot.state) return;
    const auto& state = *snapshot.state;
    lv_obj_set_style_text_color(power_, lv_color_hex(
        healthy && (!state.connected || state.charging) ? white : muted), LV_PART_MAIN);
    set_text(title_, state.title);
    set_text(battery_, ICON_BATTERY "  " + decimal_text(state.battery_soc, "%", language_, 0));
    set_text(vehicle_, state.connected
        ? ICON_CAR "  " + (state.vehicle.empty() ? tr(Text::Vehicle) : state.vehicle) +
            " - " + decimal_text(state.vehicle_soc, "%", language_, 0)
        : std::string(ICON_PLUG "  ") + tr(Text::NoVehicle));
    const auto watts = state.connected ? std::optional<double>(state.charge_power) : surplus_power(state);
    set_text(power_, watts ? decimal_text(*watts / 1000.0, "", language_) : "--");
    set_text(icon_, state.connected ? ICON_BOLT : ICON_SUN);
    const bool show_icon = healthy && (!state.connected || state.charging);
    lv_obj_set_hidden(icon_, !show_icon);
    set_text(status_, !healthy ? tr(Text::LastKnown)
        : state.connected ? status_text(state, language_) : tr(Text::Surplus));
    set_text(lv_obj_get_child_by_name(screen_, "summary/metric_1/label"),
             tr(state.connected ? Text::Energy : Text::Home));
    set_text(lv_obj_get_child_by_name(screen_, "summary/metric_2/label"),
             tr(state.connected ? Text::Duration : Text::SolarMetric));
    set_text(lv_obj_get_child_by_name(screen_, "summary/metric_3/label"),
             tr(state.connected ? Text::AverageSolar : Text::Battery));
    set_text(lv_obj_get_child_by_name(screen_, "summary/metric_1/value"),
             state.connected ? decimal_text(state.energy, " kWh", language_)
                             : power_text(state.home_power, language_));
    set_text(lv_obj_get_child_by_name(screen_, "summary/metric_2/value"),
             state.connected ? duration(state.duration) : power_text(state.pv_power, language_));
    set_text(lv_obj_get_child_by_name(screen_, "summary/metric_3/value"),
             state.connected ? decimal_text(state.solar_percentage, "%", language_, 0)
                             : decimal_text(state.battery_soc, "%", language_, 0));
    const double solar = std::max(0.0, state.pv_power.value_or(0));
    const double battery = std::max(0.0, state.battery_power.value_or(0));
    const double grid_power = std::max(0.0, state.grid_power.value_or(0));
    const double total = solar + battery + grid_power;
    lv_bar_set_value(flow_grid_, total > 0 ? 1000 : 0, LV_ANIM_OFF);
    lv_bar_set_value(flow_battery_, total > 0 ? static_cast<int>(1000 * ((solar + battery) / total)) : 0,
                     LV_ANIM_OFF);
    lv_bar_set_value(flow_solar_, total > 0 ? static_cast<int>(1000 * (solar / total)) : 0, LV_ANIM_OFF);
    const auto reading_color = total > 0 ? background : muted;
    for(auto* reading : {source_solar_, source_battery_, source_grid_})
        lv_obj_set_style_text_color(reading, lv_color_hex(reading_color), LV_PART_MAIN);
    set_text(source_solar_, std::string(ICON_SUN "  ") + tr(Text::Solar) + "  " +
             power_text(state.pv_power, language_));
    set_text(source_battery_, std::string(ICON_BATTERY "  ") +
             tr(state.battery_power && *state.battery_power < 0 ? Text::BatteryIn : Text::BatteryOut) + "  " +
             power_text(state.battery_power ? std::optional<double>(std::abs(*state.battery_power)) : std::nullopt,
                        language_));
    set_text(source_grid_, std::string(ICON_GRID "  ") +
             tr(state.grid_power && *state.grid_power < 0 ? Text::Export : Text::Grid) + "  " +
             power_text(state.grid_power ? std::optional<double>(std::abs(*state.grid_power)) : std::nullopt,
                        language_));
}
}
