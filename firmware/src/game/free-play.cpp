#include "free-play.h"
#include "game/game.h"

void defineFreePlay(GameBuilder& game) {
    game.players(Game::MAX_PLAYERS).balls(1);
    game.variable("score").variable("points", FREE_PLAY_POINTS, Scope::GAME);
    // The base mode runs from the game's start to its stop.
    game.mode("play")
        .priority(0)
        .slide("play")
        .lamp("perimeter_left", "rainbow")
        .on("screen_tapped", {"score += points"})
        .on("toggle_switched", {"score += points"})
        .on("screen_held", {"ball.end"});
}
