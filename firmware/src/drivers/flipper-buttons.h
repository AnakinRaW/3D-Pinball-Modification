// Reports the presses of the machine's two flipper buttons, microswitches that close E-9 and E-10
// of the port expander. Bounce2's debouncers read both pins from the port expander's levels on
// every driver tick, so FLIPPER_BUTTON carries the moment of the tick that saw the button move.
// The game can ask whether a button is held at any time.
//
// A switch's bounce gives one event. A button let go right after a press still ends on an event
// with the state it rests in. The driver reports the buttons failed when no MCP23008 reads E-9 and
// E-10 at the start.
//
// Design: docs/firmware/drivers/flipper-buttons.md.
#pragma once
#include <Arduino.h>
#include <Bounce2.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "io/port-expander.h"

class FlipperButtons : public Driver {
public:
    /// A change this soon after a report is bounce.
    static constexpr uint16_t QUIET_MS = 50;   // controls model: t_bounce
    static constexpr uint8_t BUTTONS = 2;
    static constexpr uint8_t LEFT = 0;    // the source of the left button's FLIPPER_BUTTON
    static constexpr uint8_t RIGHT = 1;   // the source of the right button's FLIPPER_BUTTON
    /// The pins of the buttons, bit n for E-(n+1): the left button on E-9, the right on E-10.
    static constexpr uint16_t PINS[BUTTONS] = {0x0100, 0x0200};   // port-expander design

    /// Creates a driver that reads the buttons through @p expander and publishes into @p queue.
    ///
    /// @param expander  The port expander whose pins E-9 and E-10 the buttons close.
    /// @param queue     The event queue that begin() attaches FLIPPER_BUTTON to.
    /// @param ticker    The driver tick that begin() attaches the debouncers' update to.
    FlipperButtons(io::PortExpander& expander, EventQueue& queue, DriverTick& ticker)
        : expander(expander), queue(queue), ticker(ticker),
          buttons{Button(expander, PINS[LEFT]), Button(expander, PINS[RIGHT])} {}

    /// Attaches E-9 and E-10 to the port expander, and publishes FLIPPER_BUTTON from then on.
    ///
    /// An event carries the button as its source and 1 for a press or 0 for a release as its
    /// payload. A button's debouncer reports a change on the first driver tick that sees it and
    /// then ignores the button for QUIET_MS. A button that rests in the other state once QUIET_MS
    /// has passed gives an event on the next tick. A second call returns what the first returned.
    ///
    /// @return  False when the event queue takes no further queue, when the driver tick has no
    ///          free slot, when no MCP23008 reads E-9 and E-10, or when the port expander refuses
    ///          the pins. It refuses them when its set-up found the driver tick full, and when
    ///          another driver holds one of them.
    /// @note    The main task calls it before the main loop. It waits for the port expander's
    ///          set-up.
    bool begin() override;

    /// Gets whether @p button is held, as its debouncer last reported it.
    ///
    /// @param button  LEFT or RIGHT.
    /// @return        False before begin(), after a failed begin() and for a button past RIGHT.
    /// @note          Any task or interrupt may call it.
    bool pressed(uint8_t button) const;

    /// Gets part 0 as failed from a begin() that found no MCP23008 reading E-9 and E-10.
    ///
    /// The part stays failed until the next start. The code holds the I²C controller's error flags
    /// of the set-up's write the chip left unanswered.
    Fault failed() const override;

private:
    /// Both buttons report at most once every QUIET_MS each, and the main loop reads the queue far
    /// more often. Four events, a power of two, leave room for two of each the main loop has not
    /// read yet.
    static constexpr uint32_t QUEUE_DEPTH = 4;

    /// Bounce2's debouncer in lock-out mode, which reads one button's pin from the port expander's
    /// last read.
    class Button : public Debouncer {
    public:
        Button(const io::PortExpander& expander, uint16_t pin) : expander(expander), pin(pin) {}

        /// Takes the level the pin has now as the debounced state.
        void start() { begin(); }

    protected:
        /// Gets the level of the pin, true while the button is released.
        bool readCurrentState() override;

    private:
        const io::PortExpander& expander;
        const uint16_t pin;
    };

    /// Updates both debouncers and publishes the state each one reports as changed.
    ///
    /// @note  Runs on the driver tick.
    void check();

    io::PortExpander& expander;
    EventQueue& queue;
    DriverTick& ticker;
    Button buttons[BUTTONS];
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    bool missing = false;          // no MCP23008 read E-9 and E-10 at begin()
    volatile bool ready = false;   // the debouncers have taken the buttons' state at begin()
};
