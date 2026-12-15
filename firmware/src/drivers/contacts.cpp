#include "contacts.h"
#include "core/clock.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"

constexpr uint8_t CHIP = 0;   // the port expander's chip that reads E-1 to E-8

bool ContactDriver::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("contacts", "the event queue takes no further queue");
        return false;
    }
    // The port expander may call change() as soon as it has attached the pins.
    const uint32_t now = nowUs();
    for (uint32_t& t : openedUs) {
        t = now - QUIET_US;
    }
    const bool attached =
        expander.attach(PINS, [this](uint16_t changed, uint16_t levels, uint32_t timeUs) {
            change(changed, levels, timeUs);
        });
    // A chip missing at the start counts as failed until the next start, so the fault shows from
    // the device monitor's first check on.
    if (!expander.fittedFor(PINS)) {
        missing = true;
        logWarning("contacts", "no MCP23008 reads E-1 to E-8, so no contact is seen");
        return false;
    }
    if (!attached) {
        logWarning("contacts", "the port expander refused the contacts' pins");
        return false;
    }
    begunOk = true;
    return true;
}

uint8_t ContactDriver::closed() const {
    if (!begunOk) {
        return 0;
    }
    // A closed contact pulls its pin to GND.
    const uint32_t levels = expander.levels();
    return uint8_t(~levels & uint32_t(PINS));
}

Fault ContactDriver::failed() const {
    if (missing) {
        return {1, expander.errors(CHIP)};
    }
    if (!begunOk || !elapsedMs(expander.lastReadUs(), FAIL_MS)) {
        return {};
    }
    return {1, expander.errors()};
}

void ContactDriver::change(uint16_t changed, uint16_t levels, uint32_t timeUs) {
    for (uint8_t i = 0; i < io::PortExpander::PINS; ++i) {
        const uint32_t bit = 1u << i;
        if ((uint32_t(changed) & uint32_t(PINS) & bit) == 0) {
            continue;
        }
        if ((uint32_t(levels) & bit) != 0) {
            openedUs[i] = timeUs;
            continue;
        }
        // A closure stamped before the opening it follows comes from two reads whose moments
        // crossed, and counts as a bounce.
        if (before(timeUs, openedUs[i]) || timeUs - openedUs[i] < QUIET_US) {
            DEBUG_TRACE("contact bounce", i, int32_t(timeUs - openedUs[i]));
            continue;
        }
        out->publish<DriverEventType::CONTACT_CLOSED>(timeUs, i, NoPayload{});
    }
}
