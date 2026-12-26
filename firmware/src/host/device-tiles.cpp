#include "host/device-tiles.h"

namespace {

/// A tile of the warning lights: its name and the devices it stands for, the second the same as
/// the first for a tile of one device
struct TileDevices {
    const char* name;
    Device first;
    Device second;
    bool confirms;   // the driver reports whether the device answers, not only its faults
};

const TileDevices TILES[deviceTiles::COUNT] = {
    // A driver still to be built confirms nothing until it joins the host.
    {"Sea lion sensor", Device::ROTARY_SENSOR, Device::ROTARY_SENSOR, false},
    // The break beam cannot tell a missing beam from a clear one.
    {"Drain beam", Device::BREAK_BEAM, Device::BREAK_BEAM, false},
    {"Solenoids", Device::SOLENOIDS, Device::SOLENOIDS, false},
    {"Ball sensors", Device::IR_SENSING, Device::IR_SENSING, false},
    // A target that stays closed fails the tile as much as the contacts' bus does.
    {"Targets & bells", Device::CONTACTS, Device::HIT_TARGETS, false},
    // The servo takes its pulses without an answer.
    {"Separator", Device::SERVO, Device::SERVO, false},
    {"Lights", Device::LED_CHAINS, Device::LED_CHAINS, false},
    {"Speaker", Device::AMPLIFIER, Device::AMPLIFIER, false},
    // The card fails where it does not mount.
    {"Memory card", Device::SD_CARD, Device::SD_CARD, true},
    {"Toggle", Device::TOGGLE_SWITCH, Device::TOGGLE_SWITCH, false},
    // The touch controller shares the display module's power, so the two fail together, and the
    // touch controller fails where it does not answer.
    {"Screen", Device::DISPLAY_MODULE, Device::TOUCH, true},
};

}   // namespace

namespace deviceTiles {

const char* name(uint8_t tile) {
    return tile < COUNT ? TILES[tile].name : "";
}

uint8_t devices(uint8_t tile, Device (&out)[2]) {
    if (tile >= COUNT) {
        return 0;
    }
    out[0] = TILES[tile].first;
    out[1] = TILES[tile].second;
    return TILES[tile].first == TILES[tile].second ? 1 : 2;
}

bool failed(const FailedDevices& f, uint8_t tile) {
    return tile < COUNT && (f.anyFailed(TILES[tile].first) || f.anyFailed(TILES[tile].second));
}

Device firstFailed(const FailedDevices& f, uint8_t tile) {
    if (tile >= COUNT) {
        return Device::COUNT;
    }
    return f.anyFailed(TILES[tile].first) ? TILES[tile].first : TILES[tile].second;
}

controls::Light light(const FailedDevices& f, uint8_t tile) {
    if (tile >= COUNT) {
        return controls::Light::UNCONFIRMED;
    }
    if (failed(f, tile)) {
        return controls::Light::FAILED;
    }
    if (deviceMonitor.lacks(TILES[tile].first) && deviceMonitor.lacks(TILES[tile].second)) {
        return controls::Light::UNLIT;
    }
    const bool watched =
        deviceMonitor.watches(TILES[tile].first) || deviceMonitor.watches(TILES[tile].second);
    return watched && TILES[tile].confirms ? controls::Light::WORKS : controls::Light::UNCONFIRMED;
}

uint8_t failedCount(const FailedDevices& f) {
    uint8_t n = 0;
    for (uint8_t t = 0; t < COUNT; ++t) {
        n = uint8_t(n + (failed(f, t) ? 1 : 0));
    }
    return n;
}

bool anyFailed(const FailedDevices& f) {
    for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
        if (f.anyFailed(Device(d))) {
            return true;
        }
    }
    return false;
}

}   // namespace deviceTiles
