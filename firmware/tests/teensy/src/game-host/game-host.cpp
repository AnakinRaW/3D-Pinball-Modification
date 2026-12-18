// The game-host program of docs/firmware/testing.md. Its tests run the game host and the host's
// screens on the Teensy with four test games: RED and GREEN show a full-screen picture of their
// color, SHOW plays music and a small film, and each counts up a number on the overlay while it
// runs. SAVE reads a file in start() and writes it in end().
//
//   saved-data   a test game writes a file in end(), and after a restart it reads what it wrote
//                in start()
//   boot-film    the boot film plays once with its sound, and without its files the host is ready
//                at once (asks at the bench)
//   switch       a game switched to while the first one's picture loads shows its picture whole,
//                and nothing of the first stays (asks at the bench)
//   menu         the menu opens over a game that keeps counting, and the count shows its current
//                number once the menu has closed (asks at the bench)
//   menu-switch  End game in the menu and Play on the other game's card start the other game
//   setting      a level set twice at once stands in the config as set last
//   built-in-game  the built-in game runs on the game interpreter, scores each tap and ends its
//                  ball on a held finger
//   card-game    a game read from the card's files checks without a mistake, scores a tap at
//                once and again after its delay, and ends its ball
//   card-slide   a game on the card shows the slide its mode names from its folder slides/, with
//                the score a tap brings
//   card-lights  a game on the card plays the light show its mode names from its folder lights/
//                on three lamps while the mode runs, each step at its time, and the lamps go dark
//                once the game stops
//   timing       a game of the card with several modes and rule objects loads within the closed
//                curtain's stand, and each event and each pass stays within its budget. The line
//                before PASS gives the times
//   card-pulled  a pulled card stops the music and the film while the game counts on, fails
//                every request at once and counts as failed until it is back. It then reads again,
//                and the storage task leaves a quarter of its stack untouched (asks at the bench)
//   fault-list   a rotary sensor unplugged during a game lights its tile in the menu's warning
//                lights red, and green once it is back, while the game runs on (asks at the bench)
//
// Wiring: the Adafruit 2090 on its 8-bit bus and its touch controller on Wire2, as
// pin-assignment.md gives them, and the card with the boot film at its root. fault-list needs the
// rotary sensor on Wire. card-lights first
// sends black to every LED a chain can hold, then lights LEDs 0 to 2 of chain A dimly in red, green
// and blue a second apart, then all three dark. No other LED lights. The tests write their
// pictures, their music and their film to /games/tests/ and their config to /tests/game-host/.
// saved-data needs the card alone.

#include <Arduino.h>
// FastLED takes Arduino's macros, which arduino_freertos.h behind <mutex> in config.h hides, so the
// lamps come first.
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"

#include "components/config-keys.h"
#include "components/config.h"
#include "components/file-system.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/display.h"
#include "drivers/magnetic-rotary.h"
#include "drivers/storage.h"
#include "drivers/touch.h"
#include "game/card-games.h"
#include "game/free-play.h"
#include "game/game-lights.h"
#include "game/game.h"
#include "game/machine.h"
#include "game/rules/loader/game-loader.h"
#include "host/views/view-files.h"
#include "host/file-system-access.h"
#include "host/game-host.h"
#include "host/host-screens.h"
#include "test-drivers.h"
#include "test-harness.h"
#include "test-media.h"
#include <math.h>
#include <stdio.h>

constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr uint32_t ASK_MS = 120000;         // a person answers within two minutes
constexpr uint32_t STEPS_MS = 120000;       // a person carries a step out within two minutes
constexpr uint32_t LOAD_MS = 3000;          // far longer than a full-screen picture takes
constexpr uint32_t FILM_MS = 60000;         // far longer than the boot film runs
constexpr uint32_t SAVE_MS = 3000;          // far longer than a save of the config takes
constexpr uint32_t WATCH_MS = 3000;         // how long the person watches the game after a step
constexpr uint32_t NO_FILM_MS = 500;        // a few reads of the card, which find the film missing
constexpr uint32_t STACK_MARGIN_PART = 4;   // a quarter of the storage task's stack stays untouched
constexpr uint32_t COUNT_MS = 100;          // how often a test game counts up
constexpr uint32_t EVENTS = 16;
constexpr Layer GAME_LAYER = {1, 10};
constexpr Layer SHOW_LAYER = {2, 10};   // SHOW's music and film
constexpr char CONFIG_PATH[] =
    "/tests/game-host/config.yml";   // the test's config, not the machine's
// The boot film's files at the card's root, media.md: the boot film, and where the test sets each
// aside while it starts without them
const char* const FILM_FILES[] = {"/video/intro.rgb", "/audio/intro.wav"};
const char* const FILM_ASIDE[] = {"/video/intro-aside.rgb", "/audio/intro-aside.wav"};
constexpr int32_t FIRST_LEVEL = 40;    // setting: the music's level set first, in percent
constexpr int32_t SECOND_LEVEL = 60;   // and the one set at once after it
constexpr double PERCENT = 100;
constexpr float FULL_LEVEL = 1.0f;   // card-pulled: the music's level, at its top
constexpr uint16_t RED = 0xF800;     // RGB565
constexpr uint16_t GREEN = 0x07E0;   // RGB565
constexpr size_t NUMBER_CHARS = 12;
constexpr uint32_t START_MS = 100;   // a game's start, past its first pass
constexpr uint32_t DELAY_MS = 300;   // card-game: past the 100 ms of its delayed line
constexpr int64_t CARD_TAP = 10;     // card-game: a tap's points at once
constexpr int64_t CARD_LATER = 5;    // and after its delay
constexpr size_t MISTAKE_CHARS = 160;
// card-game: the game, in the test game's directory
constexpr char CARD_GAME_FILE[] = "/games/tests/game.yml";
constexpr char CARD_MODE_FILE[] = "/games/tests/modes/base.yml";
constexpr char CARD_GAME[] = "format: 1\n"
                             "title: Card Test\n"
                             "players: 1\n"
                             "balls: 1\n"
                             "variables:\n"
                             "  score: 0\n";
constexpr char CARD_MODE[] = "priority: 0\n"
                             "on:\n"
                             "  screen_tapped:\n"
                             "    - score += 10\n"
                             "    - after 100ms: [score += 5]\n"
                             "  screen_held: ball.end\n";
constexpr char CARD_TITLE[] = "Card Test";
// card-slide: a second game on the card, whose mode shows a slide of its folder slides/
constexpr char SLIDE_GAME_ID[] = "slide-test";
constexpr char SLIDE_GAME_FILE[] = "/games/slide-test/game.yml";
constexpr char SLIDE_MODE_FILE[] = "/games/slide-test/modes/base.yml";
constexpr char SLIDE_FILE[] = "/games/slide-test/slides/board.yml";
constexpr char SLIDE_GAME[] = "format: 1\n"
                              "title: Slide Test\n"
                              "variables:\n"
                              "  score: 0\n";
constexpr char SLIDE_MODE[] = "priority: 0\n"
                              "slide: board.yml\n"
                              "on:\n"
                              "  screen_tapped: score += 10\n"
                              "  screen_held: ball.end\n";
constexpr char SLIDE_TEXT[] = "widgets:\n"
                              "  - {type: label, name: title, text: CARD SLIDE, y: -30}\n"
                              "  - {type: label, name: score, text: \"Score {score}\", y: 30}\n";
constexpr char SLIDE_TITLE[] = "CARD SLIDE";
constexpr char SLIDE_SCORE[] = "Score 10";   // after one tap of 10 points
constexpr size_t WALK_OBJECTS = 256;         // far more objects than the screen holds
// card-lights: a third game on the card, whose mode plays a light show of its folder lights/ on
// three lamps, LEDs 0 to 2 of chain A, which light one after another
constexpr char LIGHTS_GAME_ID[] = "lights-test";
constexpr char LIGHTS_GAME_FILE[] = "/games/lights-test/game.yml";
constexpr char LIGHTS_MODE_FILE[] = "/games/lights-test/modes/base.yml";
constexpr char LIGHTS_FILE[] = "/games/lights-test/lights/glow.lights";
constexpr char LIGHTS_GAME[] = "format: 1\n"
                               "title: Lights Test\n";
constexpr char LIGHTS_MODE[] = "priority: 0\n"
                               "lights: glow.lights\n";
constexpr char LIGHTS_TEXT[] = "name: glow\n"
                               "length: 4000\n"
                               "steps:\n"
                               "  - {at: 0, lamps: g0, effect: set, a: \"#400000\"}\n"
                               "  - {at: 1000, lamps: g1, effect: set, a: \"#004000\"}\n"
                               "  - {at: 2000, lamps: g2, effect: set, a: \"#000040\"}\n";
constexpr uint8_t CHAIN_A = 0;       // the bench's LEDs
constexpr uint16_t GLOW_LEDS = 3;    // the LEDs the test lights
constexpr float GLOW_SHARE = 0.5f;   // half the brightness the profile allows
constexpr uint32_t BLANK_MS = 10;    // longer than black for MAX_CHAIN_LEDS LEDs takes to go out
constexpr uint32_t LIT_MS = 2800;    // a second past the last step, to see it at the bench
const uint16_t G0_LED[] = {0};
const uint16_t G1_LED[] = {1};
const uint16_t G2_LED[] = {2};
const Lamps::LampSettings GLOW_LAMPS[] = {
    {"g0", Lamps::Group::PLAYFIELD_LOWER, G0_LED, 1},
    {"g1", Lamps::Group::PLAYFIELD_LOWER, G1_LED, 1},
    {"g2", Lamps::Group::PLAYFIELD_LOWER, G2_LED, 1},
};

// timing: a fourth game on the card, with two modes and rule objects of several kinds, a slide that
// follows three variables and a line that runs later. It names no lamp, so no LED lights.
constexpr char TIMING_GAME_ID[] = "timing-test";
constexpr char TIMING_GAME_FILE[] = "/games/timing-test/game.yml";
constexpr char TIMING_BASE_FILE[] = "/games/timing-test/modes/base.yml";
constexpr char TIMING_JACKPOT_FILE[] = "/games/timing-test/modes/jackpot.yml";
constexpr char TIMING_SLIDE_FILE[] = "/games/timing-test/slides/board.yml";
constexpr char TIMING_GAME[] = "format: 1\n"
                               "title: Timing Test\n"
                               "players: 2\n"
                               "balls: 3\n"
                               "variables:\n"
                               "  score: 0\n"
                               "  bonus: {value: 0, scope: ball}\n"
                               "  multiplier: 1\n"
                               "  jackpot: {value: 0, scope: ball}\n";
constexpr char TIMING_BASE[] = "priority: 0\n"
                               "runs: play\n"
                               "slide: board.yml\n"
                               "timers:\n"
                               "  clock: {time: 20s, tick: 100}\n"
                               "counters:\n"
                               "  taps: {events: screen_tapped, target: 3, repeat: true}\n"
                               "accruals:\n"
                               "  both: {events: [screen_tapped, toggle_switched]}\n"
                               "sequences:\n"
                               "  combo: {events: [toggle_switched, screen_tapped], within: 2s}\n"
                               "on:\n"
                               "  play.started: timer.start clock\n"
                               "  screen_tapped: score += 10 * multiplier\n"
                               "  counter.taps.done:\n"
                               "    - multiplier += 1\n"
                               "    - after 200ms: [bonus += 1]\n"
                               "  accrual.both.done: bonus += 5\n"
                               "  sequence.combo.done: score += 100\n"
                               "  timer.clock.done: timer.start clock\n"
                               "  screen_held: ball.end\n";
constexpr char TIMING_JACKPOT[] = "priority: 30\n"
                                  "start_on: [toggle_switched]\n"
                                  "stop_on: screen_held\n"
                                  "timeout: 20s\n"
                                  "hurry:\n"
                                  "  jackpot: {from: 50000, to: 10000, over: 20s}\n"
                                  "on:\n"
                                  "  screen_tapped: score += jackpot\n";
constexpr char TIMING_SLIDE[] = "widgets:\n"
                                "  - {type: label, name: score, text: \"Score {score}\", y: -40}\n"
                                "  - {type: label, name: bonus, text: \"Bonus {bonus}\", y: 0}\n"
                                "  - {type: label, name: times, text: \"{multiplier} x\", y: 40}\n";
// a decision: a tenth of the lamps' frame of 10 ms, which the game shares with the screen and
// the lamps
constexpr uint32_t EVENT_BUDGET_US = 1000;
constexpr uint32_t PASS_BUDGET_US = 1000;
constexpr uint32_t TIMING_QUICK_MS = 3000;
constexpr uint32_t TIMING_SOAK_MS = 60000;
constexpr uint32_t EVENT_EVERY_MS = 20;   // a tap or a switch every 20 ms, far more than a player
constexpr uint32_t TOGGLE_EVERY = 5;      // every fifth event moves the toggle switch
constexpr uint32_t US_PER_MS = 1000;
constexpr size_t TIMES_CHARS = 160;
// saved-data: the file the test game saves in its directory, and its text
constexpr char SAVED_FILE[] = "saved.txt";
constexpr char SAVED_PATH[] = "/games/tests/saved.txt";
constexpr char SAVED_TEXT[] = "written in end()";
constexpr size_t SAVED_CHARS = 32;   // more than SAVED_TEXT holds

using test::backlight;
using test::display;
using test::files;
using test::lighting;
using test::rotary;
using test::screen;
using test::seaLion;
using test::sounds;
using test::touch;
using test::videoPlayer;

namespace {

/// A test game that shows a full-screen picture of its color and counts up on the overlay.
class ColorGame : public Game {
public:
    ColorGame(const char* title, const char* picture) : name(title), file(picture) {}

    const char* id() const override { return media::GAME; }
    const char* title() const override { return name; }
    uint8_t players() const override { return 1; }
    int64_t score(uint8_t) const override { return int64_t(count); }
    void start(Machine& m) override {
        count = 0;
        countedMs = millis();
        lv_obj_t* slide = m.screen.slide(GAME_LAYER);
        if (slide != nullptr) {
            picture.load(m.files.open(file));
            picture.show(slide);
        }
        number = lv_label_create(m.screen.overlay());
        lv_obj_set_style_text_color(number, lv_color_white(), 0);
        lv_obj_center(number);
        lv_label_set_text(number, "0");
    }
    void play() override {}
    void end() override {}
    void stop() override { number = nullptr; }
    void event(const PinballEvent&) override {}
    void update(uint32_t) override {
        if (number == nullptr || millis() - countedMs < COUNT_MS) {
            return;
        }
        countedMs += COUNT_MS;
        count = count + 1;
        char text[NUMBER_CHARS];
        snprintf(text, sizeof text, "%lu", static_cast<unsigned long>(count));
        lv_label_set_text(number, text);
    }
    bool done() const override { return false; }

private:
    const char* name;
    const char* file;
    Picture picture{test::screen};
    lv_obj_t* number = nullptr;
    uint32_t count = 0;
    uint32_t countedMs = 0;
};

/// A test game that plays music and a small film from the test game's directory, and counts up.
class ShowGame : public Game {
public:
    const char* id() const override { return media::GAME; }
    const char* title() const override { return "SHOW"; }
    uint8_t players() const override { return 1; }
    int64_t score(uint8_t) const override { return int64_t(count); }
    void start(Machine& m) override {
        count = 0;
        countedMs = millis();
        lv_obj_t* slide = m.screen.slide(SHOW_LAYER);
        if (slide != nullptr) {
            lv_obj_t* viewport = lv_obj_create(slide);
            lv_obj_remove_style_all(viewport);
            lv_obj_set_size(viewport, media::VIEWPORT_W, media::VIEWPORT_H);
            lv_obj_align(viewport, LV_ALIGN_TOP_MID, 0, 0);
            m.videoPlayer.play(viewport, "viewport", true, false);
        }
        m.sounds.music(SHOW_LAYER, "music.wav", true);
        number = lv_label_create(m.screen.overlay());
        lv_obj_set_style_text_color(number, lv_color_white(), 0);
        lv_obj_align(number, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_label_set_text(number, "0");
    }
    void play() override {}
    void end() override {}
    void stop() override { number = nullptr; }
    void event(const PinballEvent&) override {}
    void update(uint32_t) override {
        if (number == nullptr || millis() - countedMs < COUNT_MS) {
            return;
        }
        countedMs += COUNT_MS;
        count = count + 1;
        char text[NUMBER_CHARS];
        snprintf(text, sizeof text, "%lu", static_cast<unsigned long>(count));
        lv_label_set_text(number, text);
    }
    bool done() const override { return false; }

private:
    lv_obj_t* number = nullptr;
    uint32_t count = 0;
    uint32_t countedMs = 0;
};

/// A test game that reads its file in start() and writes SAVED_TEXT into it in end(). Its play
/// ends at once.
class SaveGame : public Game {
public:
    const char* id() const override { return media::GAME; }
    const char* title() const override { return "SAVE"; }
    uint8_t players() const override { return 1; }
    int64_t score(uint8_t) const override { return 0; }
    void start(Machine& m) override {
        machine = &m;
        phase = Phase::INTRO;
        memset(readText, 0, sizeof readText);
        m.files.open(SAVED_FILE).read(0, readText, sizeof readText - 1, readRequest);
    }
    void play() override { phase = Phase::PLAY; }
    void end() override {
        phase = Phase::POST_GAME;
        machine->files.open(SAVED_FILE).rewrite(SAVED_TEXT, strlen(SAVED_TEXT), writeRequest);
        wrote = true;
    }
    void stop() override { phase = Phase::STOPPED; }
    void event(const PinballEvent&) override {}
    void update(uint32_t) override {}
    bool done() const override {
        switch (phase) {
        case Phase::INTRO:
            return readRequest.ended();
        case Phase::PLAY:
            return true;
        case Phase::POST_GAME:
            return writeRequest.ended();
        default:
            return false;
        }
    }

    /// Gets whether the read of start() has ended.
    bool readEnded() const { return readRequest.ended(); }
    /// Gets the status of the read of start().
    FileStatus readStatus() const { return readRequest.status(); }
    /// Gets what the read of start() brought, ended by a zero.
    const char* text() const { return readText; }
    /// Gets whether the write of end() has ended.
    bool writeEnded() const { return wrote && writeRequest.ended(); }
    /// Gets the status of the write of end().
    FileStatus writeStatus() const { return writeRequest.status(); }

private:
    enum class Phase : uint8_t { STOPPED, INTRO, PLAY, POST_GAME };
    Machine* machine = nullptr;
    Phase phase = Phase::STOPPED;
    FileRequest readRequest;
    FileRequest writeRequest;
    bool wrote = false;
    char readText[SAVED_CHARS];
};

// The program's objects lie in the PSRAM, since the firmware's code fills RAM1. Each has a
// constructor that runs at the start.
EXTMEM ColorGame red("RED", "host-red.img");
EXTMEM ColorGame green("GREEN", "host-green.img");
// SHOW has no constructor that runs at the start, so it stays in RAM1, where it arrives whole.
ShowGame show;
Game* const games[] = {&red, &green, &show};
EXTMEM Lamps lamps(lighting);
// The light shows of the card's games. Its constructor runs at the start.
EXTMEM GameLights gameLights(lamps);
Machine machine{screen, sounds, lamps, videoPlayer, files, seaLion, viewFiles(), &gameLights};
EXTMEM GameHost host(machine, {});
// A host of its own, which begins with the boot film as the firmware's does
EXTMEM GameHost filmHost(machine, {});
// saved-data: the game that saves, and the host that runs it alone. SAVE stays in RAM1, where it
// arrives whole.
SaveGame saver;
Game* const saveGames[] = {&saver};
EXTMEM GameHost saveHost(machine, {});
EXTMEM Config hostConfig(files, CONFIG_PATH);
// The test's config read anew, as the next start reads it
EXTMEM Config configAgain(files, CONFIG_PATH);
EXTMEM HostScreens screens(host, screen, files, storage, hostConfig, sounds, touch, backlight);
bool screensBegun = false;
// The loader's rooms and the games of the card, which share one interpreter
EXTMEM YamlTree::Entry loaderEntries[GameLoader::TREE_ENTRIES];
EXTMEM char loaderTree[GameLoader::TREE_TEXT_BYTES];
EXTMEM char loaderFile[GameLoader::FILE_BYTES];
EXTMEM char loaderText[GameLoader::TEXT_BYTES];
EXTMEM GameLoader loader(files, {loaderEntries, loaderTree, loaderFile, loaderText}, nullptr,
                         &viewFiles(), &gameLights);
EXTMEM CardGames::Engine cardEngine;
EXTMEM CardGames cardGames(machine, loader, cardEngine);

}   // namespace

/// Gets byte @p i of a full-screen picture of one color, high byte first.
static uint8_t pictureByte(uint32_t i, uint16_t color) {
    if (i < media::HEADER_BYTES) {
        return media::headerByte(i, media::RGB565_SWAPPED, media::W, media::H);
    }
    return (i - media::HEADER_BYTES) % 2 == 0 ? uint8_t(color >> 8) : uint8_t(color & 0xFF);
}

/// Writes a full-screen picture of one color into the test game's directory.
static bool writeColor(const char* name, uint16_t color) {
    const uint32_t size = uint32_t(media::HEADER_BYTES) + media::FULL_BYTES;
    if (media::present(name, size, [&](uint32_t i) { return pictureByte(i, color); })) {
        return true;
    }
    return media::write(name, size, [&](uint32_t i) { return pictureByte(i, color); });
}

// Begins the card, the display, the touch, the screen and the host once, and writes the pictures.
// Skips the test without a card, and without the display module where @p module asks for it.
static bool ready(bool module = true) {
    static bool begun = false;
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return false;
    }
    if (!begun) {
        if (!display.begin()) {
            test::fail("the display's begin() false", "true");
            return false;
        }
        // The boot film and SHOW's music sound through the audio driver.
        if (!test::audio.begin()) {
            test::fail("the audio driver's begin() false", "true");
            return false;
        }
        sounds.begin();
        screen.begin();
        videoPlayer.begin();
        if (!touch.begin()) {
            test::fail("the touch driver's begin() false", "true");
            return false;
        }
        if (!host.add(screen) || !host.add(sounds) || !host.add(videoPlayer)) {
            test::fail("the host refused a component", "it takes all three");
            return false;
        }
        host.begin(games, sizeof games / sizeof games[0], false, false);
        begun = true;
    }
    if (module && !touch.present()) {
        test::skip("no display module answers: its touch controller is silent");
        return false;
    }
    if (!writeColor("host-red.img", RED) || !writeColor("host-green.img", GREEN)) {
        test::fail("writing the pictures failed", "they reach the card");
        return false;
    }
    return true;
}

// Runs the main loop for @p ms: the driver events to the host, the host, the host's screens once
// they have begun, and the screen.
static void pump(uint32_t ms) {
    const uint32_t t0 = millis();
    do {
        DriverEvent e[EVENTS];
        const uint32_t n = events.read(e, EVENTS);
        for (uint32_t i = 0; i < n; ++i) {
            host.dispatch(e[i]);
        }
        host.update(nowUs());
        if (screensBegun) {
            screens.update();
        }
        screen.render();
    } while (millis() - t0 < ms);
}

// Runs the main loop until @p done() is true or @p ms has passed.
template <typename Done> static bool pumpUntil(Done done, uint32_t ms) {
    const uint32_t t0 = millis();
    while (!done() && millis() - t0 < ms) {
        pump(0);
    }
    return done();
}

// Starts the host's screens and RED through the game choice, as Play on its card does.
static bool playRed() {
    if (!screensBegun) {
        screens.begin();
        screensBegun = true;
    }
    if (screens.stage() != HostScreens::Stage::PLAYING) {
        // A device the bench lacks fails at the start, so the start report may come first.
        pumpUntil(
            [] {
                return screens.stage() == HostScreens::Stage::CHOICE ||
                       screens.stage() == HostScreens::Stage::REPORT;
            },
            LOAD_MS);
        if (screens.stage() == HostScreens::Stage::REPORT) {
            screens.answer(true);
        }
        if (!pumpUntil([] { return screens.stage() == HostScreens::Stage::CHOICE; }, LOAD_MS)) {
            test::fail("no game choice", "the game choice after the card's listing");
            return false;
        }
        screens.play(0);
    }
    if (!pumpUntil([] { return screens.stage() == HostScreens::Stage::PLAYING; }, LOAD_MS)) {
        test::fail("RED does not run", "it runs after the curtain and the launch card");
        return false;
    }
    return true;
}

// Gets the size of a file at the card's root, 0 for a missing file.
static uint32_t cardFileSize(const char* path) {
    FileRequest r;
    uint8_t probe = 0;
    FileSystemAccess::openFull(files, path).read(0, &probe, 1, r);
    return r.wait() ? r.fileSize() : 0;
}

// Moves a file of the card's root to another path and waits for it.
static bool moveCardFile(const char* from, const char* to) {
    FileRequest r;
    FileSystemAccess::openFull(files, from).moveTo(to, r);
    return r.wait();
}

// Runs the main loop for the film's host alone until it is ready or @p ms has passed.
static bool pumpFilm(uint32_t ms) {
    const uint32_t t0 = millis();
    while (!filmHost.ready() && millis() - t0 < ms) {
        DriverEvent e[EVENTS];
        const uint32_t n = events.read(e, EVENTS);
        for (uint32_t i = 0; i < n; ++i) {
            filmHost.dispatch(e[i]);
        }
        filmHost.update(nowUs());
        screen.render();
    }
    return filmHost.ready();
}

// Runs the main loop for the saving game's host alone until @p done() is true or @p ms has passed.
template <typename Done> static bool pumpSave(Done done, uint32_t ms) {
    const uint32_t t0 = millis();
    while (!done() && millis() - t0 < ms) {
        DriverEvent e[EVENTS];
        const uint32_t n = events.read(e, EVENTS);
        for (uint32_t i = 0; i < n; ++i) {
            saveHost.dispatch(e[i]);
        }
        saveHost.update(nowUs());
        screen.render();
    }
    return done();
}

// Begins the saving game's host, which starts SAVE at once and holds it in Post-game.
static void beginSaveHost() {
    host.stop();
    saveHost.holdPostGame(true);
    saveHost.begin(saveGames, sizeof saveGames / sizeof saveGames[0], false, true);
}

// Removes SAVE's file and waits for it. A missing file fails the removal and leaves the card as
// it is.
static void removeSaved() {
    FileRequest r;
    FileSystemAccess::openFull(files, SAVED_PATH).remove(r);
    r.wait();
}

static void testSavedData() {
    if (!ready(false)) {
        return;
    }
    // The file goes first, so the file start() reads after the restart comes from end().
    removeSaved();
    beginSaveHost();
    const bool wrote = pumpSave([] { return saver.writeEnded(); }, LOAD_MS);
    saveHost.stop();
    if (!wrote) {
        test::fail("SAVE never ended its write", "end() writes the file");
        return;
    }
    if (saver.text()[0] != '\0') {
        test::fail(saver.text(), "no file before end() wrote it");
        return;
    }
    if (saver.writeStatus() != FileStatus::SUCCEEDED) {
        test::fail("the write of end() failed", "SUCCEEDED");
        return;
    }
    test::restart();
}

static void resumeSavedData() {
    if (!ready(false)) {
        return;
    }
    beginSaveHost();
    const bool read = pumpSave([] { return saver.readEnded(); }, LOAD_MS);
    saveHost.stop();
    // The card keeps no file of the test.
    removeSaved();
    if (!read || saver.readStatus() != FileStatus::SUCCEEDED) {
        test::fail("the read of start() failed", "SUCCEEDED");
        return;
    }
    if (strcmp(saver.text(), SAVED_TEXT) != 0) {
        test::fail(saver.text(), SAVED_TEXT);
        return;
    }
    test::pass();
}

static void testBootFilm() {
    if (!ready()) {
        return;
    }
    for (const char* path : FILM_FILES) {
        if (cardFileSize(path) == 0) {
            test::skip("the boot film is not on the card: python -m platformio run -t uploadcard");
            return;
        }
    }
    static bool added = false;
    if (!added) {
        added = filmHost.add(screen) && filmHost.add(sounds) && filmHost.add(videoPlayer);
    }
    // The film's slide stands in front of every game, and nothing of the host's screens covers it.
    host.stop();
    ScreenAccess::showHost(screen, false);
    test::step("watch and listen: the boot film plays once");
    filmHost.begin(games, sizeof games / sizeof games[0], true, false);
    const bool started = !filmHost.ready();
    const bool ended = pumpFilm(FILM_MS);
    const test::Answer a =
        started && ended
            ? test::ask("did the film play once over the whole screen, with its sound?", ASK_MS)
            : test::Answer::NO;
    // Without its files the film ends at once, so the host is ready at the start.
    bool aside = true;
    for (size_t i = 0; i < 2; ++i) {
        aside = moveCardFile(FILM_FILES[i], FILM_ASIDE[i]) && aside;
    }
    filmHost.begin(games, sizeof games / sizeof games[0], true, false);
    const bool readyAtOnce = pumpFilm(NO_FILM_MS);
    bool back = true;
    for (size_t i = 0; i < 2; ++i) {
        back = moveCardFile(FILM_ASIDE[i], FILM_FILES[i]) && back;
    }
    ScreenAccess::showHost(screen, true);
    if (!started || !ended) {
        test::fail(started ? "the film did not end" : "the film did not start",
                   "the film plays and ends");
    } else if (a != test::Answer::YES) {
        test::fail("the person saw or heard something else", "the film once, whole, with sound");
    } else if (!aside || !back) {
        test::fail("moving the film's files failed", "they move aside and back");
    } else if (!readyAtOnce) {
        test::fail("the host waits without the film's files", "ready after a few reads");
    } else {
        test::pass();
    }
}

static void testSwitch() {
    if (!ready()) {
        return;
    }
    host.launch(red);
    pump(0);
    // GREEN takes over while RED's picture still loads.
    host.launch(green);
    pump(LOAD_MS);
    const test::Answer a = test::ask(
        "does the screen show the green picture whole, with nothing of the red one?", ASK_MS);
    if (a != test::Answer::YES) {
        test::fail("the person saw something else", "green alone, whole");
        return;
    }
    test::pass();
}

static void testMenu() {
    if (!ready() || !playRed()) {
        return;
    }
    test::step("swipe from the right edge to pull the menu in, watch it for a few seconds, then "
               "close it with its X");
    const uint32_t t0 = millis();
    while (millis() - t0 < STEPS_MS / 8) {
        pump(0);
    }
    const test::Answer a = test::ask("did the menu open over the counting game, and does the "
                                     "count go on at its current number after the menu closed?",
                                     ASK_MS);
    if (a != test::Answer::YES) {
        test::fail("the person saw something else", "the menu over the game, the count current");
        return;
    }
    test::pass();
}

static void testMenuSwitch() {
    if (!ready() || !playRed()) {
        return;
    }
    test::step("swipe the menu in, press End game, confirm End game, then turn to GREEN in the "
               "game choice and press Play");
    if (!pumpUntil([] { return host.game() == &green && host.phase() != GameHost::Phase::STOPPED; },
                   STEPS_MS)) {
        test::fail("GREEN does not run", "GREEN starts from the game choice");
        return;
    }
    test::pass();
}

static void testSetting() {
    if (!ready()) {
        return;
    }
    if (!screensBegun) {
        screens.begin();
        screensBegun = true;
    }
    // The second level comes while the first one's save is still written.
    screens.setLevel(HostScreens::MUSIC, FIRST_LEVEL);
    pump(0);
    screens.setLevel(HostScreens::MUSIC, SECOND_LEVEL);
    pumpUntil([] { return hostConfig.saveStatus() != FileStatus::PENDING; }, SAVE_MS);
    pump(SAVE_MS / 3);
    if (!pumpUntil([] { return hostConfig.saveStatus() == FileStatus::SUCCEEDED; }, SAVE_MS)) {
        test::fail("the config's save did not succeed", "SUCCEEDED");
        return;
    }
    // A config read anew stands for the next start.
    configAgain.begin();
    const double level = configAgain.get(ConfigKey::AUDIO_MUSIC_VOLUME, 0.0, 0, 1);
    if (lround(level * PERCENT) != SECOND_LEVEL) {
        char seen[NUMBER_CHARS];
        snprintf(seen, sizeof seen, "%ld %%", lround(level * PERCENT));
        test::fail(seen, "the level set last");
        return;
    }
    test::pass();
}

static void testCardPulled() {
    if (!ready()) {
        return;
    }
    if (!media::writeBenchMedia()) {
        test::fail("writing the music and the film failed", "they reach the card");
        return;
    }
    static bool watched = false;
    if (!watched) {
        watched = deviceMonitor.watch(Device::SD_CARD, storage);
    }
    // The test's music is soft, so it plays at the music's full level and the person hears it stop.
    sounds.musicVolume(FULL_LEVEL);
    host.launch(show);
    if (!pumpUntil([] { return host.game() == &show && host.phase() != GameHost::Phase::STOPPED; },
                   LOAD_MS)) {
        test::fail("SHOW does not run", "SHOW starts");
        return;
    }
    pump(WATCH_MS);
    test::step("pull the memory card out of the Teensy, then watch the screen");
    if (!pumpUntil([] { return host.failedDevices().anyFailed(Device::SD_CARD); }, STEPS_MS)) {
        test::fail("the card does not count as failed", "failed once pulled");
        return;
    }
    // A request to the failed card ends at once.
    FileRequest r;
    uint8_t probe = 0;
    storage.open(FILM_FILES[0]).read(0, &probe, 1, r);
    const bool failsAtOnce = r.status() == FileStatus::FAILED;
    pump(WATCH_MS);
    const test::Answer a = test::ask(
        "did the music and the small film stop while the number at the bottom counts on?", ASK_MS);
    test::step("put the same card back in");
    const bool back =
        pumpUntil([] { return !host.failedDevices().anyFailed(Device::SD_CARD); }, STEPS_MS);
    host.stop();
    sounds.musicVolume(Sounds::MUSIC_VOLUME);
    FileRequest again;
    storage.open(FILM_FILES[0]).read(0, &probe, 1, again);
    const bool readsAgain = again.wait();
    // The card's errors went into the log, whose formatting is the deepest call of the task.
    const uint32_t left = storage.stackLeftBytes();
    if (a != test::Answer::YES) {
        test::fail("the person saw or heard something else", "music and film stopped, count on");
    } else if (!failsAtOnce) {
        test::fail("a request to the pulled card did not fail at once", "FAILED at once");
    } else if (!back || !readsAgain) {
        test::fail("the card stays failed", "working once it is back");
    } else if (left < Storage::STACK_BYTES / STACK_MARGIN_PART) {
        char seen[NUMBER_CHARS * 2];
        snprintf(seen, sizeof seen, "%lu stack bytes left", static_cast<unsigned long>(left));
        test::fail(seen, "a quarter of the storage task's stack");
    } else {
        test::pass();
    }
}

// Gets whether RED still runs. The menu over it leaves the game running.
static bool redRuns() {
    return host.game() == &red && host.phase() != GameHost::Phase::STOPPED;
}

// Gets whether the game shows with neither the menu nor a page over it.
static bool atGame() {
    return screens.stage() == HostScreens::Stage::PLAYING && !screens.menuOpen();
}

// Runs the main loop while a person opens the menu and closes it again, so a question after it
// finds no touch waiting. Notes in @p ran whether RED ran throughout.
//
// @return  False when the menu did not open, or the game did not show again, within STEPS_MS.
static bool watchMenu(const char* text, bool& ran) {
    test::step(text);
    const auto watch = [&ran](bool open) {
        return pumpUntil(
            [&ran, open] {
                ran = ran && redRuns();
                return atGame() != open;
            },
            STEPS_MS);
    };
    if (!watch(true)) {
        test::fail("the menu did not open", "the menu over the game");
        return false;
    }
    if (!watch(false)) {
        test::fail("the game did not show again", "the menu closed");
        return false;
    }
    return true;
}

static void testFaultList() {
    if (!ready() || !playRed()) {
        return;
    }
    if (!rotary.begin()) {
        test::skip("the rotary sensor does not answer");
        return;
    }
    static bool watched = false;
    if (!watched) {
        watched = deviceMonitor.watch(Device::ROTARY_SENSOR, rotary);
    }
    if (!watched) {
        test::fail("the monitor refused the rotary driver", "it watches it");
        return;
    }
    pump(WATCH_MS);
    if (host.failedDevices().anyFailed(Device::ROTARY_SENSOR)) {
        test::fail("the rotary sensor counts as failed while plugged in", "working");
        return;
    }
    test::step("pull the rotary sensor's cable");
    bool ran = true;
    if (!pumpUntil(
            [&ran] {
                ran = ran && redRuns();
                return host.failedDevices().anyFailed(Device::ROTARY_SENSOR);
            },
            STEPS_MS)) {
        test::fail("the rotary sensor does not count as failed", "failed once unplugged");
        return;
    }
    if (!watchMenu("swipe the menu in, look at the tile Sea lion sensor among the warning lights, "
                   "then close everything until the game shows again",
                   ran)) {
        return;
    }
    const test::Answer failedShown = test::ask("did the tile Sea lion sensor show red?", ASK_MS);
    test::step("plug the rotary sensor's cable back in");
    if (!pumpUntil(
            [&ran] {
                ran = ran && redRuns();
                return !host.failedDevices().anyFailed(Device::ROTARY_SENSOR);
            },
            STEPS_MS)) {
        test::fail("the rotary sensor stays failed", "working once it is back");
        return;
    }
    if (!watchMenu("swipe the menu in again, look at the tile Sea lion sensor, then close "
                   "everything until the game shows again",
                   ran)) {
        return;
    }
    const test::Answer workingShown = test::ask(
        "did the tile Sea lion sensor show green, and did the number count on throughout?", ASK_MS);
    if (failedShown != test::Answer::YES) {
        test::fail("the person saw no red tile", "the tile red while the sensor is unplugged");
    } else if (workingShown != test::Answer::YES) {
        test::fail("the person saw something else", "the tile green, the count on throughout");
    } else if (!ran) {
        test::fail("RED stopped", "the game runs throughout");
    } else {
        test::pass();
    }
}

// Runs a game without the host for @p ms: the game's pass, then the lamps and the screen, as the
// firmware's main loop runs them.
static void runGame(Game& g, uint32_t ms) {
    const uint32_t t0 = millis();
    do {
        g.update(nowUs());
        lamps.update(nowUs());
        screen.render();
    } while (millis() - t0 < ms);
}

// Hands a game a pinball event of the moment.
static void hand(Game& g, EventType type) {
    g.event({nowUs(), type, 0, 0});
}

// Fails the test with a game's first mistake, when it has one.
static bool checked(Game& g) {
    if (g.check(machine)) {
        return true;
    }
    const FileProblem* p = g.mistake();
    char seen[MISTAKE_CHARS];
    snprintf(seen, sizeof seen, "%s:%u:%u: %s", p != nullptr ? p->file : "?",
             p != nullptr ? unsigned(p->line) : 0U, p != nullptr ? unsigned(p->column) : 0U,
             p != nullptr ? p->text : "no mistake kept");
    test::fail(seen, "the game checks without a mistake");
    return false;
}

// Starts a game in its directory, as the host starts it, and lets it play.
static void startGame(Game& g) {
    if (host.game() != nullptr) {
        host.stop();
    }
    FileSystemAccess::use(files, g.id());
    g.start(machine);
    runGame(g, START_MS);
    g.play();
    runGame(g, START_MS);
}

// Replaces a file on the card with a text.
static bool writeText(const char* path, const char* text) {
    FileRequest r;
    storage.openWriter(path).rewrite(reinterpret_cast<const uint8_t*>(text), strlen(text), r);
    return r.wait();
}

static void testBuiltInGame() {
    if (!ready()) {
        return;
    }
    Game& g = *GAMES[0];
    if (!checked(g)) {
        return;
    }
    startGame(g);
    hand(g, EventType::SCREEN_TAPPED);
    runGame(g, START_MS);
    hand(g, EventType::SCREEN_TAPPED);
    runGame(g, START_MS);
    const int64_t score = g.score(0);
    hand(g, EventType::SCREEN_HELD);
    runGame(g, START_MS);
    const bool done = g.done();
    g.stop();
    if (score != 2 * FREE_PLAY_POINTS) {
        char seen[NUMBER_CHARS * 2];
        snprintf(seen, sizeof seen, "%ld points", long(score));
        test::fail(seen, "2000 points after two taps");
    } else if (!done) {
        test::fail("the game goes on", "a held finger ends the only ball");
    } else {
        test::pass();
    }
}

static void testCardGame() {
    if (!ready()) {
        return;
    }
    if (!writeText(CARD_GAME_FILE, CARD_GAME) || !writeText(CARD_MODE_FILE, CARD_MODE)) {
        test::fail("writing the game's files failed", "they reach the card");
        return;
    }
    // The card's listing names the game by its directory.
    const uint32_t t0 = millis();
    Game* g = cardGames.offer(media::GAME);
    const uint32_t readMs = millis() - t0;
    if (g == nullptr) {
        test::fail("no game", "the card's games take the game");
        return;
    }
    if (g->mistake() != nullptr) {
        checked(*g);
        return;
    }
    if (strcmp(g->title(), CARD_TITLE) != 0) {
        test::fail(g->title(), CARD_TITLE);
        return;
    }
    if (readMs > LOAD_MS) {
        char seen[NUMBER_CHARS * 2];
        snprintf(seen, sizeof seen, "%lu ms", static_cast<unsigned long>(readMs));
        test::fail(seen, "the game read and checked within 3 s");
        return;
    }
    startGame(*g);
    hand(*g, EventType::SCREEN_TAPPED);
    runGame(*g, 1);
    const int64_t atOnce = g->score(0);
    runGame(*g, DELAY_MS);
    const int64_t later = g->score(0);
    hand(*g, EventType::SCREEN_HELD);
    runGame(*g, START_MS);
    const bool done = g->done();
    g->stop();
    if (atOnce != CARD_TAP || later != CARD_TAP + CARD_LATER) {
        char seen[NUMBER_CHARS * 3];
        snprintf(seen, sizeof seen, "%ld, then %ld points", long(atOnce), long(later));
        test::fail(seen, "10 points at once, 15 after the delay");
    } else if (!done) {
        test::fail("the game goes on", "ball.end ends the only ball");
    } else {
        test::pass();
    }
}

// Gets whether a label on the screen or on its top layer shows @p text, walking the objects with
// a list instead of a call for each child.
static bool labelShows(const char* text) {
    static lv_obj_t* todo[WALK_OBJECTS];
    size_t count = 0;
    todo[count++] = lv_screen_active();
    todo[count++] = lv_layer_top();
    while (count > 0) {
        lv_obj_t* o = todo[--count];
        if (lv_obj_check_type(o, &lv_label_class) && strcmp(lv_label_get_text(o), text) == 0) {
            return true;
        }
        const uint32_t children = lv_obj_get_child_count(o);
        for (uint32_t i = 0; i < children && count < WALK_OBJECTS; ++i) {
            todo[count++] = lv_obj_get_child(o, int32_t(i));
        }
    }
    return false;
}

static void testCardSlide() {
    if (!ready()) {
        return;
    }
    if (!writeText(SLIDE_GAME_FILE, SLIDE_GAME) || !writeText(SLIDE_MODE_FILE, SLIDE_MODE) ||
        !writeText(SLIDE_FILE, SLIDE_TEXT)) {
        test::fail("writing the game's files failed", "they reach the card");
        return;
    }
    Game* g = cardGames.offer(SLIDE_GAME_ID);
    if (g == nullptr) {
        test::fail("no game", "the card's games take the game");
        return;
    }
    if (g->mistake() != nullptr) {
        checked(*g);
        return;
    }
    startGame(*g);
    const bool titled = labelShows(SLIDE_TITLE);
    hand(*g, EventType::SCREEN_TAPPED);
    runGame(*g, START_MS);
    const bool scored = labelShows(SLIDE_SCORE);
    hand(*g, EventType::SCREEN_HELD);
    runGame(*g, START_MS);
    g->stop();
    if (!titled) {
        test::fail("no label shows CARD SLIDE", "the mode's slide from the card on the screen");
    } else if (!scored) {
        test::fail("no label shows Score 10", "the slide's label follows the score");
    } else {
        test::pass();
    }
}

// Sends black to every LED a chain can hold, then places the lamps g0 to g2 on LEDs 0 to 2 of
// chain A and begins the lighting and the lamps, once.
static bool glowReady() {
    static bool begun = false;
    if (begun) {
        return true;
    }
    if (!Lighting::blank()) {
        test::fail("blank() false", "black to every LED");
        return false;
    }
    delay(BLANK_MS);
    Lamps::Settings settings;
    settings.of(Lamps::Group::PLAYFIELD_LOWER) = {CHAIN_A, GLOW_LEDS};
    settings.lamps = GLOW_LAMPS;
    settings.lampCount = sizeof GLOW_LAMPS / sizeof GLOW_LAMPS[0];
    Lighting::Settings bench;
    if (!Lamps::chainLeds(settings, bench.leds)) {
        test::fail("chainLeds() false", "true");
        return false;
    }
    lighting.configure(bench);
    lamps.configure(settings);
    if (!lighting.begin() || !lamps.begin()) {
        test::fail("the lighting's or the lamps' begin() false", "true");
        return false;
    }
    lamps.brightness(GLOW_SHARE, GLOW_SHARE);
    begun = true;
    return true;
}

// Hands the lighting driver the lamps' next frame and gets the colors of LEDs 0 to 2 of chain A.
static void glowColors(CRGB (&leds)[GLOW_LEDS]) {
    while (!lamps.update(nowUs())) {
    }
    for (uint16_t i = 0; i < GLOW_LEDS; ++i) {
        leds[i] = lighting.chain(CHAIN_A)[i];
    }
}

// Gets whether a color is lit in its one channel @p channel alone, 0 to 2 for red to blue, or dark
// where @p channel is none of them.
static bool only(const CRGB& c, uint8_t channel) {
    for (uint8_t k = 0; k < sizeof c.raw; ++k) {
        if ((c.raw[k] != 0) != (k == channel)) {
            return false;
        }
    }
    return true;
}

static void testCardLights() {
    if (!ready() || !glowReady()) {
        return;
    }
    if (!writeText(LIGHTS_GAME_FILE, LIGHTS_GAME) || !writeText(LIGHTS_MODE_FILE, LIGHTS_MODE) ||
        !writeText(LIGHTS_FILE, LIGHTS_TEXT)) {
        test::fail("writing the game's files failed", "they reach the card");
        return;
    }
    Game* g = cardGames.offer(LIGHTS_GAME_ID);
    if (g == nullptr) {
        test::fail("no game", "the card's games take the game");
        return;
    }
    if (g->mistake() != nullptr) {
        checked(*g);
        return;
    }
    constexpr uint8_t RED = 0;
    constexpr uint8_t GREEN = 1;
    constexpr uint8_t BLUE = 2;
    constexpr uint8_t DARK = 3;
    CRGB first[GLOW_LEDS];
    CRGB lit[GLOW_LEDS];
    CRGB after[GLOW_LEDS];
    // The game's start takes less than the second step's 1000 ms, so only the first lamp lights.
    startGame(*g);
    glowColors(first);
    runGame(*g, LIT_MS);
    glowColors(lit);
    g->stop();
    glowColors(after);
    if (!only(first[0], RED) || !only(first[1], DARK) || !only(first[2], DARK)) {
        test::fail("more than LED 0 lit at the start", "LED 0 red alone");
    } else if (!only(lit[0], RED) || !only(lit[1], GREEN) || !only(lit[2], BLUE)) {
        test::fail("LEDs 0 to 2 not red, green and blue", "each step's color at its time");
    } else if (!only(after[0], DARK) || !only(after[1], DARK) || !only(after[2], DARK)) {
        test::fail("an LED lit after the game stopped", "dark");
    } else {
        test::pass();
    }
}

// The longest and the mean of a run of times.
struct Spread {
    void add(uint32_t us) {
        longestUs = us > longestUs ? us : longestUs;
        sumUs += us;
        ++count;
    }
    uint32_t meanUs() const { return count != 0 ? uint32_t(sumUs / count) : 0; }

    uint32_t longestUs = 0;
    uint64_t sumUs = 0;
    uint32_t count = 0;
};

static void testTiming() {
    if (!ready()) {
        return;
    }
    if (!writeText(TIMING_GAME_FILE, TIMING_GAME) || !writeText(TIMING_BASE_FILE, TIMING_BASE) ||
        !writeText(TIMING_JACKPOT_FILE, TIMING_JACKPOT) ||
        !writeText(TIMING_SLIDE_FILE, TIMING_SLIDE)) {
        test::fail("writing the game's files failed", "they reach the card");
        return;
    }
    // The first offer reads and checks the game, as the start reads every game of the card.
    const uint32_t offeredUs = nowUs();
    Game* g = cardGames.offer(TIMING_GAME_ID);
    const uint32_t loadUs = nowUs() - offeredUs;
    if (g == nullptr) {
        test::fail("no game", "the card's games take the game");
        return;
    }
    if (g->mistake() != nullptr) {
        checked(*g);
        return;
    }
    startGame(*g);
    // The passes run back to back, as the main loop runs them, and an event comes between two
    // passes every EVENT_EVERY_MS. Only the game's call is timed. The lamps and the screen follow
    // each pass, as in the main loop.
    Spread events;
    Spread passes;
    const uint32_t runMs = test::durationMs(TIMING_QUICK_MS, TIMING_SOAK_MS);
    const uint32_t startedMs = millis();
    uint32_t handedMs = startedMs;
    while (millis() - startedMs < runMs) {
        if (millis() - handedMs >= EVENT_EVERY_MS) {
            handedMs = millis();
            const EventType type = events.count % TOGGLE_EVERY == 0 ? EventType::TOGGLE_SWITCHED
                                                                    : EventType::SCREEN_TAPPED;
            const uint32_t eventUs = nowUs();
            hand(*g, type);
            events.add(nowUs() - eventUs);
        }
        const uint32_t passUs = nowUs();
        g->update(nowUs());
        passes.add(nowUs() - passUs);
        lamps.update(nowUs());
        screen.render();
    }
    const int64_t score = g->score(0);
    g->stop();
    Serial.printf(
        "load %lu.%03lu ms, %lu events %lu us mean %lu us longest, %lu passes %lu us "
        "mean %lu us longest\n",
        static_cast<unsigned long>(loadUs / US_PER_MS),
        static_cast<unsigned long>(loadUs % US_PER_MS), static_cast<unsigned long>(events.count),
        static_cast<unsigned long>(events.meanUs()), static_cast<unsigned long>(events.longestUs),
        static_cast<unsigned long>(passes.count), static_cast<unsigned long>(passes.meanUs()),
        static_cast<unsigned long>(passes.longestUs));
    char seen[TIMES_CHARS];
    if (score <= 0) {
        snprintf(seen, sizeof seen, "%ld points", long(score));
        test::fail(seen, "the events score");
    } else if (loadUs > HostScreens::CURTAIN_HOLD_MS * US_PER_MS) {
        snprintf(seen, sizeof seen, "a load of %lu us", static_cast<unsigned long>(loadUs));
        test::fail(seen, "within the closed curtain's 200 ms");
    } else if (events.longestUs > EVENT_BUDGET_US) {
        snprintf(seen, sizeof seen, "an event of %lu us",
                 static_cast<unsigned long>(events.longestUs));
        test::fail(seen, "every event within 1 ms");
    } else if (passes.longestUs > PASS_BUDGET_US) {
        snprintf(seen, sizeof seen, "a pass of %lu us",
                 static_cast<unsigned long>(passes.longestUs));
        test::fail(seen, "every pass within 1 ms");
    } else {
        test::pass();
    }
}

static const Test TESTS[] = {
    {"game-host.saved-data", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testSavedData,
     resumeSavedData},
    {"game-host.boot-film", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testBootFilm, nullptr},
    {"game-host.switch", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testSwitch, nullptr},
    {"game-host.menu", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMenu, nullptr},
    {"game-host.menu-switch", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMenuSwitch, nullptr},
    {"game-host.setting", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testSetting, nullptr},
    {"game-host.built-in-game", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testBuiltInGame,
     nullptr},
    {"game-host.card-game", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testCardGame, nullptr},
    {"game-host.card-slide", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testCardSlide, nullptr},
    {"game-host.card-lights", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testCardLights,
     nullptr},
    {"game-host.timing", RunsOn::TEENSY, BENCH_LIMIT_S, BENCH_LIMIT_S, testTiming, nullptr},
    {"game-host.card-pulled", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testCardPulled, nullptr},
    {"game-host.fault-list", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testFaultList, nullptr},
};

extern const Program GAME_HOST = {TESTS, sizeof TESTS / sizeof TESTS[0]};
