#include "platform.hpp"

#include <stdexcept>
#if BACKEND_SDL || BACKEND_WASM
#include <SDL2/SDL.h>
#endif

namespace evcc {
lv_display_t* create_display(const Options& options) {
#if BACKEND_SDL || BACKEND_WASM
    if(!options.drm_device.empty() || !options.touch_device.empty() ||
       options.connector != -1 || options.touch_swap)
        throw std::invalid_argument("DRM/touch options require a DRM build");
    auto* display = lv_sdl_window_create(800, 480);
    if(!display) throw std::runtime_error("Unable to create SDL window");
    lv_sdl_window_set_title(display, "evcc Display");
    auto* pointer = lv_sdl_mouse_create();
    if(!pointer) throw std::runtime_error("Unable to create SDL pointer input");
    lv_indev_set_display(pointer, display);
    return display;
#else
    if(!options.screenshot.empty())
        throw std::invalid_argument("--screenshot is supported by SDL builds only");
    if(options.touch_device.empty())
        throw std::invalid_argument("DRM requires --touch-device /dev/input/...");
    auto* display = lv_linux_drm_create();
    if(!display) throw std::runtime_error("Unable to create DRM display");
    std::string device = options.drm_device;
    if(device.empty()) {
        char* found = lv_linux_drm_find_device_path();
        if(!found) throw std::runtime_error("No suitable DRM card found; set --drm-device");
        device = found;
        lv_free(found);
    }
    lv_linux_drm_set_file(display, device.c_str(), options.connector);
    if(!lv_display_get_buf_active(display))
        throw std::runtime_error("DRM did not initialize buffers; check card, connector and DRM ownership");
    if(lv_display_get_horizontal_resolution(display) != 800 ||
       lv_display_get_vertical_resolution(display) != 480)
        throw std::runtime_error("This dashboard requires an 800 x 480 display mode");
    auto* touch = lv_evdev_create(LV_INDEV_TYPE_POINTER, options.touch_device.c_str());
    if(!touch) throw std::runtime_error("Unable to open configured evdev touchscreen");
    lv_evdev_set_swap_axes(touch, options.touch_swap);
    lv_indev_set_display(touch, display);
    return display;
#endif
}

bool display_is_open(lv_display_t* display) {
    return lv_display_get_next(nullptr) == display;
}

void save_screenshot(lv_display_t* display, const std::string& path) {
#if BACKEND_SDL || BACKEND_WASM
    auto* renderer = static_cast<SDL_Renderer*>(lv_sdl_window_get_renderer(display));
    auto* surface = SDL_CreateRGBSurfaceWithFormat(0, 800, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    if(!surface) throw std::runtime_error(std::string("Screenshot allocation failed: ") + SDL_GetError());
    const int read = SDL_RenderReadPixels(renderer, nullptr, surface->format->format,
                                         surface->pixels, surface->pitch);
    const int saved = read == 0 ? SDL_SaveBMP(surface, path.c_str()) : -1;
    SDL_FreeSurface(surface);
    if(saved != 0) throw std::runtime_error(std::string("Screenshot failed: ") + SDL_GetError());
#else
    (void)display;
    (void)path;
    throw std::runtime_error("Screenshots require SDL");
#endif
}
}
