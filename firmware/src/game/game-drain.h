// GameDrain is the drain as a game sees it. The game counts the balls in the drain's store and
// releases one at a time into the plunger lane. The drain reports what happens to its balls as
// pinball events, such as BALL_DRAINED and BALL_RELEASED.
//
// Design: docs/firmware/components/drain.md.
#pragma once
#include <stdint.h>

class GameDrain {
public:
    /// The store's two places. A released ball leaves from the front.
    enum class Place : uint8_t { FRONT, BACK };

    /// Gets how many balls rest in the store.
    virtual uint8_t stored() const = 0;

    /// Gets whether a ball rests at a place of the store.
    virtual bool ballAt(Place place) const = 0;

    /// Starts releasing one ball into the plunger lane. BALL_RELEASED or RELEASE_FAILED follows.
    ///
    /// @return  False while a release runs or the store is empty, which starts nothing.
    virtual bool release() = 0;

    /// Gets whether a release runs.
    virtual bool releasing() const = 0;

protected:
    ~GameDrain() = default;
};
