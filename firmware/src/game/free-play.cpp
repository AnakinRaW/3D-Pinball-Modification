#include "game/free-play.h"
#include "components/lamps.h"
#include "game/machine.h"

constexpr Layer LIGHTS = {0, 0};   // the game's one layer of lamps

int32_t FreePlay::score(uint8_t player) const {
    (void)player;
    return 0;
}

void FreePlay::start(Machine& machine) {
    playing = false;
    machine.lamps.groups(LIGHTS).perimeterLeft.set(Paint(RainbowColors_p, By::POSITION));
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
