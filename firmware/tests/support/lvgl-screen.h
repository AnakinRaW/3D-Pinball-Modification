// LVGL for the computer tests of views and controls: a display of the machine's size that draws
// nowhere, a finger the test moves, and LVGL's clock, which fakeMillis drives.
#pragma once
#include "components/controls.h"
#include <Arduino.h>
#include <lvgl.h>

constexpr uint32_t STEP_MS = 5;   // one pass of LVGL's timers

/// What the touch panel reports to LVGL. A test sets it, then calls lv_indev_read(indev).
struct Pointer {
    bool down = false;
    int32_t x = 0;
    int32_t y = 0;
};
inline Pointer pointer;

/// LVGL's input device of the finger, nullptr until startPointer().
inline lv_indev_t* indev = nullptr;

/// Starts LVGL with its display. A further call does nothing.
inline void startDisplay() {
    constexpr uint32_t BUFFER_ROWS = 10;
    static uint8_t buffer[controls::SCREEN_WIDTH_PX * BUFFER_ROWS * 2];
    static bool started = false;
    if (started) {
        return;
    }
    started = true;
    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return fakeMillis; });
    lv_display_t* d = lv_display_create(controls::SCREEN_WIDTH_PX, controls::SCREEN_HEIGHT_PX);
    lv_display_set_buffers(d, buffer, nullptr, sizeof buffer, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(
        d, [](lv_display_t* shown, const lv_area_t*, uint8_t*) { lv_display_flush_ready(shown); });
}

/// Gives LVGL the finger on the first call, after startDisplay(), and lifts it on every call.
/// @note LVGL reads the finger only in lv_indev_read(), never from its timer.
inline void startPointer() {
    pointer = {};
    if (indev != nullptr) {
        return;
    }
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, [](lv_indev_t*, lv_indev_data_t* data) {
        data->point.x = pointer.x;
        data->point.y = pointer.y;
        data->state = pointer.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });
    lv_timer_set_period(lv_indev_get_read_timer(indev), UINT32_MAX);
}

/// Runs LVGL's timers for @p ms.
inline void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += STEP_MS) {
        fakeMillis += STEP_MS;
        lv_timer_handler();
    }
}

/// Runs LVGL's timers for @p ms and lays the objects out, so their coordinates hold.
inline void settle(uint32_t ms = STEP_MS) {
    run(ms);
    lv_obj_update_layout(lv_screen_active());
}

/// Puts the finger down at a point and lifts it.
inline void tap(int32_t x, int32_t y) {
    pointer = {true, x, y};
    lv_indev_read(indev);
    pointer.down = false;
    lv_indev_read(indev);
}

/// Gets a color as 0xRRGGBB, as controls::color holds the colors.
inline uint32_t hex(lv_color_t c) {
    return lv_color_to_u32(c) & 0xFFFFFF;
}
