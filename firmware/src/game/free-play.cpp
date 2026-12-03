#include "game/free-play.h"

int32_t FreePlay::score(uint8_t player) const {
    (void)player;
    return 0;
}

void FreePlay::start(Machine& machine) {
    (void)machine;
    playing = false;
}

void FreePlay::play() {
    playing = true;
}

void FreePlay::end() {
    playing = false;
}

void FreePlay::event(const PinballEvent& e) {
    (void)e;
}

void FreePlay::update(uint32_t now) {
    (void)now;
}
