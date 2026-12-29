#include "contacts.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"

constexpr uint16_t FIRST_CHIP_PINS = 0x00FF;    // E-1 to E-8
constexpr uint16_t SECOND_CHIP_PINS = 0xFF00;   // E-9 to E-16

FLASHMEM void ContactDriver::configure(const SwitchPins& switches) {
    if (begun) {
        DEBUG_LOG("contacts: configure() after begin() changes nothing\n");
        return;
    }
    watched = freeOf(switches);
}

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
        t = now - START_OPEN_US;
    }
    const bool attached =
        expander.attach(watched, [this](uint16_t changed, uint16_t levels, uint32_t timeUs) {
            change(changed, levels, timeUs);
        });
    // A chip missing at the start leaves its contacts open, and the other chip's contacts work. A
    // machine without a chip lacks its contacts, which is no failure.
    const bool first = expander.fittedFor(watched & FIRST_CHIP_PINS);
    const bool second = expander.fittedFor(watched & SECOND_CHIP_PINS);
    if (!first && !second) {
        logInfo("contacts", "no MCP23008 answers, so there are no contacts");
        begunOk = true;
        return true;
    }
    if (!first) {
        logInfo("contacts", "no MCP23008 reads E-1 to E-8, so no contact there is seen");
    }
    if (!second) {
        logInfo("contacts", "no MCP23008 reads E-9 to E-16, so no contact there is seen");
    }
    if (!attached) {
        logWarning("contacts", "the port expander refused the contacts' pins");
        return false;
    }
    begunOk = true;
    return true;
}

uint16_t ContactDriver::closed() const {
    if (!begunOk) {
        return 0;
    }
    // A closed contact pulls its pin to GND.
    const uint32_t levels = expander.levels();
    return uint16_t(~levels & uint32_t(watched));
}

uint16_t ContactDriver::fitted() const {
    if (!begunOk) {
        return 0;
    }
    const uint32_t first = expander.fitted(0) ? FIRST_CHIP_PINS : 0;
    const uint32_t second = expander.fitted(1) ? SECOND_CHIP_PINS : 0;
    return uint16_t(watched & (first | second));
}

Fault ContactDriver::failed() const {
    if (!begunOk) {
        return {};
    }
    for (uint8_t chip = 0; chip < io::PortExpander::CHIPS; ++chip) {
        if (expander.fitted(chip) && elapsedMs(expander.lastReadUs(chip), FAIL_MS)) {
            return {1, expander.errors(chip)};
        }
    }
    return {};
}

void ContactDriver::change(uint16_t changed, uint16_t levels, uint32_t timeUs) {
    for (uint8_t i = 0; i < io::PortExpander::PINS; ++i) {
        const uint32_t bit = 1u << i;
        if ((uint32_t(changed) & uint32_t(watched) & bit) == 0) {
            continue;
        }
        if ((uint32_t(levels) & bit) != 0) {
            openedUs[i] = timeUs;
            continue;
        }
        // A closure stamped before the opening it follows comes from two reads whose moments
        // crossed, and counts as a bounce.
        const uint32_t openUs = timeUs - openedUs[i];
        if (before(timeUs, openedUs[i]) || openUs < QUIET_US) {
            DEBUG_TRACE("contact bounce", i, int32_t(openUs));
            continue;
        }
        lastPin = i;
        closureCount = closureCount + 1;
        out->publish<DriverEventType::CONTACT_CLOSED>(timeUs, i, openUs);
    }
}
