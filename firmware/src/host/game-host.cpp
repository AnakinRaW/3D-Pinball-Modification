#include "host/game-host.h"
#include "components/bumpers.h"
#include "components/file-system.h"
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/clock.h"
#include "drivers/display.h"
#include "game/game-drain.h"
#include "game/game-scoop.h"
#include "host/drain-access.h"
#include "host/file-system-access.h"
#include "host/film-coils.h"
#include "host/host-lights.h"
#include "host/screen-access.h"
#include "host/sounds-access.h"
#include "host/video-player-access.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <stdio.h>

/// A ball rests this long in the scoop before a waiting game's host kicks it out.
constexpr uint32_t SCOOP_REST_MS = 1000;   // a decision: as GameInterpreter::SCOOP_EJECT_MS

bool GameHost::add(Component& component) {
    if (componentCount == MAX_COMPONENTS) {
        logWarning("host", "all %u places for components taken", unsigned(MAX_COMPONENTS));
        return false;
    }
    components[componentCount] = &component;
    componentCount = componentCount + 1;
    return true;
}

void GameHost::begin(Game* const* list, size_t count, bool bootFilm, bool startFirst) {
    games = list;
    gameCount = count;
    // A game with a mistake shows it on its card and never starts.
    for (size_t i = 0; i < count; ++i) {
        list[i]->check(machine);
    }
    begun = true;
    filmPlaying = bootFilm && playBootFilm();
    firstDue = startFirst;
}

bool GameHost::playBootFilm() {
    // The film and its sound lie at the card's root.
    FileSystemAccess::useRoot(machine.files);
    lv_obj_t* slide = machine.screen.slide(BOOT_LAYER);
    if (slide == nullptr) {
        logWarning("host", "the screen has no slide for the boot film");
        return false;
    }
    lv_obj_t* viewport = lv_obj_create(slide);
    lv_obj_remove_style_all(viewport);
    lv_obj_set_size(viewport, Display::WIDTH, Display::HEIGHT);
    if (!machine.videoPlayer.play(viewport, BOOT_FILM, false, true)) {
        logWarning("host", "the video player refuses the boot film");
        machine.screen.remove(BOOT_LAYER);
        return false;
    }
    film = viewport;
    filmLit = false;
    if (links.coils != nullptr) {
        links.coils->start();
    }
    return true;
}

bool GameHost::takeFault(const DriverEvent& e) {
    if (!logFault(e)) {
        return false;
    }
    const Device device = faultDevice(e.source);
    const uint8_t part = faultPart(e.source);
    if (e.type == DriverEventType::DEVICE_FAILED) {
        failed.set(device, part, payload<DriverEventType::DEVICE_FAILED>(e));
        return true;
    }
    failed.clear(device, part);
    // The touch controller shares the display module's power. Once it answers again, the display
    // has lost its setup.
    if (device == Device::TOUCH) {
        logInfo("host", "the display module answers again, so the display restarts");
        ScreenAccess::restart(machine.screen);
    }
    return true;
}

bool GameHost::fromService(const DriverEvent& in, PinballEvent& out) {
    switch (in.type) {
    case DriverEventType::TOGGLE_SWITCHED:
        out = {in.time, EventType::TOGGLE_SWITCHED, in.source, in.payload};
        return true;
    default:
        return false;
    }
}

void GameHost::dispatch(const DriverEvent& e) {
    if (links.recorder != nullptr && current != Phase::STOPPED) {
        links.recorder->dispatched(e);
    }
    if (watcher != nullptr) {
        watcher->watch(e);
    }
    if (takeFault(e)) {
        return;
    }
    PinballEvents made;
    bool taken = false;
    for (size_t i = 0; i < componentCount && !taken; ++i) {
        taken = components[i]->translate(e, made);
    }
    PinballEvent copy{};
    if (!taken) {
        if (!fromService(e, copy)) {
            return;
        }
        made = {&copy, 1};
    }
    handOn(made);
}

void GameHost::followRelease(const PinballEvent& e) {
    if (e.type == EventType::RELEASE_FAILED) {
        ballStays = true;
    } else if (e.type == EventType::BALL_RELEASED) {
        ballStays = false;
    }
}

void GameHost::handOn(const PinballEvents& made) {
    for (uint8_t i = 0; i < made.count; ++i) {
        const PinballEvent& e = made.events[i];
        followRelease(e);
        if (filmPlaying && e.type == EventType::MOVIE_ENDED && e.source == BOOT_LAYER.key) {
            logInfo("host", "the boot film has ended");
            machine.screen.remove(BOOT_LAYER);
            if (links.lights != nullptr) {
                links.lights->stop();
            }
            if (links.coils != nullptr) {
                links.coils->stop();
            }
            filmPlaying = false;
            continue;
        }
        if (current != Phase::STOPPED) {
            running->event(e);
        }
    }
}

void GameHost::update(uint32_t now) {
    for (size_t i = 0; i < componentCount; ++i) {
        PinballEvents made;
        if (components[i]->update(now, made)) {
            handOn(made);
        }
    }
    // The boot film's show and coils run on the film's time on the screen, so they start with its
    // first frame and hold while the card brings a frame late.
    uint32_t filmMs = 0;
    const bool filmShown = filmPlaying && machine.videoPlayer.played(film, now, filmMs);
    if (filmShown && !filmLit && links.lights != nullptr) {
        links.lights->boot(BOOT_LAYER, 0);
    }
    filmLit = filmLit || filmShown;
    if (links.lights != nullptr && (filmShown || !filmPlaying)) {
        links.lights->update(filmShown ? filmMs : millis());
    }
    if (filmShown && links.coils != nullptr) {
        links.coils->update(filmMs / FilmCoils::FRAME_MS);
    }
    if (!begun || filmPlaying) {
        return;
    }
    if (watcher != nullptr) {
        if (!lightsHeld && links.lights != nullptr) {
            links.lights->idle(millis());
        }
        return;
    }
    if (firstDue) {
        firstDue = false;
        // The game's first update() comes in the next pass, with a fresh time.
        launch(*games[0]);
        return;
    }
    if (starting) {
        // The game's first update() comes in the next pass, with a fresh time.
        startLaunched();
        return;
    }
    if (current == Phase::STOPPED) {
        if (running == nullptr && links.lights != nullptr) {
            links.lights->idle(millis());
        }
        return;
    }
    running->update(now);
    recordScores(now);
    // The balls may come in while the intro runs, and the page asks only once it is over.
    const uint8_t missing = current == Phase::INTRO ? missingBalls() : 0;
    ballsDue = missing > 0 && running->done() ? missing : 0;
    if (missing > 0 || !running->done()) {
        return;
    }
    switch (current) {
    case Phase::INTRO:
        enter(Phase::PLAY, now);
        running->play();
        break;
    case Phase::PLAY:
        enter(Phase::POST_GAME, now);
        running->end();
        break;
    case Phase::POST_GAME:
        if (!postGameHeld) {
            launch(*running);
        }
        break;
    default:
        break;
    }
}

uint8_t GameHost::ballsStored() const {
    return machine.drain != nullptr ? machine.drain->stored() : 0;
}

void GameHost::confirmBalls() {
    if (!waitsForBalls()) {
        DEBUG_LOG("GameHost::confirmBalls: no game waits for a ball\n");
        return;
    }
    logInfo("host", "the player confirms %u balls in the drain, which has counted %u",
            unsigned(ballsDue), unsigned(ballsStored()));
    // The game takes its balls from the drain's count, so the drain has to count them as well.
    DrainAccess::confirm(*machine.drain, ballsDue);
}

uint8_t GameHost::missingBalls() {
    // Without its contacts the store shows no ball at rest, so waiting for one could never end.
    if (machine.drain == nullptr || failed.anyFailed(Device::CONTACTS)) {
        return 0;
    }
    const uint8_t needed = running->ballsNeeded();
    const uint8_t known = machine.drain->known();
    const uint8_t wanted = known > needed ? known : needed;
    if (machine.drain->stored() >= wanted) {
        return 0;
    }
    // No game fires the scoop yet, and a ball the last game left there has to come back.
    if (machine.scoop != nullptr && machine.scoop->heldMs() >= SCOOP_REST_MS &&
        millis() - kickedMs >= SCOOP_REST_MS && machine.scoop->fire()) {
        kickedMs = millis();
    }
    return wanted;
}

void GameHost::launch(Game& next) {
    if (!begun || filmPlaying) {
        DEBUG_LOG("GameHost::launch: %s waits for the boot film's end\n", next.id());
        return;
    }
    if (watcher != nullptr) {
        DEBUG_LOG("GameHost::launch: %s refused while the operator test runs\n", next.id());
        return;
    }
    if (next.mistake() != nullptr) {
        DEBUG_LOG("GameHost::launch: %s holds a mistake\n", next.id());
        return;
    }
    if (current != Phase::STOPPED) {
        running->stop();
        enter(Phase::STOPPED, nowUs());
    }
    clearMachine();
    running = &next;
    starting = true;
    startLaunched();
}

void GameHost::stop() {
    if (current != Phase::STOPPED) {
        running->stop();
        enter(Phase::STOPPED, nowUs());
    }
    starting = false;
    clearMachine();
    running = nullptr;
}

bool GameHost::enterTest(DriverWatcher& w) {
    if (!ready()) {
        DEBUG_LOG("GameHost::enterTest: refused before the boot film's end\n");
        return false;
    }
    stop();
    firstDue = false;
    watcher = &w;
    logInfo("host", "the operator test starts");
    return true;
}

void GameHost::leaveTest() {
    if (watcher == nullptr) {
        return;
    }
    watcher = nullptr;
    lightsHeld = false;
    clearMachine();
    logInfo("host", "the operator test ends");
}

void GameHost::holdLights(bool hold) {
    if (watcher == nullptr || hold == lightsHeld) {
        return;
    }
    lightsHeld = hold;
    if (hold && links.lights != nullptr) {
        links.lights->stop();
    }
}

void GameHost::brightness(float playfield, float ambient) {
    playfieldShare = playfield;
    ambientShare = ambient;
    machine.lamps.brightness(playfield, ambient);
}

void GameHost::lightTurn(bool forward) {
    if (links.lights != nullptr) {
        links.lights->turn(forward);
    }
}

void GameHost::lightFlicker() {
    if (links.lights != nullptr) {
        links.lights->flicker();
    }
}

void GameHost::clearMachine() {
    if (links.lights != nullptr) {
        links.lights->stop();
    }
    // The stopped game's video goes before its slides, which hold the video's viewport.
    machine.lamps.clear();
    // clear() sets both brightnesses to 1, and the player's levels stand for every game.
    machine.lamps.brightness(playfieldShare, ambientShare);
    VideoPlayerAccess::reset(machine.videoPlayer);
    ScreenAccess::reset(machine.screen);
    SoundsAccess::reset(machine.sounds);
    machine.seaLion.reset();
    if (machine.drain != nullptr) {
        DrainAccess::reset(*machine.drain);
    }
    // No game wants the ball that stayed in the store.
    ballStays = false;
    ballsDue = 0;
    if (machine.bumpers != nullptr) {
        machine.bumpers->reset();
    }
}

void GameHost::startLaunched() {
    // A picture of the stopped game still landing would cover what the new game draws in start().
    if (!starting || !ScreenAccess::settled(machine.screen)) {
        return;
    }
    starting = false;
    // The new game's directory is named once the stopped game's pictures have landed.
    FileSystemAccess::use(machine.files, running->id());
    logInfo("host", "%s starts", running->id());
    gameSeed = links.seed != nullptr ? links.seed() : 0;
    // The game draws from the seed its replay records, so the replay draws the same.
    if (links.seed != nullptr) {
        running->seed(gameSeed);
    }
    for (int64_t& s : recordedScores) {
        s = 0;
    }
    // The game's directory is guarded before the game reads its first file.
    if (links.guard != nullptr) {
        snprintf(directory, sizeof directory, "/games/%s",
                 running->id());   // file-system.md: paths
        links.guard(directory);
    }
    // The settings take the values the operator saved for the game, which its replay names.
    if (!running->readSettings(machine.files, nullptr)) {
        logWarning("host", "%s: the settings could not be read", running->id());
    }
    const uint32_t now = nowUs();
    if (links.recorder != nullptr) {
        links.recorder->started(*running, gameSeed, now);
    }
    enter(Phase::INTRO, now);
    running->start(machine);
}

void GameHost::recordScores(uint32_t now) {
    if (links.recorder == nullptr) {
        return;
    }
    uint8_t players = running->players();
    if (players > Game::MAX_PLAYERS) {
        players = Game::MAX_PLAYERS;
    }
    for (uint8_t p = 0; p < players; ++p) {
        const int64_t score = running->score(p);
        if (score != recordedScores[p]) {
            recordedScores[p] = score;
            links.recorder->scored(p, score, now);
        }
    }
}

void GameHost::enter(Phase next, uint32_t now) {
    const bool wasPlay = current == Phase::PLAY;
    const bool wasRunning = current != Phase::STOPPED;
    current = next;
    if (links.recorder != nullptr) {
        links.recorder->entered(next, now);
    }
    if (links.arm != nullptr && wasPlay != (next == Phase::PLAY)) {
        links.arm(next == Phase::PLAY);
    }
    // The start guards the game's directory before it reads the settings.
    if (links.guard != nullptr && wasRunning && next == Phase::STOPPED) {
        links.guard(nullptr);
    }
}
