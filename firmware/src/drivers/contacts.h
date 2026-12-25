// Reports every contact that a ball closes on the port expander's pins: the ball store's floor
// foils on E-1 and E-2, and the hit targets on any other pin that no switch of the machine takes.
// The port expander keeps a copy of its pins from the moment one changed, so even a ball that
// only grazes a contact is reported, with the moment it touched.
//
// The driver works with either MCP23008 alone, whose contacts it then reads, and a machine without
// both has no contacts. It reports the contacts failed once a chip that answered at the start has
// stopped answering.
//
// Design: docs/firmware/drivers/contacts.md.
#pragma once
#include <Arduino.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "drivers/switch-pins.h"
#include "io/port-expander.h"

class ContactDriver : public Driver {
public:
    /// The bits of the ball store's floor foils on E-1 and E-2, which no configure() moves.
    static constexpr uint16_t FOILS = 0x0003;   // drain design: the store's foils
    /// A contact open for less than this before it closes is bouncing.
    static constexpr uint32_t QUIET_US = 10000;   // contacts model: t_quiet
    /// How long a contact open at begin() counts as open, far longer than any use of it asks for.
    static constexpr uint32_t START_OPEN_US = 1000000;
    /// No working read of the port expander for this long, and the contacts have failed.
    static constexpr uint32_t FAIL_MS = 1000;   // contacts model: t_fail_contacts

    /// Creates a driver that reads the contacts through @p expander.
    ///
    /// It leaves the pins of a default SwitchPins to the switches until configure() names others.
    ///
    /// @param expander  The port expander whose pins the contacts close.
    /// @param queue     The event queue that begin() attaches CONTACT_CLOSED to.
    ContactDriver(io::PortExpander& expander, EventQueue& queue)
        : expander(expander), queue(queue) {}

    /// Leaves the pins of @p switches to the switches, and takes every other pin for contacts.
    ///
    /// @param switches  The switches' pins. A pin of FOILS among them stays a contact.
    /// @note            The main task calls it before begin(). A later call changes nothing.
    void configure(const SwitchPins& switches);

    /// Gets the pins that take a contact, bit n for E-(n+1).
    uint16_t pins() const { return watched; }

    /// Gets the pins a hit target may sit on, which are those of pins() without FOILS.
    uint16_t targetPins() const { return uint16_t(watched & ~uint32_t(FOILS)); }

    /// Gets the pins of pins() that an MCP23008 reads, bit n for E-(n+1).
    ///
    /// @return  0 before begin() and after a failed begin().
    uint16_t fitted() const;

    /// Attaches the pins of pins() to the port expander and publishes CONTACT_CLOSED from then on.
    ///
    /// A closure counts only after its contact has been open for QUIET_US, so a bouncing contact
    /// gives one event. The event carries how long the contact was open. A contact open at the call
    /// counts as open for START_OPEN_US. A second call returns what the first returned.
    ///
    /// A missing MCP23008 leaves its contacts open, and begin() returns true with one chip and
    /// without any.
    ///
    /// @return  False when the event queue takes no further queue, or
    ///          when the port expander refuses the pins. It refuses them when its set-up
    ///          found the driver tick full, and when another driver holds one of the pins.
    /// @note    The main task calls it before the main loop. It waits for the port expander's
    ///          set-up.
    bool begin() override;

    /// Gets the pins of pins() whose contact is closed, bit n for E-(n+1), as the last working read
    /// of their chip found them.
    ///
    /// @return  0 before begin() and after a failed begin().
    /// @note    Any task or interrupt may call it.
    uint16_t closed() const;

    /// Gets how many closures the driver has found since begin(), each one it publishes or would
    /// publish into a full queue, so a closure shorter than a read counts as well.
    ///
    /// @return  The count, which wraps at 2^32.
    /// @note    Any task may call it.
    uint32_t closures() const { return closureCount; }

    /// Gets the pin of the last closure, n for E-(n+1).
    ///
    /// @return  0 before the first closure.
    /// @note    Any task may call it.
    uint8_t lastClosed() const { return lastPin; }

    /// Gets part 0 as failed once no read of a fitted chip has worked for FAIL_MS.
    ///
    /// The code holds the I²C controller's error flags of the failing chip's last failed read. The
    /// part works again once every fitted chip reads again.
    Fault failed() const override;

private:
    /// Gets the pins that @p switches leave to the contacts, FOILS always among them.
    static constexpr uint16_t freeOf(const SwitchPins& switches) {
        return uint16_t(~uint32_t(switches.mask()) | FOILS);
    }

    /// An estimate: two closures of each of eight contacts between two passes of the main loop
    static constexpr uint32_t QUEUE_DEPTH = 16;

    /// Publishes CONTACT_CLOSED for every contact in @p changed that closed after QUIET_US open,
    /// with its pin as the source and the time it was open as the payload.
    ///
    /// @param changed  The pins that changed, bit 0 for E-1.
    /// @param levels   Every pin's level after the change, 1 for an open contact.
    /// @param timeUs   nowUs() at the moment of the change.
    /// @note           Runs in the bus's interrupt.
    void change(uint16_t changed, uint16_t levels, uint32_t timeUs);

    io::PortExpander& expander;
    EventQueue& queue;
    uint16_t watched = freeOf(SwitchPins{});   // the pins that take a contact
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    uint32_t openedUs[io::PortExpander::PINS] = {};   // nowUs() when each pin's contact last opened
    volatile uint32_t closureCount = 0;               // the closures change() found
    volatile uint8_t lastPin = 0;                     // the pin of the last of them
};
