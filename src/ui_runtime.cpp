#include "ui_runtime.hpp"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

namespace {
const lv_font_t* default_font = nullptr;

std::filesystem::path font_directory() {
    if(const auto* directory = std::getenv("EVCC_FONT_DIR")) {
        if(!*directory) throw std::runtime_error("EVCC_FONT_DIR must not be empty");
        return directory;
    }
    const auto executable = std::filesystem::read_symlink("/proc/self/exe");
    const auto beside_executable = executable.parent_path() / "fonts";
    if(std::filesystem::is_directory(beside_executable)) return beside_executable;
    return executable.parent_path().parent_path() / "share/evcc-display/fonts";
}

}

extern "C" const lv_font_t* evcc_default_font(void) {
    return default_font;
}

namespace evcc {
void UiRuntime::FontDeleter::operator()(lv_font_t* font) const {
    lv_freetype_font_delete(font);
}

lv_font_t* UiRuntime::load_font(const std::string& path, uint32_t size) {
    std::unique_ptr<lv_font_t, FontDeleter> font(lv_freetype_font_create(
        path.c_str(), LV_FREETYPE_FONT_RENDER_MODE_BITMAP, size, LV_FREETYPE_FONT_STYLE_NORMAL));
    if(!font) throw std::runtime_error("Unable to load font: " + path);
    auto* result = font.get();
    fonts_.push_back(std::move(font));
    return result;
}

UiRuntime::UiRuntime() {
    lv_init();
    try {
        const auto directory = font_directory();
        const struct {
            FontRole role;
            const char* file;
            uint32_t size;
            bool icon_fallback;
        } roles[] = {
            {FontRole::Text16, "Montserrat-Medium.ttf", 16, true},
            {FontRole::Small18, "Montserrat-Medium.ttf", 18, true},
            {FontRole::Body22, "Montserrat-Medium.ttf", 22, true},
            {FontRole::Heading24, "Montserrat-SemiBold.ttf", 24, true},
            {FontRole::Title26, "Montserrat-Bold.ttf", 26, true},
            {FontRole::Unit32, "Montserrat-Bold.ttf", 32, true},
            {FontRole::Power112, "Montserrat-Bold.ttf", 112, false},
            {FontRole::Icon72, "evcc-icons.ttf", 72, false},
        };
        for(const auto& role : roles) {
            auto* font = load_font((directory / role.file).string(), role.size);
            if(role.icon_fallback)
                font->fallback = load_font((directory / "evcc-icons.ttf").string(), role.size);
            role_fonts_[static_cast<size_t>(role.role)] = font;
        }
        default_font = role_fonts_[static_cast<size_t>(FontRole::Text16)];
    } catch(...) {
        fonts_.clear();
        lv_deinit();
        throw;
    }
}

UiRuntime::~UiRuntime() {
    // Screens must release their font references before FreeType and its cache.
    while(auto* display = lv_display_get_next(nullptr)) lv_display_delete(display);
    default_font = nullptr;
    fonts_.clear();
    lv_deinit();
}
}
