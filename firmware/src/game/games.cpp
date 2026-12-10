#include "game/free-play.h"
#include <Arduino.h>
#include "game/game.h"
#include "game/rules/interpreter/game-interpreter.h"

// The interpreter holds a game's rules, code and variables in fixed room, which RAM2 takes so
// RAM1 keeps its room for the stacks. Its constructor runs at the start.
DMAMEM static GameInterpreter freePlay(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);

Game* const GAMES[] = {&freePlay};
const size_t GAME_COUNT = sizeof(GAMES) / sizeof(GAMES[0]);
