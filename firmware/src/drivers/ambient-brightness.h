// Works out how bright the ambient lights may be, so that every LED of the layout at full white
// stays under the lighting's cap by FastLED's power model: the playfield lights at their
// brightness, the perimeters' lit LEDs and the ceiling at the ambient brightness, and every LED's
// dark draw. The lighting driver takes it for the LEDs the config places, so a new layout needs
// no new constant.
//
// Design: docs/parts/lighting/design.md, Current ceiling.
#pragma once
#include <stdint.h>

namespace ambient {

/// FastLED's scale8() multiplies a value by (scale + 1) / 256
constexpr uint32_t SCALE_STEPS = 256;   // lighting model: scale_steps

/// The LEDs of a layout: every LED of it, and those of the two perimeters and of the ceiling
struct Layout {
    uint16_t leds = 0;
    uint16_t perimeterLeft = 0;
    uint16_t perimeterRight = 0;
    uint16_t ceiling = 0;
};

/// What the LEDs draw by FastLED's power model and what they may draw together
struct Power {
    uint32_t capMw;     // the cap, in mW
    uint16_t whiteMw;   // one LED at full white, its dark draw left out, in mW
    uint16_t darkMw;    // one LED while it is dark, in mW
};

/// Gets the highest ambient brightness at which the whole layout at full white stays under the cap.
///
/// A perimeter lights every perimeterStep-th of its LEDs from its first, and every other LED of the
/// layout outside the perimeters and the ceiling is a playfield light at @p playfieldMax.
///
/// @param layout        The LEDs of the layout.
/// @param power         The power model and the cap.
/// @param perimeterStep  Every how many perimeter LEDs one lights. 0 counts as 1.
/// @param playfieldMax  The playfield lights' brightness, 0 to 255.
/// @param most          The brightness the ambient lights need at most.
/// @return              0 where the cap leaves nothing for them, @p most where no ambient LED
///                      lights or the cap leaves more.
constexpr uint8_t maxBrightness(const Layout& layout, const Power& power, uint8_t perimeterStep,
                                uint8_t playfieldMax, uint8_t most) {
    const uint32_t step = perimeterStep == 0 ? 1 : perimeterStep;
    const uint32_t ambientLeds =
        uint32_t(layout.perimeterLeft) + layout.perimeterRight + layout.ceiling;
    const uint32_t playfield = layout.leds > ambientLeds ? layout.leds - ambientLeds : 0;
    const uint32_t lit = (layout.perimeterLeft + step - 1) / step +
                         (layout.perimeterRight + step - 1) / step + layout.ceiling;
    if (lit == 0) {
        return most;
    }
    // Every term in steps of scale8's brightness, so the division gives the brightness's steps.
    const int64_t left = int64_t(SCALE_STEPS) * power.capMw -
                         int64_t(SCALE_STEPS) * layout.leds * power.darkMw -
                         int64_t(playfield) * power.whiteMw * (uint32_t(playfieldMax) + 1);
    if (left <= 0) {
        return 0;
    }
    // scale8() lights a brightness b as b + 1 steps, so the brightness is one below the steps.
    const int64_t brightness = left / (int64_t(lit) * power.whiteMw) - 1;
    if (brightness < 0) {
        return 0;
    }
    return brightness > most ? most : uint8_t(brightness);
}

}   // namespace ambient
