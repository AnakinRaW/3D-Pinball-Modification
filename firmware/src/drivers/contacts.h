// Reports every contact that a ball closes on the port expander's pins E-1, E-2 and E-4 to E-7:
// the ball store's floor foils and the playfield's hit targets. The port expander keeps a copy of
// its pins from the moment one changed, so even a ball that only grazes a contact is reported, with
// the moment it touched.
//
// The driver also reports the contacts failed when no MCP23008 reads their pins at the start, and
// once the port expander has stopped answering.
//
// Design: docs/firmware/drivers/contacts.md.
#pragma once
#include <Arduino.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "io/port-expander.h"

class ContactDriver : public Driver {
public:
    /// The bits of E-1, E-2 and E-4 to E-7. E-3 carries the toggle switch. E-8 is free.
    static constexpr uint8_t PINS = 0x7B;   // motherboard design: the contacts' E pins
    /// A contact open for less than this before it closes is bouncing.
    static constexpr uint32_t QUIET_US = 10000;   // contacts model: t_quiet
    /// No working read of the port expander for this long, and the contacts have failed.
    static constexpr uint32_t FAIL_MS = 1000;   // contacts model: t_fail_contacts

    /// Creates a driver that reads the contacts through @p expander.
    ///
    /// @param expander  The port expander whose pins in PINS the contacts close.
    /// @param queue     The event queue that begin() attaches CONTACT_CLOSED to.
    ContactDriver(io::PortExpander& expander, EventQueue& queue)
        : expander(expander), queue(queue) {}

    /// Attaches the pins in PINS to the port expander and publishes CONTACT_CLOSED from then on.
    ///
    /// A closure counts only after its contact has been open for QUIET_US, so a bouncing contact
    /// gives one event. A contact open at the call counts as open long enough. A second call
    /// returns what the first returned.
    ///
    /// @return  False when the event queue takes no further queue, when no MCP23008 reads E-1 to
    ///          E-8, or when the port expander refuses the pins. It refuses them when its set-up
    ///          found the driver tick full, and when another driver holds one of the pins.
    /// @note    The main task calls it before the main loop. It waits for the port expander's
    ///          set-up.
    bool begin() override;

    /// Gets the pins whose contact is closed, bit 0 for E-1 up to bit 6 for E-7, as the port
    /// expander's last working read found them.
    ///
    /// @return  0 before begin() and after a failed begin().
    /// @note    Any task or interrupt may call it.
    uint8_t closed() const;

    /// Gets part 0 as failed from a begin() that found no MCP23008 reading E-1 to E-8, or once no
    /// read of the port expander has worked for FAIL_MS.
    ///
    /// A missing chip keeps the part failed until the next start, with the I²C controller's error
    /// flags of the set-up's write it left unanswered as the code. Otherwise the code holds the
    /// flags of the last failed read, and the part works again with the next read that works.
    Fault failed() const override;

private:
    /// An estimate: two closures of each of the six contacts between two passes of the main loop,
    /// rounded up to a power of two
    static constexpr uint32_t QUEUE_DEPTH = 16;

    /// Publishes CONTACT_CLOSED for every contact in @p changed that closed after QUIET_US open,
    /// with its pin as the source.
    ///
    /// @param changed  The pins that changed, bit 0 for E-1.
    /// @param levels   Every pin's level after the change, 1 for an open contact.
    /// @param timeUs   nowUs() at the moment of the change.
    /// @note           Runs in the bus's interrupt.
    void change(uint16_t changed, uint16_t levels, uint32_t timeUs);

    io::PortExpander& expander;
    EventQueue& queue;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    bool missing = false;   // no MCP23008 read the contacts' pins at begin()
    uint32_t openedUs[io::PortExpander::PINS] = {};   // nowUs() when each pin's contact last opened
};
