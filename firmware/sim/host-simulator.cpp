#include "host-simulator.h"
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <string.h>
#include "components/config.h"
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"
#include "core/clock.h"
#include "drivers/lighting.h"
#include "game/game.h"
#include "host/views/view-files.h"
#include "host/game-host.h"
#include "host/host-lights.h"
#include "host/host-screens.h"
#include "video-simulator.h"

namespace {

/// The browser's card, which is always in.
struct CardIn : FaultSource {
    Fault failed() const override { return {}; }
};

// The lamps run without a chain, since the Studio shows the machine's lamps.
Lighting lighting;
Lamps lamps(lighting);
RotatingSeaLion seaLion;
CardIn cardIn;
GameHost* host = nullptr;
HostScreens* screens = nullptr;

}   // namespace

void hostBegin(Screen& screen, Touch& touch) {
    if (host != nullptr || videoPlayer() == nullptr) {
        return;
    }
    static Config config(videoFiles());
    config.begin();
    static Machine machine{screen,       videoSounds(), lamps,      *videoPlayer(),
                           videoFiles(), seaLion,       viewFiles()};
    // The video player runs in videoPass(), so the host offers the events to the screen and the
    // sounds alone.
    static HostLights lights(lamps);
    static GameHost made(machine, {nullptr, nullptr, &lights});
    static Backlight backlight;
    backlight.begin();
    static HostScreens shown(made, screen, videoFiles(), cardIn, config, videoSounds(), touch,
                             backlight);
    // The heap still has room for libyaml's buffers, as at the machine's start.
    shown.loadSaved(GAMES, GAME_COUNT);
    made.add(screen);
    made.add(videoSounds());
    made.begin(GAMES, GAME_COUNT, false, false);
    shown.begin();
    host = &made;
    screens = &shown;
}

void hostDispatch(const DriverEvent& e) {
    if (host != nullptr) {
        host->dispatch(e);
    }
}

bool hostPlay(const char* id) {
    const Game* game = nullptr;
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        if (strcmp(GAMES[i]->id(), id) == 0) {
            game = GAMES[i];
        }
    }
    if (game == nullptr) {
        return false;
    }
    if (screens == nullptr || screens->stage() != HostScreens::Stage::CHOICE) {
        return true;
    }
    for (uint8_t c = 0; c < screens->gameCount(); ++c) {
        if (strcmp(screens->gameCard(c).name, game->title()) == 0) {
            screens->play(c);
        }
    }
    return true;
}

void hostPass() {
    if (host == nullptr) {
        return;
    }
    host->update(nowUs());
    screens->update();
}

// Gets the games the firmware carries, each {id, title}, the built-in game first.
emscripten::val firmwareGames() {
    emscripten::val out = emscripten::val::array();
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        emscripten::val g = emscripten::val::object();
        g.set("id", GAMES[i]->id());
        g.set("title", GAMES[i]->title());
        out.call<void>("push", g);
    }
    return out;
}

EMSCRIPTEN_BINDINGS(host) {
    emscripten::function("firmwareGames", &firmwareGames);
}
