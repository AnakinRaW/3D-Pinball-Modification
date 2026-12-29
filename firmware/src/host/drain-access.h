// Opens the functions of the drain that only the game host calls to the host. The drain keeps them
// private, so a game cannot call them through its Machine.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "game/game-drain.h"
#include <stdint.h>

class DrainAccess {
public:
    /// Takes the player's word that the store holds at least @p balls and that no ball lies
    /// outside it.
    ///
    /// @note  A release of a ball that is not there ends with RELEASE_FAILED.
    static void confirm(GameDrain& drain, uint8_t balls) { drain.confirm(balls); }

    /// Ends the stopped game's release and closes the store.
    ///
    /// The balls that only the player's word gave and the ball whose release failed leave the
    /// count, unless the store shows them. The next game then asks for them.
    ///
    /// @note  The host calls it when it switches games.
    static void reset(GameDrain& drain) { drain.reset(); }
};
