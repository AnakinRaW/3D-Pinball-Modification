#include "game/free-play.h"
#include "game/game.h"
#include "game/rules/interpreter/game-interpreter.h"

static GameInterpreter freePlay(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);

Game* const GAMES[] = {&freePlay};
const size_t GAME_COUNT = sizeof(GAMES) / sizeof(GAMES[0]);
