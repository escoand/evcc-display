#include "dashboard.hpp"
#include "icons.h"
#include "ui_runtime.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool condition, const char* message) {
    if(!condition) throw std::runtime_error(message);
}

lv_obj_t* widget(const char* path) {
    lv_obj_update_layout(lv_screen_active());
    auto* result = lv_obj_get_child_by_name(lv_screen_active(), path);
    if(!result) throw std::runtime_error(std::string("Missing UI widget: ") + path);
    return result;
}

std::string text(const char* path) {
    return lv_label_get_text(widget(path));
}

uint32_t background(const char* path) {
    return lv_color_to_u32(lv_obj_get_style_bg_color(widget(path), LV_PART_MAIN)) & 0xffffff;
}

void check_readout_layout() {
    auto* number = widget("charge/power");
    auto* unit = widget("charge/unit");
    auto* icon = widget("charge/icon");
    const int edges = lv_obj_get_x(number) + lv_obj_get_x(icon) + lv_obj_get_width(icon);
    check(std::abs(edges - lv_obj_get_content_width(widget("charge"))) <= 2,
          "Power, unit and icon must remain centered as a group");
    const int number_baseline = lv_obj_get_y(number) + lv_obj_get_height(number) -
        lv_obj_get_style_text_font(number, LV_PART_MAIN)->base_line;
    const int unit_baseline = lv_obj_get_y(unit) + lv_obj_get_height(unit) -
        lv_obj_get_style_pad_bottom(unit, LV_PART_MAIN) -
        lv_obj_get_style_text_font(unit, LV_PART_MAIN)->base_line;
    check(std::abs(number_baseline - unit_baseline) <= 1, "Power and kW baselines must align");
}
}

int main() {
    try {
        evcc::UiRuntime runtime;
        auto* display = lv_display_create(800, 480);
        const auto* body_font = runtime.font(evcc::FontRole::Body22);
        lv_font_glyph_dsc_t glyph{};
        check(lv_font_get_glyph_dsc(body_font, &glyph, 0x20ac, 0) && !glyph.is_placeholder,
              "Original TTF must cover characters beyond the old generated subset");
        check(lv_font_get_glyph_dsc(body_font, &glyph, 0xe000, 0) &&
              glyph.resolved_font == body_font->fallback && !glyph.is_placeholder,
              "Private-use icons must resolve through the matching icon font fallback");
        evcc::Options options;
        evcc::Worker worker(options);
        auto* original_screen = lv_screen_active();
        {
            evcc::Dashboard dashboard(worker, runtime, true);
            dashboard.update({});
            check(lv_obj_has_state(widget("modes/smart"), LV_STATE_DISABLED), "Initial controls must be disabled");
            evcc::Snapshot snapshot;
            snapshot.state = evcc::demo_state("charging", evcc::Mode::Slow);
            snapshot.updated = std::chrono::steady_clock::now();
            snapshot.state->title = "Garage <A & B>";
            dashboard.update(snapshot);
            if(text("title") != "Garage <A & B>")
                throw std::runtime_error("Bound title differs: " + text("title"));
            check(text("charge/power") == "7.4", "Numeric power binding");
            check(text("charge/unit") == "kW", "Separate power unit");
            check(lv_obj_get_style_text_font(widget("charge/power"), LV_PART_MAIN)->line_height >= 90,
                  "Power must use the oversized upstream font");
            check(text("charge/icon") == ICON_BOLT, "Charging uses the upstream bolt icon");
            check_readout_layout();
            check(text("summary/metric_1/value") == "12.8 kWh", "Reusable metric binding");
            check(background("modes/slow") == 0xffffff, "Confirmed Slow must use the white selected pill");
            check(background("modes/smart") == 0x151630, "Smart must not be selected");
            check(!lv_obj_has_state(widget("modes/slow"), LV_STATE_DISABLED), "Healthy controls must be enabled");
            check(lv_bar_get_value(widget("flow/solar")) == 710, "Solar ratio binding");
            check(lv_bar_get_value(widget("flow/battery")) == 746, "Cumulative battery ratio binding");
            snapshot.pending = true;
            dashboard.update(snapshot);
            check(lv_obj_has_state(widget("modes/slow"), LV_STATE_DISABLED), "Pending disables controls");
            check(background("modes/slow") == 0xffffff, "Pending must preserve confirmed mode");
            snapshot.pending = false;
            snapshot.network_error = "Test outage";
            dashboard.update(snapshot);
            check(text("connection").find("OFFLINE - Test outage") != std::string::npos, "Offline banner binding");
            check(lv_obj_has_state(widget("modes/fast"), LV_STATE_DISABLED), "Offline disables controls");
            check(background("modes/slow") == 0x151630, "Offline clears selected styling");
            check(lv_obj_is_hidden(widget("charge/icon")), "Offline hides the live charging icon");
            snapshot.network_error.clear();
            snapshot.state->connected = false;
            snapshot.state->pv_power.reset();
            snapshot.state->grid_power.reset();
            snapshot.state->battery_power.reset();
            snapshot.state->battery_soc.reset();
            dashboard.update(snapshot);
            check(text("summary/metric_1/label") == "HOME", "Idle metric name binding");
            check(text("summary/metric_3/value") == "--", "Missing readings remain unavailable");
            check(lv_bar_get_value(widget("flow/grid")) == 0, "Empty supply hides bar");
            check(!lv_obj_has_state(widget("modes/smart"), LV_STATE_DISABLED), "Recovery enables controls");
            check(text("charge/icon") == ICON_SUN, "Idle uses the upstream sun icon");
            snapshot.state = evcc::demo_state("charging", evcc::Mode::Fast);
            dashboard.update(snapshot);
            check(text("charge/power") == "11.0", "Fast power binding");
            check_readout_layout();
            snapshot.state = evcc::demo_state("waiting", evcc::Mode::Smart);
            dashboard.update(snapshot);
            check(lv_obj_is_hidden(widget("charge/icon")), "Waiting must not show a charging bolt");
        }
        check(lv_screen_active() == original_screen, "Dashboard destruction restores screen");
        lv_display_delete(display);
        std::cout << "Dashboard UI checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
