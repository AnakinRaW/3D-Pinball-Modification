// Makes picture files for the computer tests, in LVGL's image format as tools/picture.py writes
// them.
#pragma once
#include "bytes.h"
#include <cstddef>
#include <lvgl.h>

/// Gets a picture file of one color.
/// @param color   The color in RGB565.
/// @param opaque  Whether the file holds colors only. Otherwise every pixel has an opacity byte
///                behind them, which shows it in full.
inline std::string pictureFile(uint16_t width, uint16_t height, uint16_t color, bool opaque) {
    constexpr uint8_t MAGIC = 0x19;   // LV_IMAGE_HEADER_MAGIC
    std::string f;
    f.push_back(char(MAGIC));
    f.push_back(char(opaque ? LV_COLOR_FORMAT_RGB565_SWAPPED : LV_COLOR_FORMAT_RGB565A8));
    put16(f, 0);
    put16(f, width);
    put16(f, height);
    put16(f, uint16_t(width * 2));
    put16(f, 0);
    for (uint32_t i = 0; i < uint32_t(width) * height; ++i) {
        if (opaque) {
            f.push_back(char(color >> 8));
            f.push_back(char(color & 0xFF));
        } else {
            put16(f, color);
        }
    }
    if (!opaque) {
        f.append(size_t(width) * height, char(0xFF));
    }
    return f;
}
