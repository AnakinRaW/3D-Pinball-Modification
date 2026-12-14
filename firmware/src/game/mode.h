// A part of a game's rules that runs for a while, such as a skill shot after the launch, a ball
// save or a multiball. The game starts its modes on a mode stack, which orders them by priority
// and gives each a key. A mode's key and priority form its layer, on which it lights lamps, shows a
// slide and plays a track. When the mode ends, the stack removes what its layer holds there.
//
// Design: docs/firmware/game-abstraction.md, Modes.
#pragma once
#include "game/layer.h"
#include "game/pinball-event.h"
#include <stdint.h>

struct Machine;

class Mode {
public:
    virtual ~Mode() = default;

    /// Gets the mode's place in the stack. The base mode has priority 0.
    virtual uint8_t priority() const = 0;

    /// Gets the key the mode stack gave the mode at its start. No other running mode has it.
    uint8_t key() const { return stackKey; }

    /// Gets the layer the lamps, the screen and the sounds take for the mode: its key and its
    /// priority.
    Layer layer() const { return Layer{stackKey, priority()}; }

    /// Sets the mode up.
    ///
    /// @param machine  The components the mode reaches the playfield through, valid until stop().
    /// @note           The mode stack calls it once the mode has its key.
    virtual void start(Machine& machine) = 0;

    /// Ends what the mode started beyond its lamps, its slide and its track, which the mode stack
    /// removes.
    virtual void stop() {}

    /// Handles a pinball event.
    ///
    /// @return  True takes the event, and the modes below never see it.
    virtual bool event(const PinballEvent& e) = 0;

    /// Runs the mode's timed work once per pass of the main loop.
    ///
    /// @param now  The time of this pass, as nowUs() gives it.
    virtual void update(uint32_t now) { (void)now; }

    /// Gets whether the mode has ended itself. The stack stops it after the call that said so.
    virtual bool done() const { return false; }

private:
    friend class ModeStack;
    uint8_t stackKey = 0;
};

/// Gets the priority a priority list orders the running modes by.
inline uint8_t priorityOf(const Mode* mode) {
    return mode->priority();
}
