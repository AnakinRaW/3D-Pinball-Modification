#include "game-lights.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

static_assert(GameLights::SHOWS == 4, "the players' list below names each player");

GameLights::GameLights(Lamps& lamps)
    : players{ShowPlayer(lamps), ShowPlayer(lamps), ShowPlayer(lamps), ShowPlayer(lamps)} {}

void GameLights::clear() {
    for (uint8_t i = 0; i < used; ++i) {
        players[i].stop();
        names[i][0] = '\0';
    }
    used = 0;
}

ShowPlayer* GameLights::add(const char* game, const char* mode) {
    if (used == SHOWS) {
        DEBUG_LOG("GameLights::add: no player is left for %s/%s\n", game, mode);
        return nullptr;
    }
    snprintf(names[used], NAME_BYTES, "%s/%s", game, mode);
    return &players[used++];
}

ShowPlayer* GameLights::find(const char* game, const char* mode) {
    const size_t gameLength = strlen(game);
    for (uint8_t i = 0; i < used; ++i) {
        const char* name = names[i];
        if (strncmp(name, game, gameLength) == 0 && name[gameLength] == '/' &&
            strcmp(name + gameLength + 1, mode) == 0) {
            return &players[i];
        }
    }
    return nullptr;
}

void GameLights::update(uint32_t nowMs) {
    for (uint8_t i = 0; i < used; ++i) {
        players[i].update(nowMs);
    }
}
