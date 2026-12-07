#include "game/free-play.h"
#include "game/game.h"

static FreePlay freePlay;

Game* const GAMES[] = {&freePlay};
const size_t GAME_COUNT = sizeof(GAMES) / sizeof(GAMES[0]);
