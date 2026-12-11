// Tests on the computer the light shows of a game's modes: the players GameLights gives for each
// mode, found by the game's id and the mode's name, on a fake lighting driver whose chain the tests
// read.
//
//   find      each mode added gets a player, found by its game and its mode alone, and a player
//             past SHOWS is refused
//   clear     clear() stops a show that plays, takes its effects off the lamps and gives every
//             player back
//   update    update() plays the steps of every player that plays at their times
//
// Run: pio test -e computer, which runs in CI as well.

#include "game/game-lights.h"
#include <string.h>
#include <unity.h>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t TEST_GAP_MS = 1000000;   // between two tests, so their frames never meet
constexpr uint8_t PLAYFIELD_CHAIN = 0;
constexpr uint16_t PLAYFIELD_LEDS = 2;
constexpr uint16_t ENTRIES = 64;
constexpr size_t TEXT_BYTES = 1024;
constexpr uint8_t BLINK_ON_MS = 100;   // the blink's time in red, then in black
constexpr uint32_t LATER_MS = 300;     // the later show's step
constexpr uint32_t FRAME_MS = 20;      // longer than the lamps take between two frames
const Layer FIRST = {1, 10};
const Layer SECOND = {2, 20};

const uint16_t LED_P0[] = {0};
const uint16_t LED_P1[] = {1};
const Lamps::LampSettings LAMPS[] = {
    {"p0", Lamps::Group::PLAYFIELD_LOWER, LED_P0, 1},
    {"p1", Lamps::Group::PLAYFIELD_LOWER, LED_P1, 1},
};

static Lighting lighting;
static Lamps lamps(lighting);
static GameLights lights(lamps);
static YamlTree::Entry entries[ENTRIES];
static char text[TEXT_BYTES];
static YamlTree tree(entries, ENTRIES, text, TEXT_BYTES);
static uint32_t startMs = 0;

// Fails on every mistake a show reports.
struct NoMistakes : FileReport, YamlTree::Report {
    void found(const FileProblem& p) override { TEST_FAIL_MESSAGE(p.text); }
    void found(const YamlTree::Problem& p) override { TEST_FAIL_MESSAGE(p.text); }
};

// Reads a show into a player.
static void load(ShowPlayer& player, const char* yaml) {
    NoMistakes report;
    TEST_ASSERT_TRUE(tree.parse(yaml, strlen(yaml), report, YamlTree::Names::WORDS));
    TEST_ASSERT_TRUE(player.load(tree, "test.lights", report));
}

void setUp() {
    lights.clear();
    lamps.clear();
    startMs = fakeMillis + TEST_GAP_MS;
    fakeMillis = startMs;
    GPT2_CNT = startMs * US_PER_MS;
}

void tearDown() {}

// Sets the time to @p ms after the test's start, plays the shows to it and hands on a frame.
static void at(uint32_t ms) {
    fakeMillis = startMs + ms;
    GPT2_CNT = fakeMillis * US_PER_MS;
    lights.update(fakeMillis);
    TEST_ASSERT_TRUE_MESSAGE(lamps.update(GPT2_CNT), "no frame");
}

// Gets the color of a lamp in the last frame.
static CRGB lamp(uint16_t i) {
    return lighting.chain(PLAYFIELD_CHAIN)[i];
}

static bool red(const CRGB& c) {
    return c.r > 0 && c.g == 0 && c.b == 0;
}

static bool dark(const CRGB& c) {
    return c.r == 0 && c.g == 0 && c.b == 0;
}

static void testFind() {
    ShowPlayer* base = lights.add("lit", "base");
    ShowPlayer* jackpot = lights.add("lit", "jackpot");
    TEST_ASSERT_NOT_NULL(base);
    TEST_ASSERT_NOT_NULL(jackpot);
    TEST_ASSERT_TRUE(base != jackpot);
    TEST_ASSERT_EQUAL_PTR(base, lights.find("lit", "base"));
    TEST_ASSERT_EQUAL_PTR(jackpot, lights.find("lit", "jackpot"));
    // Another game's mode of the same name, a game whose id begins the same and a part of a
    // mode's name find nothing.
    TEST_ASSERT_NULL(lights.find("dark", "base"));
    TEST_ASSERT_NULL(lights.find("li", "base"));
    TEST_ASSERT_NULL(lights.find("lit", "bas"));
    TEST_ASSERT_EQUAL_UINT8(2, lights.count());
    for (uint8_t m = lights.count(); m < GameLights::SHOWS; ++m) {
        TEST_ASSERT_NOT_NULL(lights.add("lit", "more"));
    }
    TEST_ASSERT_NULL(lights.add("lit", "past"));
    TEST_ASSERT_EQUAL_UINT8(GameLights::SHOWS, lights.count());
}

static void testClear() {
    ShowPlayer* glow = lights.add("lit", "base");
    load(*glow, "name: glow\nlength: 1000\nsteps:\n  - {at: 0, lamps: p0, effect: set, a: red}\n");
    glow->start(FIRST, startMs);
    at(FRAME_MS);
    TEST_ASSERT_TRUE(red(lamp(0)));
    lights.clear();
    TEST_ASSERT_FALSE(glow->playing());
    at(2 * FRAME_MS);
    TEST_ASSERT_TRUE(dark(lamp(0)));
    TEST_ASSERT_EQUAL_UINT8(0, lights.count());
    TEST_ASSERT_NULL(lights.find("lit", "base"));
}

static void testUpdate() {
    ShowPlayer* later = lights.add("lit", "base");
    ShowPlayer* blink = lights.add("lit", "bonus");
    load(*later,
         "name: later\nlength: 1000\nsteps:\n  - {at: 300, lamps: p0, effect: set, a: red}\n");
    load(*blink, "name: blink\nlength: 1000\nsteps:\n"
                 "  - {at: 0, lamps: p1, effect: blink, a: red, b: black, on: 100, off: 100}\n");
    later->start(FIRST, startMs);
    blink->start(SECOND, startMs);
    at(FRAME_MS);
    TEST_ASSERT_TRUE(dark(lamp(0)));
    TEST_ASSERT_TRUE(red(lamp(1)));
    at(BLINK_ON_MS + FRAME_MS);
    TEST_ASSERT_TRUE(dark(lamp(1)));
    at(LATER_MS + FRAME_MS);
    TEST_ASSERT_TRUE(red(lamp(0)));
}

int main() {
    Lamps::Settings settings;
    settings.of(Lamps::Group::PLAYFIELD_LOWER) = {PLAYFIELD_CHAIN, PLAYFIELD_LEDS};
    settings.lamps = LAMPS;
    settings.lampCount = sizeof LAMPS / sizeof LAMPS[0];
    Lighting::Settings chains;
    Lamps::chainLeds(settings, chains.leds);
    lighting.configure(chains);
    lamps.configure(settings);
    lighting.begin();
    lamps.begin();
    UNITY_BEGIN();
    RUN_TEST(testFind);
    RUN_TEST(testClear);
    RUN_TEST(testUpdate);
    return UNITY_END();
}
