// The built-in game of this firmware: free play for one player without rules. Its intro ends at
// once. During play every tap on the screen and every move of the toggle switch scores POINTS, and
// a finger that rests on the screen ends play as the last ball's drain would. It shows its score in
// the middle of the screen, lights the left perimeter in a rainbow and runs without a card.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "game/game.h"
#include <lvgl.h>

class FreePlay : public Game {
public:
    /// What a tap or a move of the toggle switch scores, a decision.
    static constexpr int32_t POINTS = 1000;

    const char* id() const override { return "free-play"; }
    const char* title() const override { return "FREE PLAY"; }
    uint8_t players() const override { return 1; }
    int32_t score(uint8_t player) const override;
    void start(Machine& machine) override;
    void play() override;
    void end() override;
    void stop() override;
    void event(const PinballEvent& e) override;
    void update(uint32_t now) override;

    /// Gets whether the current phase is done: Intro and Post-game are done at once, and Play
    /// once a finger has rested on the screen.
    bool done() const override { return !playing || over; }

private:
    /// Writes the score into its label.
    void showScore();

    bool playing = false;
    bool over = false;   // a finger has rested on the screen during play
    int32_t points = 0;
    lv_obj_t* scoreLabel = nullptr;   // on the game's slide, which the host clears after stop()
};
