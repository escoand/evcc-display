#pragma once

#include "options.hpp"
#include <lvgl.h>

namespace evcc {
lv_display_t* create_display(const Options& options);
bool display_is_open(lv_display_t* display);
void save_screenshot(lv_display_t* display, const std::string& path);
}
