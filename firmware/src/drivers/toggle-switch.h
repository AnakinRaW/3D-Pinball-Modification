// Reports the position of the machine's toggle switch, which closes a pin of the port expander.
// Bounce2's debouncer reads the pin from the port expander's levels on every driver tick, so
// TOGGLE_SWITCHED carries the moment of the tick that saw the switch flipped. The game can read the
// position at any time.
//
// The contact's bounce gives one event. A switch flipped back right after a flip still ends on an
// event with the position it rests in. A machine may leave the switch out, and
// fitted() tells whether it has one.
//
// Design: docs/firmware/drivers/controls.md.
#pragma once
#include <Arduino.h>
#include <Bounce2.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "drivers/switch-pins.h"
#include "io/port-expander.h"

class ToggleSwitch : public Driver {
public:
    /// A change this soon after a report is bounce.
    static constexpr uint16_t QUIET_MS = 50;   // controls model: t_bounce
    static constexpr uint8_t SWITCH = 0;   // the source of TOGGLE_SWITCHED, the build's one switch

    /// Creates a driver that reads the switch through @p expander and publishes into @p queue.
    ///
    /// The switch closes the pin SwitchPins gives it until configure() names another.
    ///
    /// @param expander  The port expander whose pin the switch closes.
    /// @param queue     The event queue that begin() attaches TOGGLE_SWITCHED to.
    /// @param ticker    The driver tick that begin() attaches the debouncer's update to.
    ToggleSwitch(io::PortExpander& expander, EventQueue& queue, DriverTick& ticker)
        : expander(expander), queue(queue), ticker(ticker), contact(expander) {}

    /// Takes the pin the switch closes.
    ///
    /// @param pin  The port expander's pin, n for E-n. 0 stands for a machine without the switch.
    ///             With one past E-16 begin() fails.
    /// @note       The main task calls it before begin(). A later call changes nothing.
    void configure(uint8_t pin);

    /// Attaches the switch's pin to the port expander, and publishes TOGGLE_SWITCHED from then on.
    ///
    /// An event carries the position the switch moved to, and only a position that differs from
    /// the one last reported. The debouncer reports a change on the first driver tick that sees
    /// it and then ignores the pin for QUIET_MS. A switch that rests in another position once
    /// QUIET_MS has passed gives an event on the next tick. A second call returns what the first
    /// returned.
    ///
    /// Without a pin, or where no MCP23008 reads it, the machine has no switch. begin() then
    /// returns true, no event comes and fitted() gives false.
    ///
    /// @return  False when the event queue takes no further queue, when the driver tick has no
    ///          free slot, or when the port expander refuses the pin. It
    ///          refuses the pin when its set-up found the driver tick full, and when another driver
    ///          holds it.
    /// @note    The main task calls it before the main loop. It waits for the port expander's
    ///          set-up.
    bool begin() override;

    /// Gets the position printed on the switch, 1 or 0, as the debouncer last reported it.
    ///
    /// @return  0 before begin(), after a failed begin() and without a switch.
    /// @note    Any task or interrupt may call it.
    uint8_t position() const;

    /// Gets whether the machine has the switch, false before begin() and after a failed begin().
    bool fitted() const { return ready; }

private:
    /// The switch reports at most once every QUIET_MS, and the main loop reads the queue far more
    /// often. Two events, a power of two, leave room for one the main loop has not read yet.
    static constexpr uint32_t QUEUE_DEPTH = 2;

    /// Bounce2's debouncer in lock-out mode, which reads the switch's pin from the port
    /// expander's last read.
    class Contact : public Debouncer {
    public:
        explicit Contact(const io::PortExpander& expander) : expander(expander) {}

        /// Takes the level the pin has now as the debounced state.
        void start() { begin(); }

        uint16_t pin = io::PortExpander::maskOf(SwitchPins{}.toggle);   // the switch's pin

    protected:
        /// Gets the level of the pin, true while the contact is open.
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
    uint8_t number = SwitchPins{}.toggle;   // the switch's pin, n for E-n
    Contact contact;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    volatile bool ready = false;   // the debouncer has taken the position at begin()
};
