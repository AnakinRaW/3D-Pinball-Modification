#include "lighting.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <inttypes.h>
#include <new>

constexpr uint8_t PINS[] = {32, 6, 7, 8, 9, 10};   // pin-assignment.md: LED chain A to F
static_assert(sizeof PINS == Lighting::CHAINS, "a pin for every chain");
constexpr uint8_t FULL_BRIGHTNESS = 255;   // FastLED's brightness at full value
// show() hands the output each chain's colors as bytes, three to an LED, red, green, blue
static_assert(sizeof(CRGB) == 3, "FastLED's CRGB holds an LED in three bytes");

bool Lighting::blank() {
    Ws2812Flexio2::Lane lanes[CHAINS];
    for (uint8_t c = 0; c < CHAINS; ++c) {
        lanes[c] = {PINS[c], MAX_CHAIN_LEDS};
    }
    return Ws2812Flexio2::blank(lanes, CHAINS);
}

FLASHMEM void Lighting::configure(const Settings& given) {
    settings = given;
    if (given.adapterA < ADAPTER_MIN_A || given.adapterA > ADAPTER_MAX_A) {
        logWarning("lighting", "%u A lies outside %u to %u A", given.adapterA, ADAPTER_MIN_A,
                   ADAPTER_MAX_A);
    }
    for (uint8_t c = 0; c < CHAINS; ++c) {
        if (given.leds[c] > MAX_CHAIN_LEDS) {
            logWarning("lighting", "chain %u counts as %u LEDs in place of %u", c, MAX_CHAIN_LEDS,
                       given.leds[c]);
            settings.leds[c] = MAX_CHAIN_LEDS;
        }
    }
}

FLASHMEM Profile Lighting::profileFor(uint8_t adapterA, const ambient::Layout& layout) {
    Profile p = adapterA >= ADAPTER_MAX_A ? PROFILE_6A : PROFILE_3A;
    const ambient::Power power = {p.capMa * VOLTS, uint16_t(RED_MW + GREEN_MW + BLUE_MW), DARK_MW};
    p.ambientMax =
        ambient::maxBrightness(layout, power, p.perimeterStep, p.playfieldMax, p.ambientMax);
    return p;
}

FLASHMEM bool Lighting::begin() {
    ambient::Layout layout;
    for (const uint16_t n : settings.leds) {
        layout.leds += n;
    }
    layout.perimeterLeft = settings.perimeterLeftLeds;
    layout.perimeterRight = settings.perimeterRightLeds;
    layout.ceiling = settings.ceilingLeds;
    current = profileFor(settings.adapterA, layout);
    logInfo("lighting", "%u A adapter, the LEDs capped at %" PRIu32 " mA, the ambient lights at %u",
            settings.adapterA, current.capMa, current.ambientMax);
    FastLED.setPowerModel(PowerModelRGB(RED_MW, GREEN_MW, BLUE_MW, DARK_MW));
    // The colors come from the heap, once, during the start, so a later begin() keeps the chains
    // of the first.
    if (!allocated) {
        for (uint8_t c = 0; c < CHAINS; ++c) {
            total += settings.leds[c];
        }
        if (total > 0) {
            colors = new (std::nothrow) CRGB[total]();
            if (colors == nullptr) {
                logWarning("lighting", "no room for the colors of %u LEDs", total);
                total = 0;
                return false;
            }
        }
        uint16_t first = 0;
        for (uint8_t c = 0; c < CHAINS; ++c) {
            counts[c] = settings.leds[c];
            chains[c] = counts[c] > 0 ? colors + first : nullptr;
            first += counts[c];
        }
        allocated = true;
    }
    for (uint8_t c = 0; c < CHAINS; ++c) {
        if (counts[c] != settings.leds[c]) {
            DEBUG_LOG("Lighting::begin: chain %u keeps the %u LEDs of the first begin()\n", c,
                      counts[c]);
        }
    }
    // The LEDs hold no frame of this start yet, so the ramp rises from their dark draw.
    ramp.sent(uint32_t(DARK_MW) * total);
    if (total == 0) {
        return true;
    }
    Ws2812Flexio2::Lane lanes[CHAINS];
    for (uint8_t c = 0; c < CHAINS; ++c) {
        lanes[c] = {PINS[c], counts[c]};
    }
    return output.begin(lanes, CHAINS);
}

uint16_t Lighting::leds(uint8_t c) const {
    return c < CHAINS ? counts[c] : 0;
}

CRGB* Lighting::chain(uint8_t c) {
    if (c >= CHAINS) {
        DEBUG_LOG("Lighting::chain: no chain %u\n", c);
        return nullptr;
    }
    return chains[c];
}

uint32_t Lighting::drawMwAt(uint8_t brightness) const {
    // FastLED's power model splits a frame as its brightness limit does: every LED's dark draw,
    // which no brightness changes, and the part the brightness scales.
    const uint32_t fullMw = calculate_unscaled_power_mW(colors, total);
    const uint32_t darkMw = uint32_t(DARK_MW) * total;
    const uint32_t scaledMw = fullMw > darkMw ? fullMw - darkMw : 0;
    return darkMw + scale_power_for_brightness(scaledMw, brightness);
}

uint8_t Lighting::brightnessUnder(const CRGB* leds, uint16_t count, uint32_t capMa) {
    return calculate_max_brightness_for_power_mW(leds, count, FULL_BRIGHTNESS, capMa * VOLTS);
}

bool Lighting::show() {
    if (total == 0) {
        // The count of LEDs stays as the first begin() set it, so the refusal without LEDs shows
        // once instead of in every frame.
        if (!emptyReported) {
            DEBUG_LOG("Lighting::show: no LEDs to send\n");
            emptyReported = true;
        }
        return false;
    }
    // The ramp's limit lies under the cap, so the brightness under it keeps the cap as well.
    const uint32_t limitMw = ramp.limitMw(current.capMa * VOLTS);
    const uint8_t brightness =
        calculate_max_brightness_for_power_mW(colors, total, FULL_BRIGHTNESS, limitMw);
    const uint8_t* rgb[CHAINS];
    for (uint8_t c = 0; c < CHAINS; ++c) {
        rgb[c] = reinterpret_cast<const uint8_t*>(chains[c]);
    }
    if (!output.send(rgb, brightness)) {
        return false;
    }
    shown = brightness;
    ramp.sent(drawMwAt(brightness));
    return true;
}
