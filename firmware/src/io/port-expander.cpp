#include "port-expander.h"
#include "core/clock.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"
#include <inttypes.h>
#include <utility>

namespace io {

constexpr uint8_t INT_PIN = 1;   // pin-assignment.md: Interrupt from the port expander
/// port-expander design: A0 to A2 at GND for the first chip, A0 at VDD for the second
constexpr uint8_t ADDRESSES[PortExpander::CHIPS] = {0x20, 0x21};
/// DS20001919F, Table 1-2: the register addresses
constexpr uint8_t IOCON = 0x05;
constexpr uint8_t GPINTEN = 0x02;
constexpr uint8_t GPPU = 0x06;
/// DS20001919F, Register 1-6: ODR drives INT open-drain, and every other bit keeps its power-on 0.
constexpr uint8_t ODR = 0x04;
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint16_t EVERY_PIN_OF_BOTH = 0xFFFF;
constexpr uint8_t CONFIG[] = {IOCON, ODR};
constexpr uint8_t PULL_UPS_ON[] = {GPPU, EVERY_PIN};
constexpr uint8_t INTERRUPTS_ON[] = {GPINTEN, EVERY_PIN};
/// The bytes of a read, in the order the MCP23008 sends them.
constexpr uint8_t AT_INTF = 0;
constexpr uint8_t AT_INTCAP = 1;
constexpr uint8_t AT_GPIO = 2;
/// A decision: the rounds of reads that follow a round which found INT still low. A chip that
/// holds INT low for good is then left to the regular read, so it cannot keep the bus busy.
constexpr uint8_t MAX_REREADS = 2;

/// The PortExpander that holds the interrupt on INT, nullptr before a set-up has worked.
static PortExpander* holder = nullptr;

PortExpander::Chip::Chip(PortExpander& owner, uint8_t index, uint8_t address)
    : writeConfig(address, CONFIG, sizeof CONFIG, nullptr, 0, {}),
      writePullUps(address, PULL_UPS_ON, sizeof PULL_UPS_ON, nullptr, 0, {}),
      writeInterrupts(address, INTERRUPTS_ON, sizeof INTERRUPTS_ON, nullptr, 0, {}),
      read(address, &INTF, 1, regs, READ_BYTES,
           [&owner, index](uint32_t errors) { owner.done(index, errors); }) {}

PortExpander::PortExpander(I2cBus& bus, DriverTick& ticker)
    : bus(bus), ticker(ticker), chips{Chip(*this, 0, ADDRESSES[0]), Chip(*this, 1, ADDRESSES[1])} {}

bool PortExpander::attach(uint16_t mask, Change fn) {
    if (mask == 0 || !fn) {
        logWarning("expander", "attach() got no pin or no function");
        return false;
    }
    if (!setUpTried) {
        setUpTried = true;
        setUpOk = setUp();
    }
    if (!setUpOk) {
        // A build without a chip is no failure, so the line warns only where one answered.
        if (chips[0].fitted || chips[1].fitted) {
            logWarning("expander", "the set-up failed, so pins 0x%04x stay unattached",
                       unsigned(mask));
        }
        return false;
    }
    const uint32_t taken = uint32_t(mask) & uint32_t(held);
    if (taken != 0) {
        logWarning("expander", "pins 0x%04x are held by another driver", unsigned(taken));
        return false;
    }
    // The bus's interrupt must not see a half-written listener.
    noInterrupts();
    listeners[count] = Listener{mask, std::move(fn)};
    count = count + 1;
    interrupts();
    held = uint16_t(uint32_t(held) | uint32_t(mask));
    return true;
}

bool PortExpander::fittedFor(uint16_t mask) const {
    if (mask == 0) {
        return false;
    }
    for (uint8_t i = 0; i < CHIPS; ++i) {
        const uint32_t chipPins = uint32_t(EVERY_PIN) << (uint32_t(i) * CHIP_PINS);
        if ((uint32_t(mask) & chipPins) != 0 && !chips[i].fitted) {
            return false;
        }
    }
    return true;
}

uint32_t PortExpander::configure(Chip& chip) {
    // IOCON comes first: both chips share INT, and a chip that drove INT high while the other
    // pulled it low would short their outputs. Every other register keeps its power-on value:
    // every pin an input, INT pulled low on a change against the pin's previous level, and the
    // registers read in sequence.
    uint32_t errors = bus.requestAndWait(chip.writeConfig);
    if (errors == 0) {
        errors = bus.requestAndWait(chip.writePullUps);
    }
    if (errors == 0) {
        errors = bus.requestAndWait(chip.writeInterrupts);
    }
    return errors;
}

bool PortExpander::setUp() {
    if (holder != nullptr) {
        logWarning("expander", "another port expander holds INT");
        return false;
    }
    // A build may leave out either chip, so the set-up needs one that answers.
    bool any = false;
    for (Chip& chip : chips) {
        const uint32_t errors = configure(chip);
        chip.fitted = errors == 0;
        chip.lastErrors = errors;
        any = any || chip.fitted;
    }
    if (!any) {
        logInfo("expander", "no MCP23008 answers, error %" PRIu32, chips[0].lastErrors);
        return false;
    }
    for (uint8_t i = 0; i < CHIPS; ++i) {
        if (!chips[i].fitted) {
            logInfo("expander", "no MCP23008 answers at 0x%02x, so E-%u to E-%u stay high",
                    unsigned(ADDRESSES[i]), unsigned(i * CHIP_PINS + 1),
                    unsigned((i + 1) * CHIP_PINS));
        }
    }
    // The first read learns every pin's level. Reading INTCAP and GPIO also lets go of an INT that
    // a restart of the Teensy left low, DS20001919F, section 1.7. A chip whose first read fails
    // stays fitted, and the regular read repeats the read.
    for (uint8_t i = 0; i < CHIPS; ++i) {
        if (!chips[i].fitted) {
            continue;
        }
        const uint32_t errors = bus.requestAndWait(chips[i].read);
        if (errors != 0) {
            logWarning("expander",
                       "the first read of the MCP23008 at 0x%02x failed, error %" PRIu32,
                       unsigned(ADDRESSES[i]), errors);
        }
    }
    // A read that fails leaves INT low, so no further edge comes. The regular read repeats it.
    if (!ticker.attach([this] { requestReads(); }, POLL_US)) {
        logWarning("expander", "the driver tick refused the port expander's reads");
        // No read follows, so the levels of the first reads would only ever grow stale.
        pinLevels = EVERY_PIN_OF_BOTH;
        for (Chip& chip : chips) {
            chip.readUs = 0;
        }
        return false;
    }
    holder = this;
    // Both chips drive INT open-drain, so the pin's pull-up holds it high.
    pinMode(INT_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(INT_PIN), onFall, FALLING);
    armed = true;
    return true;
}

void PortExpander::onFall() {
    holder->fell();
}

void PortExpander::fell() {
    fellUs = nowUs();
    falls = falls + 1;
    rereads = 0;
    requestReads();
}

void PortExpander::requestReads() {
    // The pin interrupt runs ahead of the bus's interrupt, which clears the bits.
    noInterrupts();
    for (uint8_t i = 0; i < CHIPS; ++i) {
        if (chips[i].fitted) {
            pending = uint8_t(uint32_t(pending) | (1u << i));
        }
    }
    interrupts();
    for (Chip& chip : chips) {
        if (chip.fitted) {
            bus.request(chip.read);
        }
    }
}

void PortExpander::done(uint8_t index, uint32_t errors) {
    Chip& chip = chips[index];
    noInterrupts();
    pending = uint8_t(uint32_t(pending) & ~(1u << index));
    const bool roundDone = pending == 0;
    interrupts();
    if (errors != 0) {
        // Only the first failure of a run is noted, so a lost bus does not fill the trace.
        if (!chip.failing) {
            chip.failing = true;
            DEBUG_TRACE("expander read failed", int32_t(errors), index);
        }
        chip.lastErrors = errors;
        return;
    }
    if (chip.failing) {
        chip.failing = false;
        DEBUG_TRACE("expander reads again", index, 0);
    }
    chip.readUs = nowUs();
    const uint32_t noted = falls;
    const uint32_t fell = fellUs;
    // An INTF without a fall the pin interrupt noted comes from an edge before the interrupt was
    // armed. Its moment is unknown, and the read's moment stands in for it.
    const bool fallNoted = noted != chip.fallsTaken;
    chip.fallsTaken = noted;
    const uint8_t intf = chip.regs[AT_INTF];
    const uint32_t changedUs = intf != 0 && fallNoted ? fell : chip.readUs;
    if (intf != 0 && !fallNoted) {
        DEBUG_TRACE("expander change without a fall", intf, index);
    }
    // INTCAP holds the pins at the change, so a pin that changed back before the read still shows
    // the change. GPIO then holds the pins at the read.
    if (intf != 0) {
        take(index, chip.regs[AT_INTCAP], changedUs);
    }
    take(index, chip.regs[AT_GPIO], changedUs);
    // The chips share INT, which falls only when no chip holds it low. A chip that changed after
    // its read while another chip still held INT low leaves INT low once every read has ended,
    // and no fall announces its change.
    if (armed && roundDone && digitalReadFast(INT_PIN) == LOW && rereads < MAX_REREADS) {
        rereads = uint8_t(rereads + 1);
        DEBUG_TRACE("expander INT still low", rereads, 0);
        requestReads();
    }
}

void PortExpander::take(uint8_t index, uint8_t levels, uint32_t timeUs) {
    const uint32_t shift = uint32_t(index) * CHIP_PINS;
    const uint32_t mine = uint32_t(EVERY_PIN) << shift;
    const uint32_t old = pinLevels;
    const uint16_t next = uint16_t((old & ~mine) | (uint32_t(levels) << shift));
    const uint32_t changed = uint32_t(next) ^ old;
    pinLevels = next;
    for (uint8_t i = 0; i < count; ++i) {
        const uint16_t theirs = uint16_t(changed & uint32_t(listeners[i].mask));
        if (theirs != 0) {
            listeners[i].fn(theirs, next, timeUs);
        }
    }
}

}   // namespace io
