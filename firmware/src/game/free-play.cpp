#include "free-play.h"
#include "game/game.h"

void defineFreePlay(GameBuilder& game) {
    game.players(Game::MAX_PLAYERS).balls(1);
    game.variable("score").variable("points", FREE_PLAY_POINTS, Scope::GAME);
    game.card("TAP", "Every tap on the screen scores points.")
        .card("TOGGLE", "The toggle switch scores as a tap does.")
        .card("HOLD", "A finger held on the screen ends the ball.");
    // The base mode runs from the game's start to its stop.
    game.mode(FREE_PLAY_MODE)
        .priority(0)
        .slide("play")
        .lamp("perimeter_left", LampColor::RAINBOW)
        .on(EventType::SCREEN_TAPPED, {"score += points"})
        .on(EventType::TOGGLE_SWITCHED, {"score += points"})
        .on(EventType::SCREEN_HELD, {"ball.end"});
}
