#include "port-expander.h"
#include "core/clock.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"
#include <inttypes.h>
#include <utility>

namespace io {

constexpr uint8_t INT_PIN = 1;      // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t ADDRESS = 0x20;   // port-expander design: A0 to A2 at GND
/// DS20001919F, Table 1-2: the register addresses
constexpr uint8_t GPINTEN = 0x02;
constexpr uint8_t GPPU = 0x06;
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t PULL_UPS_ON[] = {GPPU, EVERY_PIN};
constexpr uint8_t INTERRUPTS_ON[] = {GPINTEN, EVERY_PIN};
/// The bytes of a read, in the order the MCP23008 sends them.
constexpr uint8_t AT_INTF = 0;
constexpr uint8_t AT_INTCAP = 1;
constexpr uint8_t AT_GPIO = 2;

/// The PortExpander that holds the interrupt on INT, nullptr before a set-up has worked.
static PortExpander* holder = nullptr;

PortExpander::PortExpander(I2cBus& bus, DriverTick& ticker)
    : bus(bus), ticker(ticker),
      writePullUps(ADDRESS, PULL_UPS_ON, sizeof PULL_UPS_ON, nullptr, 0, {}),
      writeInterrupts(ADDRESS, INTERRUPTS_ON, sizeof INTERRUPTS_ON, nullptr, 0, {}),
      read(ADDRESS, &INTF, 1, regs, READ_BYTES, [this](uint32_t errors) { done(errors); }) {}

bool PortExpander::attach(uint8_t mask, Change fn) {
    if (mask == 0 || !fn) {
        logWarning("expander", "attach() got no pin or no function");
        return false;
    }
    if (!setUpTried) {
        setUpTried = true;
        setUpOk = setUp();
    }
    if (!setUpOk) {
        logWarning("expander", "the set-up failed, so pins 0x%02x stay unattached", unsigned(mask));
        return false;
    }
    if ((mask & held) != 0) {
        logWarning("expander", "pins 0x%02x are held by another driver", unsigned(mask & held));
        return false;
    }
    // The bus's interrupt must not see a half-written listener.
    noInterrupts();
    listeners[count] = Listener{mask, std::move(fn)};
    count = count + 1;
    interrupts();
    held = uint8_t(held | mask);
    return true;
}

bool PortExpander::setUp() {
    if (holder != nullptr) {
        logWarning("expander", "another port expander holds INT");
        return false;
    }
    // Every other register keeps its power-on value: every pin an input, INT driven low on a
    // change against the pin's previous level, and the registers read in sequence.
    const uint32_t pullUpErrors = bus.requestAndWait(writePullUps);
    const uint32_t interruptErrors = pullUpErrors == 0 ? bus.requestAndWait(writeInterrupts) : 0;
    if (pullUpErrors != 0 || interruptErrors != 0) {
        logWarning("expander", "the MCP23008 does not answer, error flags 0x%" PRIx32,
                   pullUpErrors | interruptErrors);
        return false;
    }
    // The first read learns every pin's level. Reading INTCAP and GPIO also lets go of an INT that
    // a restart of the Teensy left low, DS20001919F, section 1.7.
    const uint32_t readErrors = bus.requestAndWait(read);
    if (readErrors != 0) {
        logWarning("expander", "the first read of the MCP23008 failed, error flags 0x%" PRIx32,
                   readErrors);
        return false;
    }
    // A read that fails leaves INT low, so no further edge comes. The regular read repeats it.
    if (!ticker.attach([this] { bus.request(read); }, POLL_US)) {
        logWarning("expander", "the driver tick refused the port expander's reads");
        // No read follows, so the levels of the first read would only ever grow stale.
        pinLevels = EVERY_PIN;
        readUs = 0;
        return false;
    }
    holder = this;
    // The MCP23008 drives INT with both levels at its 3.3 V supply, so the pin takes no pull-up.
    pinMode(INT_PIN, INPUT);
    attachInterrupt(digitalPinToInterrupt(INT_PIN), onFall, FALLING);
    return true;
}

void PortExpander::onFall() {
    holder->fell();
}

void PortExpander::fell() {
    fellUs = nowUs();
    falls = falls + 1;
    bus.request(read);
}

void PortExpander::done(uint32_t errors) {
    if (errors != 0) {
        // Only the first failure of a run is noted, so a lost bus does not fill the trace.
        if (!failing) {
            failing = true;
            DEBUG_TRACE("expander read failed", int32_t(errors), 0);
        }
        lastErrors = errors;
        return;
    }
    if (failing) {
        failing = false;
        DEBUG_TRACE("expander reads again", 0, 0);
    }
    readUs = nowUs();
    const uint32_t noted = falls;
    const uint32_t fell = fellUs;
    // An INTF without a fall the pin interrupt noted comes from an edge before the interrupt was
    // armed. Its moment is unknown, and the read's moment stands in for it.
    const bool fallNoted = noted != fallsTaken;
    fallsTaken = noted;
    const uint8_t intf = regs[AT_INTF];
    const uint32_t changedUs = intf != 0 && fallNoted ? fell : readUs;
    if (intf != 0 && !fallNoted) {
        DEBUG_TRACE("expander change without a fall", intf, 0);
    }
    // INTCAP holds the pins at the change, so a pin that changed back before the read still shows
    // the change. GPIO then holds the pins at the read.
    if (intf != 0) {
        take(regs[AT_INTCAP], changedUs);
    }
    take(regs[AT_GPIO], changedUs);
}

void PortExpander::take(uint8_t levels, uint32_t timeUs) {
    const uint8_t changed = levels ^ pinLevels;
    pinLevels = levels;
    for (uint8_t i = 0; i < count; ++i) {
        const uint8_t mine = changed & listeners[i].mask;
        if (mine != 0) {
            listeners[i].fn(mine, levels, timeUs);
        }
    }
}

}   // namespace io
