// Takes the course of a running game that its events and scores leave open: the ball each player
// plays and each mode's start and end. The replay recorder writes it into the game's replay.
//
// Design: docs/firmware/replays.md, Format.
#pragma once

#include <cstdint>

class GameJournal {
public:
    /// How a mode's entry in the journal changed it.
    enum class ModeOutcome : uint8_t { STARTED, COMPLETED, FAILED };

    /// Takes a ball's start.
    ///
    /// @param player  The player whose ball starts, counted from 0.
    /// @param ball    The ball the players play, counted from 1. An extra ball repeats it.
    /// @note          The game calls it at the first ball of Play and at each ball that follows.
    virtual void ballStarted(uint8_t player, uint8_t ball) = 0;

    /// Takes a mode's start or end.
    ///
    /// @param mode     The mode's name, valid during the call.
    /// @param outcome  STARTED at its start. At its end COMPLETED where it was completed, and
    ///                 FAILED for every other end, the end of the game included.
    /// @note           The game leaves out its base mode, which runs through the whole game.
    virtual void modeChanged(const char* mode, ModeOutcome outcome) = 0;

protected:
    ~GameJournal() = default;
};
