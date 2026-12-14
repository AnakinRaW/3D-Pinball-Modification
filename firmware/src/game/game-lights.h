// GameLights holds the light shows of the game that was read last: a show player for each mode
// whose key lights names a file of lights/, filled when the game is read, since a show's file is
// parsed only then. A mode's light show plays on the mode's layer while the mode runs.
//
// Design: docs/firmware/game-files.md, Lamps.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "components/show-player.h"

class Lamps;

class GameLights {
public:
    static constexpr uint8_t SHOWS = 4;        // a decision: the light shows of one game
    static constexpr size_t NAME_BYTES = 64;   // a game's id and a mode's name, joined by a slash

    /// Creates the players on @p lamps, each without a show.
    explicit GameLights(Lamps& lamps);

    GameLights(const GameLights&) = delete;
    GameLights& operator=(const GameLights&) = delete;

    /// Stops every show and gives back every player, for the light shows of the next game.
    void clear();

    /// Takes a free player for the show of a mode.
    ///
    /// @param game  The game's id, such as "star-hunt".
    /// @param mode  The mode's name, such as "jackpot".
    /// @return      The player, which holds no show until ShowPlayer::load(). nullptr where all
    ///              SHOWS players are taken since clear().
    ShowPlayer* add(const char* game, const char* mode);

    /// Gets the player of a mode's show.
    ///
    /// @return  nullptr where add() gave no player for the mode since clear().
    ShowPlayer* find(const char* game, const char* mode);

    /// Gets how many players add() gave since clear().
    uint8_t count() const { return used; }

    /// Starts every step due at @p nowMs of the light shows that play and ends every effect whose
    /// time is over.
    ///
    /// @param nowMs  A clock in milliseconds that never runs back, such as millis().
    /// @note         The game calls it in every pass while it runs.
    void update(uint32_t nowMs);

private:
    ShowPlayer players[SHOWS];
    char names[SHOWS][NAME_BYTES] = {};
    uint8_t used = 0;
};
