#include "toggle-switch.h"
#include "core/clock.h"
#include "logging/logger.h"
#include <Arduino.h>

#if !defined(BOUNCE_LOCK_OUT)
#error "the toggle switch needs Bounce2 built with BOUNCE_LOCK_OUT, which platformio.ini defines"
#endif

constexpr uint8_t CLOSED_POSITION = 1;   // controls design: the contact closes in position 1
constexpr uint8_t OPEN_POSITION = 0;     // controls design: the contact opens in position 0
constexpr uint8_t CHIP = 0;              // the port expander's chip that reads E-3
// The debouncer reports a change at most one tick after it happened, and a position that has
// settled at most one tick after QUIET_MS.
constexpr uint32_t CHECK_US = DriverTick::PERIOD_US;

bool ToggleSwitch::Contact::readCurrentState() {
    // The switch closes E-3 to ground, and the port expander's pull-up holds it high while the
    // contact is open.
    return (uint32_t(expander.levels()) & PIN) != 0;
}

FLASHMEM bool ToggleSwitch::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("controls", "the event queue takes no further queue");
        return false;
    }
    if (!ticker.attach([this] { check(); }, CHECK_US)) {
        logWarning("controls", "the driver tick has no free slot");
        return false;
    }
    // The driver reads E-3 through the port expander's levels, so the pin's changes need no
    // listener. Attaching E-3 keeps every other driver off it.
    const bool attached = expander.attach(PIN, [](uint16_t, uint16_t, uint32_t) {});
    // A chip missing at the start counts as failed until the next start.
    if (!expander.fittedFor(PIN)) {
        missing = true;
        logWarning("controls", "no MCP23008 reads E-3, so no flip is seen");
        return false;
    }
    if (!attached) {
        logWarning("controls", "the port expander refused E-3");
        return false;
    }
    // The position at the start counts as reported, so a switch that rests gives no event.
    contact.interval(QUIET_MS);
    noInterrupts();
    contact.start();
    ready = true;
    interrupts();
    begunOk = true;
    return true;
}

Fault ToggleSwitch::failed() const {
    if (!missing) {
        return {};
    }
    return {1, expander.errors(CHIP)};
}

uint8_t ToggleSwitch::position() const {
    if (!begunOk) {
        return 0;
    }
    return contact.read() ? OPEN_POSITION : CLOSED_POSITION;
}

void ToggleSwitch::check() {
    if (!ready || !contact.update()) {
        return;
    }
    const uint8_t moved = contact.read() ? OPEN_POSITION : CLOSED_POSITION;
    out->publish<DriverEventType::TOGGLE_SWITCHED>(nowUs(), SWITCH, moved);
}
