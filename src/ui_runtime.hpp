#pragma once

#include <lvgl.h>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace evcc {
enum class FontRole : size_t {
    Text16,
    Small18,
    Body22,
    Heading24,
    Title26,
    Unit32,
    Power112,
    Icon72,
    Count
};

class UiRuntime {
public:
    UiRuntime();
    ~UiRuntime();
    UiRuntime(const UiRuntime&) = delete;
    UiRuntime& operator=(const UiRuntime&) = delete;
    const lv_font_t* font(FontRole role) const { return role_fonts_[static_cast<size_t>(role)]; }
private:
    struct FontDeleter {
        void operator()(lv_font_t* font) const;
    };
    lv_font_t* load_font(const std::string& path, uint32_t size);
    std::vector<std::unique_ptr<lv_font_t, FontDeleter>> fonts_;
    std::array<const lv_font_t*, static_cast<size_t>(FontRole::Count)> role_fonts_{};
};
}
