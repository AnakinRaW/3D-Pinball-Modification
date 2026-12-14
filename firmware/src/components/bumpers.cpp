#include "bumpers.h"

bool Bumpers::translate(const DriverEvent& in, PinballEvents& out) {
    out = {};
    if (in.type != DriverEventType::SOLENOID_HIT) {
        return false;
    }
    if (in.source >= BUMPERS) {
        return true;
    }
    ++hitCount[in.source];
    hit = {in.time, EventType::BUMPER_HIT, uint8_t(in.source + 1), 0};
    out = {&hit, 1};
    return true;
}

uint32_t Bumpers::hits(uint8_t bumper) const {
    return bumper >= 1 && bumper <= BUMPERS ? hitCount[bumper - 1] : 0;
}

void Bumpers::reset() {
    for (uint32_t& count : hitCount) {
        count = 0;
    }
}

Lamp Bumpers::lamp(uint8_t lamp, Layer layer) {
    // Any other lamp takes the place behind the section, where the range holds no lamp.
    const uint16_t index = lamp >= 1 && lamp <= LAMPS ? uint16_t(lamp - 1) : uint16_t(LAMPS);
    return section(layer)[index];
}

LampRange Bumpers::section(Layer layer) {
    return lamps.range(LAMP_GROUP, layer).sub(0, LAMPS);
}
