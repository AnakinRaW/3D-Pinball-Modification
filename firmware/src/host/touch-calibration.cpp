#include "host/touch-calibration.h"
#include "drivers/display.h"

/// Gets how far two readings lie apart.
static uint16_t apart(uint16_t a, uint16_t b) {
    return a > b ? uint16_t(a - b) : uint16_t(b - a);
}

/// Gets the readings at an axis's two ends from the readings at two places along it.
///
/// @param near    The reading at the place @p inset pixels in from the axis's first pixel.
/// @param far     The reading at the place @p inset pixels in from its last pixel.
/// @param inset   How far both places lie in from the ends.
/// @param pixels  The pixels along the axis.
/// @param first   Takes the reading at the first pixel.
/// @param last    Takes the reading at the last pixel.
/// @return        False where a reading falls outside 0 to Touch::RAW_MAX.
static bool ends(int32_t near, int32_t far, int32_t inset, int32_t pixels, uint16_t& first,
                 uint16_t& last) {
    const int32_t between = pixels - 1 - inset * 2;
    if (between <= 0) {
        return false;
    }
    // The readings change evenly from pixel to pixel, so the ends lie inset pixels further out.
    // Half the span between the places rounds each end to the nearest reading.
    const int32_t outward = (far - near) * inset;
    const int32_t half = between / 2;
    const int32_t a = near - (outward >= 0 ? outward + half : outward - half) / between;
    const int32_t b = far + (outward >= 0 ? outward + half : outward - half) / between;
    if (a < 0 || a > Touch::RAW_MAX || b < 0 || b > Touch::RAW_MAX) {
        return false;
    }
    first = uint16_t(a);
    last = uint16_t(b);
    return true;
}

void TouchCalibration::start() {
    current = 0;
    down = false;
    held = false;
}

TouchCalibration::Step TouchCalibration::take(const Finger& reading, uint32_t ms) {
    if (current >= MARKS) {
        return Step::DONE;
    }
    if (!reading.down) {
        down = false;
        if (!held) {
            return Step::WAITING;
        }
        held = false;
        taken[current] = {uint16_t((sumX + reads / 2) / reads),
                          uint16_t((sumY + reads / 2) / reads)};
        current = uint8_t(current + 1);
        return current == MARKS ? Step::DONE : Step::NEXT;
    }
    const TouchPoint p = {reading.x, reading.y};
    if (!down || apart(p.x, at.x) >= SLOP || apart(p.y, at.y) >= SLOP) {
        down = true;
        held = false;
        at = p;
        restMs = ms;
        sumX = 0;
        sumY = 0;
        reads = 0;
    }
    sumX = sumX + p.x;
    sumY = sumY + p.y;
    reads = reads + 1;
    if (!held && ms - restMs >= REST_MS) {
        held = true;
    }
    return held ? Step::HELD : Step::WAITING;
}

TouchPoint TouchCalibration::center(uint8_t mark, uint16_t inset) {
    const bool right = mark == 1 || mark == 2;
    const bool bottom = mark >= 2;
    return {uint16_t(right ? Display::WIDTH - 1 - inset : inset),
            uint16_t(bottom ? Display::HEIGHT - 1 - inset : inset)};
}

bool TouchCalibration::edges(uint16_t inset, Touch::Settings& out) const {
    if (current < MARKS) {
        return false;
    }
    // Marks 0 and 3 stand on the left, 1 and 2 on the right, 0 and 1 on top, 2 and 3 below.
    const int32_t left = (int32_t(taken[0].x) + taken[3].x + 1) / 2;
    const int32_t right = (int32_t(taken[1].x) + taken[2].x + 1) / 2;
    const int32_t top = (int32_t(taken[0].y) + taken[1].y + 1) / 2;
    const int32_t bottom = (int32_t(taken[2].y) + taken[3].y + 1) / 2;
    Touch::Settings s;
    if (!ends(left, right, inset, Display::WIDTH, s.rawLeft, s.rawRight) ||
        !ends(top, bottom, inset, Display::HEIGHT, s.rawTop, s.rawBottom)) {
        return false;
    }
    if (apart(s.rawLeft, s.rawRight) < Touch::SPAN_MIN ||
        apart(s.rawTop, s.rawBottom) < Touch::SPAN_MIN) {
        return false;
    }
    out = s;
    return true;
}
