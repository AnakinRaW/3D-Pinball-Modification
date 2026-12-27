// Works out how bright the ambient lights may be in one frame, from what the lighting's cap leaves
// once the playfield has taken what it shows. A color that lights one channel draws a third of
// white, so it may shine brighter than white under the same cap.
//
// Each ambient LED counts with its color at full value, however dim the frame shows it. The
// brightness therefore stays the same while a white strip fades in, and the fade keeps its shape.
// PlayfieldReserve keeps the ambient lights steady while playfield lamps blink.
//
// Design: docs/parts/lighting/design.md, Current ceiling.
#pragma once
#include <stdint.h>

namespace ambient {

/// The most a color's channel and a brightness reach
constexpr uint8_t FULL = 255;
/// A brightness b lights a color at (b + 1) / SCALE_STEPS of its value
constexpr uint32_t SCALE_STEPS = 256;   // lighting model: scale_steps

/// What one LED draws for each channel at full value beyond its dark draw, in mW.
struct LedDraw {
    uint8_t redMw;
    uint8_t greenMw;
    uint8_t blueMw;

    /// Gets what the LED draws in full white, in mW.
    constexpr uint32_t whiteMw() const { return uint32_t(redMw) + greenMw + blueMw; }

    /// Gets what a color draws, in mW times FULL, so a sum over many LEDs rounds once.
    constexpr uint32_t scaled(uint8_t r, uint8_t g, uint8_t b) const {
        return uint32_t(r) * redMw + uint32_t(g) * greenMw + uint32_t(b) * blueMw;
    }

    /// Gets what a color would draw with its strongest channel at full value, in mW and rounded
    /// up.
    ///
    /// Gets 0 for black. A dim red and a full red give the same.
    constexpr uint32_t hueMw(uint8_t r, uint8_t g, uint8_t b) const {
        const uint8_t rg = r > g ? r : g;
        const uint32_t most = rg > b ? rg : b;
        return most == 0 ? 0 : (scaled(r, g, b) + most - 1) / most;
    }
};

/// Gets the highest brightness at which a number of LEDs stays within the current left for them.
///
/// @param roomMw  What the LEDs' colors may draw together, in mW.
/// @param huesMw  The sum of the LEDs' LedDraw::hueMw().
/// @return        FULL where no LED lights or the room holds every color at full value.
constexpr uint8_t brightness(uint32_t roomMw, uint32_t huesMw) {
    if (roomMw >= huesMw) {
        return FULL;
    }
    const uint32_t steps = SCALE_STEPS * roomMw / huesMw;
    return steps == 0 ? 0 : uint8_t(steps - 1);
}

/// Gets the highest brightness at which one LED draws no more than a white one at @p whiteMost.
///
/// @param whiteMost  The most brightness of a white LED.
/// @param whiteMw    What an LED draws in full white, LedDraw::whiteMw().
/// @param hueMw      What the LED's color draws, LedDraw::hueMw().
/// @return           FULL for black and for a color that draws no more at full value.
constexpr uint8_t ledMost(uint8_t whiteMost, uint32_t whiteMw, uint32_t hueMw) {
    if (hueMw == 0) {
        return FULL;
    }
    const uint32_t steps = (uint32_t(whiteMost) + 1) * whiteMw / hueMw;
    return steps >= SCALE_STEPS ? FULL : steps == 0 ? 0 : uint8_t(steps - 1);
}

/// Holds the current reserved for the playfield's lamps while they blink.
///
/// The reserve rises with the playfield at once, so the cap holds in every frame. It falls only
/// once the playfield has drawn less for HOLD_MS, and then slowly. Without it, the ambient lights
/// would brighten in every pause of a blinking lamp.
class PlayfieldReserve {
public:
    /// How long the reserve stays after the playfield last drew it, longer than a blink's pause
    static constexpr uint32_t HOLD_MS = 1000;
    /// How fast it falls afterwards. A playfield in full white draws about 5000 mW, so its
    /// reserve is gone after a second.
    static constexpr uint32_t FALL_MW_PER_MS = 5;

    /// Takes what the playfield draws in a frame and gets what to reserve for it.
    ///
    /// @param drawMw  What the playfield's colors draw, in mW.
    /// @param ms      The frame's time in milliseconds, which may wrap.
    /// @return        At least @p drawMw.
    uint32_t update(uint32_t drawMw, uint32_t ms) {
        const uint32_t passedMs = ms - lastMs;
        lastMs = ms;
        if (drawMw >= heldMw) {
            heldMw = drawMw;
            heldMs = ms;
        } else if (ms - heldMs >= HOLD_MS) {
            // The first comparison keeps the product of a long gap from wrapping.
            const uint32_t left = heldMw - drawMw;
            heldMw = passedMs >= left || passedMs * FALL_MW_PER_MS >= left
                         ? drawMw
                         : heldMw - passedMs * FALL_MW_PER_MS;
        }
        return heldMw;
    }

    /// Forgets the reserve, so the next frame's draw counts alone.
    void reset() { heldMw = 0; }

private:
    uint32_t heldMw = 0;
    uint32_t heldMs = 0;   // when the playfield last drew the reserve
    uint32_t lastMs = 0;
};

}   // namespace ambient
