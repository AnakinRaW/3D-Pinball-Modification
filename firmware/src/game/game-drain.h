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

    /// Gets how many balls the drain knows of in the machine: those in the store, those released
    /// that have not drained, and those on their way from the drain into the store.
    virtual uint8_t known() const = 0;

    /// Starts releasing one ball into the plunger lane. BALL_RELEASED or RELEASE_FAILED follows.
    ///
    /// After RELEASE_FAILED the store stays open, and BALL_RELEASED still follows once the ball
    /// leaves. A further call then tries to release that same ball anew.
    ///
    /// @return  False while a release runs or the store is empty, which starts nothing.
    virtual bool release() = 0;

    /// Gets whether a release runs. RELEASE_FAILED ends it.
    virtual bool releasing() const = 0;

protected:
    ~GameDrain() = default;

private:
    friend class DrainAccess;

    /// Counts the store as holding at least @p balls, with no ball outside it.
    virtual void confirm(uint8_t balls) = 0;

    /// Ends a release and takes the balls off the count that may not be in the store.
    virtual void reset() = 0;
};
