#include "hit-targets.h"
#include "core/clock.h"

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t HOLD_US = HitTargets::HOLD_MS * US_PER_MS;

// Gets the contact driver's bit of a target's pin.
static uint8_t pinBit(uint8_t part) {
    return uint8_t(1u << uint32_t(HitTargets::FIRST_SOURCE + part));
}

bool HitTargets::translate(const DriverEvent& in, PinballEvents& out) {
    out = PinballEvents{};
    if (in.type != DriverEventType::CONTACT_CLOSED || in.source < FIRST_SOURCE ||
        in.source >= FIRST_SOURCE + TARGETS) {
        return false;
    }
    const uint8_t part = uint8_t(in.source - FIRST_SOURCE);
    // A newer closure replaces the one noted. The moment is written before its bit is set, so the
    // driver tick never reads a bit without its moment.
    closedUs[part] = in.time;
    noted = uint8_t(noted | (1u << part));
    return false;
}

bool HitTargets::update(uint32_t now, PinballEvents& out) {
    out = PinballEvents{};
    const uint8_t closed = contacts.closed();
    for (uint8_t part = 0; part < TARGETS; ++part) {
        const uint8_t bit = uint8_t(1u << part);
        if ((closed & pinBit(part)) == 0) {
            noted = uint8_t(noted & ~uint32_t(bit));
            continue;
        }
        // A contact closed before the start gives no event, and neither does one that closed
        // again before this pass saw it open.
        if ((noted & bit) == 0) {
            closedUs[part] = now;
            noted = uint8_t(noted | bit);
            continue;
        }
        // A contact closed for longer than the hold time keeps its closure at the hold time before
        // now, so the span never reaches the wrap of nowUs().
        if (before(closedUs[part] + HOLD_US, now)) {
            closedUs[part] = now - HOLD_US;
        }
    }
    return false;
}

Fault HitTargets::failed() const {
    if (contacts.failed().parts != 0) {
        return {};
    }
    const uint8_t closed = contacts.closed();
    const uint8_t stamped = noted;
    PartMask parts = 0;
    for (uint8_t part = 0; part < TARGETS; ++part) {
        if ((closed & pinBit(part)) != 0 && (stamped & (1u << part)) != 0 &&
            elapsedUs(closedUs[part], HOLD_US)) {
            parts = PartMask(parts | (1u << part));
        }
    }
    return {parts, 0};
}
