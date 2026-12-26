// Reports the presses of the machine's two flipper buttons, microswitches that each close a pin of
// the port expander. Bounce2's debouncers read both pins from the port expander's levels on
// every driver tick, so FLIPPER_BUTTON carries the moment of the tick that saw the button move.
// The game can ask whether a button is held at any time.
//
// A switch's bounce gives one event. A button let go right after a press still ends on an event
// with the state it rests in. A machine may leave the buttons out, and fitted()
// tells whether it has them.
//
// Design: docs/firmware/drivers/flipper-buttons.md.
#pragma once
#include <Arduino.h>
#include <Bounce2.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "drivers/switch-pins.h"
#include "io/port-expander.h"

class FlipperButtons : public Driver {
public:
    /// A change this soon after a report is bounce.
    static constexpr uint16_t QUIET_MS = 50;   // controls model: t_bounce
    static constexpr uint8_t BUTTONS = 2;
    static constexpr uint8_t LEFT = 0;    // the source of the left button's FLIPPER_BUTTON
    static constexpr uint8_t RIGHT = 1;   // the source of the right button's FLIPPER_BUTTON

    /// Creates a driver that reads the buttons through @p expander and publishes into @p queue.
    ///
    /// The buttons close the pins SwitchPins gives them until configure() names others.
    ///
    /// @param expander  The port expander whose pins the buttons close.
    /// @param queue     The event queue that begin() attaches FLIPPER_BUTTON to.
    /// @param ticker    The driver tick that begin() attaches the debouncers' update to.
    FlipperButtons(io::PortExpander& expander, EventQueue& queue, DriverTick& ticker)
        : expander(expander), queue(queue), ticker(ticker),
          buttons{Button(expander), Button(expander)} {
        configure(SwitchPins{}.flipperLeft, SwitchPins{}.flipperRight);
    }

    /// Takes the pins the buttons close, each n for E-n.
    ///
    /// @param left   The left button's pin. 0 stands for a machine without flipper buttons. With
    /// one
    ///               past E-16 begin() fails.
    /// @param right  The right button's pin, as for @p left.
    /// @note         The main task calls it before begin(). A later call changes nothing.
    void configure(uint8_t left, uint8_t right);

    /// Attaches the buttons' pins to the port expander, and publishes FLIPPER_BUTTON from then on.
    ///
    /// An event carries the button as its source and 1 for a press or 0 for a release as its
    /// payload. A button's debouncer reports a change on the first driver tick that sees it and
    /// then ignores the button for QUIET_MS. A button that rests in the other state once QUIET_MS
    /// has passed gives an event on the next tick. A second call returns what the first returned.
    ///
    /// Without a pin for each button, or where no MCP23008 reads one of them, the machine has no
    /// flipper buttons. begin() then returns true, no event comes and fitted() gives false.
    ///
    /// @return  False when the event queue takes no further queue, when the driver tick has no
    ///          free slot, or when the port expander
    ///          refuses the pins. It refuses them when its set-up found the driver tick full, and
    ///          when another driver holds one of them.
    /// @note    The main task calls it before the main loop. It waits for the port expander's
    ///          set-up.
    bool begin() override;

    /// Gets whether @p button is held, as its debouncer last reported it.
    ///
    /// @param button  LEFT or RIGHT.
    /// @return        False before begin(), after a failed begin() and for a button past RIGHT.
    /// @note          Any task or interrupt may call it.
    bool pressed(uint8_t button) const;

    /// Gets whether the machine has both buttons, false before begin() and after a failed begin().
    bool fitted() const { return ready; }

private:
    /// Both buttons report at most once every QUIET_MS each, and the main loop reads the queue far
    /// more often. Four events, a power of two, leave room for two of each the main loop has not
    /// read yet.
    static constexpr uint32_t QUEUE_DEPTH = 4;

    /// Bounce2's debouncer in lock-out mode, which reads one button's pin from the port expander's
    /// last read.
    class Button : public Debouncer {
    public:
        explicit Button(const io::PortExpander& expander) : expander(expander) {}

        /// Takes the level the pin has now as the debounced state.
        void start() { begin(); }

        uint16_t pin = 0;   // the button's pin, as PortExpander::maskOf() gives it

    protected:
        /// Gets the level of the pin, true while the button is released.
        bool readCurrentState() override;

    private:
        const io::PortExpander& expander;
    };

    /// Updates both debouncers and publishes the state each one reports as changed.
    ///
    /// @note  Runs on the driver tick.
    void check();

    io::PortExpander& expander;
    EventQueue& queue;
    DriverTick& ticker;
    Button buttons[BUTTONS];
    uint8_t numbers[BUTTONS] = {};   // the buttons' pins, n for E-n
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    volatile bool ready = false;   // the debouncers have taken the buttons' state at begin()
};
