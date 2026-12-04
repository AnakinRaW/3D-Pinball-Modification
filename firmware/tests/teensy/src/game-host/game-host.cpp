// The game-host program of docs/firmware/testing.md. Its tests run the game host and the host's
// screens on the Teensy with two test games, RED and GREEN, which show a full-screen picture of
// their color and count up a number on the overlay while they run.
//
//   switch       a game switched to while the first one's picture loads shows its picture whole,
//                and nothing of the first stays (asks at the bench)
//   menu         the menu opens over a game that keeps counting, and the count shows its current
//                number once the menu has closed (asks at the bench)
//   menu-switch  End game in the menu and Play on the other game's card start the other game
//
// Wiring: the Adafruit 2090 on its 8-bit bus and its touch controller on Wire2, as
// pin-assignment.md gives them, and the card. No LED lights. The tests write their pictures to
// /games/tests/.

#include <Arduino.h>
// FastLED takes Arduino's macros, which arduino_freertos.h behind <mutex> in config.h hides, so the
// lamps come first.
#include "components/lamps.h"

#include "components/config.h"
#include "components/file-system.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/display.h"
#include "drivers/storage.h"
#include "drivers/touch.h"
#include "game/game.h"
#include "game/machine.h"
#include "host/game-host.h"
#include "host/host-screens.h"
#include "test-drivers.h"
#include "test-harness.h"
#include "test-media.h"
#include <stdio.h>

constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr uint32_t ASK_MS = 120000;     // a person answers within two minutes
constexpr uint32_t STEPS_MS = 120000;   // a person carries a step out within two minutes
constexpr uint32_t LOAD_MS = 3000;      // far longer than a full-screen picture takes
constexpr uint32_t COUNT_MS = 100;      // how often a test game counts up
constexpr uint32_t EVENTS = 16;
constexpr Layer GAME_LAYER = {1, 10};
constexpr uint16_t RED = 0xF800;     // RGB565
constexpr uint16_t GREEN = 0x07E0;   // RGB565
constexpr size_t NUMBER_CHARS = 12;

using test::display;
using test::files;
using test::lighting;
using test::screen;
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
    int32_t score(uint8_t) const override { return int32_t(count); }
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

// The program's objects lie in the PSRAM, since the firmware's code fills RAM1. Each has a
// constructor that runs at the start.
EXTMEM ColorGame red("RED", "host-red.img");
EXTMEM ColorGame green("GREEN", "host-green.img");
Game* const games[] = {&red, &green};
EXTMEM Lamps lamps(lighting);
Machine machine{screen, sounds, lamps, videoPlayer, files};
EXTMEM GameHost host(machine, {});
EXTMEM Config hostConfig(files);
EXTMEM HostScreens screens(host, screen, files, storage, hostConfig, sounds, touch);
bool screensBegun = false;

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
// Skips the test without a card or without the display module.
static bool ready() {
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
    if (!touch.present()) {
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

static const Test TESTS[] = {
    {"game-host.switch", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testSwitch, nullptr},
    {"game-host.menu", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMenu, nullptr},
    {"game-host.menu-switch", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMenuSwitch, nullptr},
};

extern const Program GAME_HOST = {TESTS, sizeof TESTS / sizeof TESTS[0]};
