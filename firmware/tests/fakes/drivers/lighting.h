// The lighting driver of firmware/src/drivers/lighting.h for the tests that run on the computer:
// the same interface and profiles, with show() counting the frames instead of sending them.
#pragma once
#include <FastLED.h>
#include <cstdint>
#include <vector>
#include "drivers/driver-base.h"

struct Profile {
    uint8_t perimeterStep;
    uint8_t ambientWhite;
    uint8_t playfieldMax;
    uint32_t capMa;
    bool fewerLampLeds;
};

class Lighting {
public:
    static constexpr uint8_t CHAINS = 6;
    static constexpr uint16_t MAX_CHAIN_LEDS = 160;
    static constexpr uint8_t ADAPTER_MIN_A = 3;
    static constexpr uint8_t ADAPTER_MAX_A = 6;

    /// The driver's two profiles.
    static constexpr Profile PROFILE_3A = {2, 255, 255, 2000, true};
    static constexpr Profile PROFILE_6A = {1, 128, 255, 2930, false};

    /// The driver's power model of one LED.
    static constexpr uint8_t RED_MW = 28;
    static constexpr uint8_t GREEN_MW = 31;
    static constexpr uint8_t BLUE_MW = 31;
    static constexpr uint8_t DARK_MW = 3;
    static constexpr uint8_t VOLTS = 5;

    /// The driver's error codes.
    static constexpr uint32_t NO_ROOM = 1u << 0;
    static constexpr uint32_t NO_OUTPUT = 1u << 1;

    uint32_t faultCode = 0;   // what failed() reports, set by a test
    Fault failed() const { return {PartMask(faultCode != 0 ? 1 : 0), faultCode}; }

    struct Settings {
        uint8_t adapterA = 3;
        uint16_t leds[CHAINS] = {};
    };

    void configure(const Settings& given) { settings = given; }

    bool begin() {
        for (uint8_t c = 0; c < CHAINS; ++c) {
            chains[c].assign(settings.leds[c], CRGB());
        }
        return true;
    }

    const Profile& profile() const { return current; }

    uint32_t colorRoomMw() const {
        uint32_t darkMw = 0;
        for (const std::vector<CRGB>& c : chains) {
            darkMw += uint32_t(DARK_MW * c.size());
        }
        const uint32_t capMw = current.capMa * VOLTS;
        return capMw > darkMw ? capMw - darkMw : 0;
    }

    uint16_t leds(uint8_t c) const { return c < CHAINS ? uint16_t(chains[c].size()) : 0; }

    CRGB* chain(uint8_t c) { return c < CHAINS && !chains[c].empty() ? chains[c].data() : nullptr; }

    bool show() {
        ++shows;
        return true;
    }

    /// What a test sets and reads.
    Profile current = PROFILE_3A;
    uint32_t shows = 0;

private:
    Settings settings;
    std::vector<CRGB> chains[CHAINS];
};
