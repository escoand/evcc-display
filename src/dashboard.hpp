#pragma once

#include "worker.hpp"
#include <lvgl.h>

namespace evcc {
class UiRuntime;

class Dashboard {
public:
    Dashboard(Worker& worker, const UiRuntime& runtime, bool demo, Language language = Language::English);
    ~Dashboard();
    Dashboard(const Dashboard&) = delete;
    Dashboard& operator=(const Dashboard&) = delete;
    void update(const Snapshot& snapshot);
private:
    static void clicked(lv_event_t* event);
    const char* tr(Text text) const { return translate(text, language_); }
    Worker& worker_;
    const UiRuntime& runtime_;
    bool demo_;
    Language language_;
    lv_obj_t* previous_screen_ = nullptr;
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* battery_ = nullptr;
    lv_obj_t* clock_ = nullptr;
    lv_obj_t* connection_ = nullptr;
    lv_obj_t* vehicle_ = nullptr;
    lv_obj_t* power_ = nullptr;
    lv_obj_t* unit_ = nullptr;
    lv_obj_t* icon_ = nullptr;
    lv_obj_t* status_ = nullptr;
    lv_obj_t* site_supply_ = nullptr;
    lv_obj_t* flow_grid_ = nullptr;
    lv_obj_t* flow_battery_ = nullptr;
    lv_obj_t* flow_solar_ = nullptr;
    lv_obj_t* source_solar_ = nullptr;
    lv_obj_t* source_battery_ = nullptr;
    lv_obj_t* source_grid_ = nullptr;
};
}
