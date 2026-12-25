#include "hit-targets.h"
#include "core/clock.h"
#include "logging/debug-log.h"

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t HOLD_US = HitTargets::HOLD_MS * US_PER_MS;

uint8_t HitTargets::configure(const Settings& settings) {
    targetCount = 0;
    noted = 0;
    const uint8_t listed = settings.count > TARGETS ? TARGETS : settings.count;
    uint32_t taken = 0;
    for (uint8_t i = 0; i < listed; ++i) {
        const Target& t = settings.targets[i];
        const uint32_t bit = t.source < io::PortExpander::PINS ? 1u << t.source : 0;
        if ((bit & contacts.targetPins()) == 0 || (taken & bit) != 0 ||
            (t.type != EventType::BELL_HIT && t.type != EventType::TARGET_HIT) || t.number == 0) {
            DEBUG_LOG("hit targets: target %u on E-%u left out\n", unsigned(i),
                      unsigned(t.source + 1));
            continue;
        }
        taken |= bit;
        targets[targetCount] = t;
        closedUs[targetCount] = 0;
        ++targetCount;
    }
    return targetCount;
}

uint8_t HitTargets::partOf(uint8_t source) const {
    for (uint8_t part = 0; part < targetCount; ++part) {
        if (targets[part].source == source) {
            return part;
        }
    }
    return targetCount;
}

FLASHMEM bool HitTargets::fitted(EventType type, uint8_t number) const {
    const uint32_t read = contacts.fitted();
    for (uint8_t part = 0; part < targetCount; ++part) {
        const Target& t = targets[part];
        if (t.type == type && t.number == number && (read & (1u << t.source)) != 0) {
            return true;
        }
    }
    return false;
}

bool HitTargets::translate(const DriverEvent& in, PinballEvents& out) {
    out = PinballEvents{};
    if (in.type != DriverEventType::CONTACT_CLOSED) {
        return false;
    }
    const uint8_t part = partOf(in.source);
    if (part == targetCount) {
        return false;
    }
    // A newer closure replaces the one noted. The moment is written before its bit is set, so the
    // driver tick never reads a bit without its moment.
    closedUs[part] = in.time;
    noted = uint16_t(noted | (1u << part));
    const uint32_t openUs = payload<DriverEventType::CONTACT_CLOSED>(in);
    if (targets[part].type == EventType::BELL_HIT && openUs != 0 && openUs < BELL_OPEN_US) {
        DEBUG_LOG("hit targets: bell %u open for %lu us only, no hit\n",
                  unsigned(targets[part].number), (unsigned long)openUs);
        return true;
    }
    hit = {in.time, targets[part].type, targets[part].number, 0};
    out = {&hit, 1};
    return true;
}

bool HitTargets::update(uint32_t now, PinballEvents& out) {
    out = PinballEvents{};
    const uint16_t closed = contacts.closed();
    for (uint8_t part = 0; part < targetCount; ++part) {
        const uint16_t bit = uint16_t(1u << part);
        if ((closed & (1u << targets[part].source)) == 0) {
            noted = uint16_t(noted & ~uint32_t(bit));
            continue;
        }
        // A contact closed before the start gives no event, and neither does one that closed
        // again before this pass saw it open.
        if ((noted & bit) == 0) {
            closedUs[part] = now;
            noted = uint16_t(noted | bit);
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
    const uint16_t closed = contacts.closed();
    const uint16_t stamped = noted;
    PartMask parts = 0;
    for (uint8_t part = 0; part < targetCount; ++part) {
        if ((closed & (1u << targets[part].source)) != 0 && (stamped & (1u << part)) != 0 &&
            elapsedUs(closedUs[part], HOLD_US)) {
            parts = PartMask(parts | (1u << part));
        }
    }
    return {parts, 0};
}
