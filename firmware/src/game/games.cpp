#include "game/free-play.h"
#include "game/game.h"
#include "game/rules/interpreter/game-interpreter.h"

// Free play runs on an interpreter in the PSRAM, as the games of the card do, so RAM2's heap keeps
// its room for the lighting. Its constructor runs at the start.
EXTMEM static GameInterpreter freePlay(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);

Game* const GAMES[] = {&freePlay};
const size_t GAME_COUNT = sizeof(GAMES) / sizeof(GAMES[0]);
