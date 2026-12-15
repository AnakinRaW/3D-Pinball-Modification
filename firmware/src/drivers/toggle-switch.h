// Reports the position of the machine's toggle switch, which closes E-3 of the port expander.
// Bounce2's debouncer reads E-3 from the port expander's levels on every driver tick, so
// TOGGLE_SWITCHED carries the moment of the tick that saw the switch flipped. The game can read the
// position at any time.
//
// The contact's bounce gives one event. A switch flipped back right after a flip still ends on an
// event with the position it rests in. The driver reports the switch failed when no MCP23008 reads
// E-3 at the start.
//
// Design: docs/firmware/drivers/controls.md.
#pragma once
#include <Arduino.h>
#include <Bounce2.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "io/port-expander.h"

class ToggleSwitch : public Driver {
public:
    /// A change this soon after a report is bounce.
    static constexpr uint16_t QUIET_MS = 50;   // controls model: t_bounce
    static constexpr uint8_t SWITCH = 0;   // the source of TOGGLE_SWITCHED, the build's one switch
    static constexpr uint8_t PIN = 0x04;   // controls design: E-3 of the port expander

    /// Creates a driver that reads the switch through @p expander and publishes into @p queue.
    ///
    /// @param expander  The port expander whose pin E-3 the switch closes.
    /// @param queue     The event queue that begin() attaches TOGGLE_SWITCHED to.
    /// @param ticker    The driver tick that begin() attaches the debouncer's update to.
    ToggleSwitch(io::PortExpander& expander, EventQueue& queue, DriverTick& ticker)
        : expander(expander), queue(queue), ticker(ticker), contact(expander) {}

    /// Attaches E-3 to the port expander, and publishes TOGGLE_SWITCHED from then on.
    ///
    /// An event carries the position the switch moved to, and only a position that differs from
    /// the one last reported. The debouncer reports a change on the first driver tick that sees
    /// it and then ignores E-3 for QUIET_MS. A switch that rests in another position once QUIET_MS
    /// has passed gives an event on the next tick. A second call returns what the first returned.
    ///
    /// @return  False when the event queue takes no further queue, when the driver tick has no
    ///          free slot, when no MCP23008 reads E-3, or when the port expander refuses E-3. It
    ///          refuses the pin when its set-up found the driver tick full, and when another driver
    ///          holds E-3.
    /// @note    The main task calls it before the main loop. It waits for the port expander's
    ///          set-up.
    bool begin() override;

    /// Gets the position printed on the switch, 1 or 0, as the debouncer last reported it.
    ///
    /// @return  0 before begin() and after a failed begin().
    /// @note    Any task or interrupt may call it.
    uint8_t position() const;

    /// Gets part 0 as failed from a begin() that found no MCP23008 reading E-3.
    ///
    /// The part stays failed until the next start. The code holds the I²C controller's error flags
    /// of the set-up's write the chip left unanswered.
    Fault failed() const override;

private:
    /// The switch reports at most once every QUIET_MS, and the main loop reads the queue far more
    /// often. Two events, a power of two, leave room for one the main loop has not read yet.
    static constexpr uint32_t QUEUE_DEPTH = 2;

    /// Bounce2's debouncer in lock-out mode, which reads E-3 from the port expander's last read.
    class Contact : public Debouncer {
    public:
        explicit Contact(const io::PortExpander& expander) : expander(expander) {}

        /// Takes the level E-3 has now as the debounced state.
        void start() { begin(); }

    protected:
        /// Gets the level of E-3, true while the contact is open.
        bool readCurrentState() override;

    private:
        const io::PortExpander& expander;
    };

    /// Updates the debouncer and publishes the position it reports as changed.
    ///
    /// @note  Runs on the driver tick.
    void check();

    io::PortExpander& expander;
    EventQueue& queue;
    DriverTick& ticker;
    Contact contact;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    bool missing = false;          // no MCP23008 read E-3 at begin()
    volatile bool ready = false;   // the debouncer has taken the position at begin()
};
