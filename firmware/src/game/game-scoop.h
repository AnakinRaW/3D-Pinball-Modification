// GameScoop is the scoop as a game sees it. The scoop holds a ball until the game fires its coil,
// which kicks the ball back onto the playfield. The scoop reports its ball as the pinball events
// BALL_IN_SCOOP and BALL_LEFT_SCOOP.
//
// Design: docs/firmware/components/scoop.md.
#pragma once
#include <stdint.h>

class GameScoop {
public:
    /// Gets whether a ball rests in the scoop.
    virtual bool holding() const = 0;

    /// Gets how long the ball has rested in the scoop, 0 without one.
    virtual uint32_t heldMs() const = 0;

    /// Fires the scoop's coil, which kicks its ball out.
    ///
    /// @return  False while the coil is on or cools down, which fires nothing.
    virtual bool fire() = 0;

protected:
    ~GameScoop() = default;
};
