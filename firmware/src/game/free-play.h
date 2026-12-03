// The built-in game of this firmware: free play for one player without rules. Its intro ends at
// once, its play ends only when the player ends the game in the host's menu, and its score stays
// 0. It lights the left perimeter in a rainbow and runs without a card.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "game/game.h"

class FreePlay : public Game {
public:
    const char* id() const override { return "free-play"; }
    const char* title() const override { return "FREE PLAY"; }
    uint8_t players() const override { return 1; }
    int32_t score(uint8_t player) const override;
    void start(Machine& machine) override;
    void play() override;
    void end() override;
    void stop() override {}
    void event(const PinballEvent& e) override;
    void update(uint32_t now) override;

    /// Gets whether the current phase is done: Intro and Post-game are done at once, and Play
    /// never is.
    bool done() const override { return !playing; }

private:
    bool playing = false;
};
