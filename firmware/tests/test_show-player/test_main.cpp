// Tests on the computer whether the show player reads .lights files and plays their tracks on the
// lamps, on a fake lighting driver whose chains the tests read. The tests set the time through the
// fake GPT2 counter and the fake millis(), as the lamps' tests do.
//
//   read        a show with every effect, every kind of name, a strip, a palette and times after
//               the step before reads with its name, length, effects and tracks
//   mistakes    each mistake of a file is reported once with its line and column, and the player
//               keeps no show
//   too-many    a show past STEPS effects is refused with one problem
//   steps       each step starts at its time, dated to that time
//   cover       a higher track covers a lower one, and the lower track shows again in its old
//               rhythm once the higher effect ends
//   restore-run a run restored on one lamp of its group takes that lamp's place in the group
//   restore-fade  a restored fade goes on from the color the lamp shows, as far as its time
//   same-track  a later step on the same track and lamp replaces the earlier one for good
//   strips      an effect of a higher track on a perimeter stays above a later effect of a lower
//               track on ambient, and ambient shows again once it ends
//   clear       clear ends a track's effects, and the track below shows
//   rounds      a show that loops starts again after its length, one that does not stops and
//               keeps its last effects, and stop() removes them
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/show-player.h"
#include <string.h>
#include <unity.h>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t TEST_GAP_MS = 1000000;   // between two tests, so their frames never meet
constexpr uint8_t LEFT_CHAIN = 0;           // chain A, the left perimeter
constexpr uint8_t CEILING_CHAIN = 2;
constexpr uint8_t PLAYFIELD_CHAIN = 3;   // chain D, the lower section
constexpr uint16_t PLAYFIELD_LEDS = 8;
constexpr uint16_t STRIP_LEDS = 6;
constexpr uint8_t AMBIENT_SCALE = 128;   // the 6 A profile's ambientMax at the brightness 1
constexpr uint16_t ENTRIES = 1024;       // a show past STEPS effects
constexpr size_t TEXT_BYTES = 8192;
constexpr size_t FILE_BYTES = 16384;
constexpr uint8_t PROBLEMS = 32;
constexpr size_t PROBLEM_BYTES = 128;
const Layer SHOW = {7, 20};

// the playfield: p0 to p7, one LED each on chain D, the group row of p0 to p3 and the group back
// of p3 to p0
static char names[PLAYFIELD_LEDS][4];
static Lamps::LampSettings lampSettings[PLAYFIELD_LEDS];
const uint16_t LEDS[] = {0, 1, 2, 3, 4, 5, 6, 7};
const char* const ROW[] = {"p0", "p1", "p2", "p3"};
const char* const BACK[] = {"p3", "p2", "p1", "p0"};
const Lamps::LampGroupSettings GROUPS[] = {{"row", ROW, 4}, {"back", BACK, 4}};

static Lighting lighting;
static Lamps lamps(lighting);
static ShowPlayer show(lamps);
static YamlTree::Entry entries[ENTRIES];
static char text[TEXT_BYTES];
static YamlTree tree(entries, ENTRIES, text, TEXT_BYTES);
static char file[FILE_BYTES];
static uint32_t startMs = 0;

// Collects what the player and the tree report.
struct Collected : FileReport, YamlTree::Report {
    char texts[PROBLEMS][PROBLEM_BYTES];
    uint16_t lines[PROBLEMS];
    uint16_t columns[PROBLEMS];
    uint8_t count = 0;

    void found(const FileProblem& p) override {
        if (count < PROBLEMS) {
            snprintf(texts[count], PROBLEM_BYTES, "%s", p.text);
            lines[count] = p.line;
            columns[count] = p.column;
        }
        ++count;
    }
    void found(const YamlTree::Problem& p) override {
        found(FileProblem{"", uint16_t(p.line), uint16_t(p.column), p.text});
    }
};

static Collected problems;

// Reads @p yaml into the player and gets what load() said.
static bool load(const char* yaml) {
    problems.count = 0;
    TEST_ASSERT_TRUE_MESSAGE(tree.parse(yaml, strlen(yaml), problems, YamlTree::Names::WORDS),
                             "the file parses");
    return show.load(tree, "test.lights", problems);
}

void setUp() {
    show.stop();
    lamps.clear();
    startMs = fakeMillis + TEST_GAP_MS;
    fakeMillis = startMs;
    GPT2_CNT = startMs * US_PER_MS;
}

void tearDown() {}

// Sets the time to @p ms after the test's start, plays the show to it and hands on a frame.
static void at(uint32_t ms) {
    fakeMillis = startMs + ms;
    GPT2_CNT = fakeMillis * US_PER_MS;
    show.update(fakeMillis);
    TEST_ASSERT_TRUE_MESSAGE(lamps.update(GPT2_CNT), "no frame");
}

static CRGB crgb(Color c) {
    return CRGB(c.r, c.g, c.b);
}

static void expect(const CRGB& wanted, const CRGB& seen, const char* what) {
    char message[PROBLEM_BYTES];
    snprintf(message, sizeof message, "%s: %02x%02x%02x, expected %02x%02x%02x", what, seen.r,
             seen.g, seen.b, wanted.r, wanted.g, wanted.b);
    TEST_ASSERT_TRUE_MESSAGE(wanted == seen, message);
}

static void expectLamp(uint16_t lamp, Color wanted, const char* what) {
    expect(crgb(wanted), lighting.chain(PLAYFIELD_CHAIN)[lamp], what);
}

static void expectLeft(Color wanted, const char* what) {
    expect(crgb(wanted).nscale8(AMBIENT_SCALE), lighting.chain(LEFT_CHAIN)[0], what);
}

// Gets whether a problem whose text starts with @p start stands at @p line and @p column.
static bool reported(const char* start, uint16_t line, uint16_t column) {
    for (uint8_t k = 0; k < problems.count && k < PROBLEMS; ++k) {
        if (strncmp(problems.texts[k], start, strlen(start)) == 0 && problems.lines[k] == line &&
            problems.columns[k] == column) {
            return true;
        }
    }
    return false;
}

// read: every key of a step reads.
static void testRead() {
    const bool ok = load(R"(name: every
length: 900
loop: false
steps:
  - {at: 0, lamps: row, effect: set, a: red}
  - {at: "+120", track: 2, lamps: [p4, back, playfield], effect: blink, a: "#102030", b: black, on: 50, off: 60, for: 300}
  - {at: 200, track: 1, strip: ambient, effect: run, pattern: wipe, direction: down, a: {palette: rainbow, by: position}, mm_per_s: 300, skip_gaps: true}
  - {at: 200, lamps: p0, effect: pulse, a: white, b: below, period: 400}
  - {at: 300, lamps: p1, effect: fade, a: amber, ms: 100}
  - {at: 300, lamps: p2, effect: run, a: green, ms_per_lamp: 40}
  - {at: 400, lamps: p3, effect: off}
  - {at: 400, lamps: p5, effect: alternate, a: blue, b: green, on: 10, off: 20}
  - {at: 500, track: 2, effect: clear}
)");
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, problems.count, problems.count ? problems.texts[0] : "");
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_STRING("every", show.name());
    TEST_ASSERT_EQUAL_UINT32(900, show.lengthMs());
    TEST_ASSERT_EQUAL_UINT16(11, show.effects());
    TEST_ASSERT_EQUAL_UINT8(3, show.tracks());

    // the blink at "+120" stands 120 ms after the set
    show.start(SHOW, startMs);
    at(0);
    expectLamp(4, Color::BLACK, "the blink has not begun");
    at(120);
    expectLamp(4, Color{0x10, 0x20, 0x30}, "the blink 120 ms after the step before");
}

// mistakes: every mistake comes with its place.
static void testMistakes() {
    const bool ok = load(R"(name: broken
colour: red
steps:
  - {at: 0, lamps: nowhere, effect: set, a: red}
  - {at: 0, strip: roof, effect: set, a: red}
  - {at: 0, lamps: p0, effect: set, a: pink}
  - {at: 0, lamps: p0, effect: blink, a: red}
  - {at: 0, lamps: p0, effect: set}
  - {at: 0, track: 8, lamps: p0, effect: set, a: red}
  - {at: 0, lamps: p0, effect: run, a: red}
  - {at: 0, lamps: p0, effect: sparkle}
  - {at: 0, lamps: p0, effect: set, a: red, speed: 2}
  - {at: -5, lamps: p0, effect: set, a: red}
  - {at: 0, effect: set, a: red}
)");
    TEST_ASSERT_FALSE(ok);
    TEST_ASSERT_EQUAL_UINT16(0, show.effects());
    TEST_ASSERT_TRUE_MESSAGE(reported("colour: unknown key", 2, 1), "unknown top key");
    TEST_ASSERT_TRUE_MESSAGE(reported("lamp \"nowhere\" unknown", 4, 13), "unknown lamp");
    TEST_ASSERT_TRUE_MESSAGE(reported("strip \"roof\"", 5, 13), "unknown strip");
    TEST_ASSERT_TRUE_MESSAGE(reported("color \"pink\" unknown", 6, 37), "unknown color");
    TEST_ASSERT_TRUE_MESSAGE(reported("blink needs on and off", 7, 24), "blink without times");
    TEST_ASSERT_TRUE_MESSAGE(reported("set needs a", 8, 24), "set without a");
    TEST_ASSERT_TRUE_MESSAGE(reported("track takes a whole number from 0 to 7", 9, 13),
                             "track past the last");
    TEST_ASSERT_TRUE_MESSAGE(reported("a run along lamps needs ms_per_lamp", 10, 24),
                             "run without its speed");
    TEST_ASSERT_TRUE_MESSAGE(reported("effect \"sparkle\"", 11, 24), "unknown effect");
    TEST_ASSERT_TRUE_MESSAGE(reported("speed: unknown key of a step", 12, 45), "unknown step key");
    TEST_ASSERT_TRUE_MESSAGE(reported("at takes a whole number", 13, 6), "time before the start");
    TEST_ASSERT_TRUE_MESSAGE(reported("a step names lamps or a strip", 14, 5), "no lamps");
    TEST_ASSERT_EQUAL_UINT8(12, problems.count);
}

// too-many: one effect past STEPS refuses the show.
static void testTooMany() {
    size_t n = size_t(snprintf(file, sizeof file, "steps:\n"));
    for (uint16_t k = 0; k <= ShowPlayer::STEPS; ++k) {
        n += size_t(snprintf(file + n, sizeof file - n, "  - {at: %u, lamps: p0, effect: off}\n",
                             unsigned(k)));
    }
    TEST_ASSERT_FALSE(load(file));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    TEST_ASSERT_EQUAL_UINT16(0, show.effects());
}

// steps: each step starts at its time.
static void testSteps() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 100, lamps: p0, effect: set, a: red}
  - {at: 0, lamps: p1, effect: alternate, a: green, b: blue, on: 100, off: 100}
  - {at: 250, lamps: p2, effect: alternate, a: green, b: blue, on: 100, off: 100}
)"));
    show.start(SHOW, startMs);
    at(0);
    expectLamp(0, Color::BLACK, "before its time");
    expectLamp(1, Color::GREEN, "a step at 0 starts with the show");
    at(130);
    expectLamp(0, Color::RED, "after its time");
    expectLamp(1, Color::BLUE, "in its rhythm");
    // the update at 300 starts the step due at 250 dated to 250, so it shows 50 ms in
    at(300);
    expectLamp(2, Color::GREEN, "dated to its time, first color");
    at(360);
    expectLamp(2, Color::BLUE, "dated to its time, second color");
}

// cover: a higher track covers, and the lower one shows again in its rhythm.
static void testCover() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 0, lamps: row, effect: alternate, a: red, b: blue, on: 100, off: 100}
  - {at: 50, track: 2, lamps: p1, effect: set, a: white, for: 200}
  - {at: 100, track: 1, lamps: p1, effect: set, a: green, for: 50}
)"));
    show.start(SHOW, startMs);
    at(60);
    expectLamp(0, Color::RED, "the lower track beside the cover");
    expectLamp(1, Color::WHITE, "the higher track covers");
    at(120);
    expectLamp(1, Color::WHITE, "a later step of a lower track stays covered");
    expectLamp(0, Color::BLUE, "the lower track goes on beside");
    // At 310 the alternate of 0 is 110 ms into a round: blue. Restarted at 250 it would be red.
    at(310);
    expectLamp(1, Color::BLUE, "the lower track again, in its old rhythm");
    expectLamp(0, Color::BLUE, "the lamp beside in the same rhythm");
}

// restore-run: a run restored on one lamp keeps that lamp's place in the group.
static void testRestoreRun() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 0, lamps: row, effect: run, a: green, b: black, ms_per_lamp: 20}
  - {at: 0, track: 1, lamps: p2, effect: set, a: red, for: 100}
)"));
    show.start(SHOW, startMs);
    at(10);
    expectLamp(2, Color::RED, "covered");
    // the chase's head stands on the group's third lamp from 120 to 140 ms, its fourth after
    at(125);
    expectLamp(2, Color::GREEN, "the head on the restored lamp at its place in the group");
    expectLamp(1, Color::BLACK, "the head left the lamp before");
    at(145);
    expectLamp(2, Color::BLACK, "the head moved on");
    expectLamp(3, Color::GREEN, "the head on the next lamp");
}

// restore-fade: a restored fade goes on from the color the lamp shows.
static void testRestoreFade() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 0, lamps: p0, effect: fade, a: white, ms: 400}
  - {at: 100, track: 1, lamps: p0, effect: set, a: red, for: 100}
)"));
    show.start(SHOW, startMs);
    at(150);
    expectLamp(0, Color::RED, "covered");
    at(200);
    expect(blend(crgb(Color::RED), crgb(Color::WHITE), ease8InOutCubic(127)),
           lighting.chain(PLAYFIELD_CHAIN)[0], "half its way, from the color shown");
    at(410);
    expectLamp(0, Color::WHITE, "the fade's end");
}

// same-track: a later step on the same track replaces the earlier one for good.
static void testSameTrack() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 0, lamps: row, effect: set, a: blue}
  - {at: 0, track: 1, lamps: row, effect: set, a: red}
  - {at: 100, track: 1, lamps: p0, effect: set, a: green, for: 100}
)"));
    show.start(SHOW, startMs);
    at(150);
    expectLamp(0, Color::GREEN, "the later step");
    expectLamp(1, Color::RED, "the earlier step beside it");
    at(210);
    expectLamp(0, Color::BLUE, "the earlier step of the track stays replaced");
    expectLamp(1, Color::RED, "the earlier step goes on beside it");
}

// strips: a higher track on a perimeter stays above a lower track on ambient.
static void testStrips() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 0, strip: ambient, effect: set, a: blue}
  - {at: 0, track: 1, strip: perimeter_left, effect: set, a: red, for: 100}
  - {at: 50, strip: ambient, effect: set, a: green}
)"));
    show.start(SHOW, startMs);
    at(10);
    expectLeft(Color::RED, "the higher track on the perimeter");
    at(60);
    expectLeft(Color::RED, "stays above the later ambient step");
    expect(crgb(Color::GREEN).nscale8(AMBIENT_SCALE), lighting.chain(CEILING_CHAIN)[0],
           "the ceiling shows the later ambient step");
    at(110);
    expectLeft(Color::GREEN, "ambient once the perimeter's effect ends");
}

// clear: clear ends a track.
static void testClear() {
    TEST_ASSERT_TRUE(load(R"(length: 60000
steps:
  - {at: 0, lamps: p0, effect: set, a: blue}
  - {at: 0, track: 1, lamps: [p0, p1], effect: set, a: red}
  - {at: 100, track: 1, effect: clear}
)"));
    show.start(SHOW, startMs);
    at(50);
    expectLamp(0, Color::RED, "track 1");
    at(110);
    expectLamp(0, Color::BLUE, "track 0 after the clear");
    expectLamp(1, Color::BLACK, "nothing below on the other lamp");
}

// rounds: looping, stopping and stop().
static void testRounds() {
    TEST_ASSERT_TRUE(load(R"(length: 300
steps:
  - {at: 0, lamps: p0, effect: set, a: red}
  - {at: 100, lamps: p1, effect: set, a: green}
)"));
    show.start(SHOW, startMs);
    at(150);
    expectLamp(1, Color::GREEN, "the second step");
    at(310);
    TEST_ASSERT_TRUE(show.playing());
    expectLamp(0, Color::RED, "a new round's first step");
    expectLamp(1, Color::BLACK, "the new round's second step is not due");
    at(410);
    expectLamp(1, Color::GREEN, "the new round's second step");
    show.stop();
    TEST_ASSERT_FALSE(show.playing());
    at(420);
    expectLamp(0, Color::BLACK, "stop() removes the effects");

    TEST_ASSERT_TRUE(load(R"(length: 300
loop: false
steps:
  - {at: 0, lamps: p0, effect: set, a: red}
)"));
    show.start(SHOW, startMs + 1000);
    at(1100);
    TEST_ASSERT_TRUE(show.playing());
    at(1310);
    TEST_ASSERT_FALSE(show.playing());
    expectLamp(0, Color::RED, "a show that stops keeps its last effects");
}

int main() {
    for (uint16_t i = 0; i < PLAYFIELD_LEDS; ++i) {
        snprintf(names[i], sizeof names[i], "p%u", unsigned(i));
        lampSettings[i] = {names[i], Lamps::Group::PLAYFIELD_LOWER, &LEDS[i], 1};
    }
    Lamps::Settings settings;
    settings.of(Lamps::Group::PERIMETER_LEFT) = {LEFT_CHAIN, STRIP_LEDS};
    settings.of(Lamps::Group::PERIMETER_RIGHT) = {1, STRIP_LEDS};
    settings.of(Lamps::Group::CEILING) = {CEILING_CHAIN, STRIP_LEDS};
    settings.of(Lamps::Group::PLAYFIELD_LOWER) = {PLAYFIELD_CHAIN, PLAYFIELD_LEDS};
    settings.lamps = lampSettings;
    settings.lampCount = PLAYFIELD_LEDS;
    settings.lampGroups = GROUPS;
    settings.lampGroupCount = sizeof GROUPS / sizeof GROUPS[0];
    Lighting::Settings chains;
    Lamps::chainLeds(settings, chains.leds);
    lighting.configure(chains);
    lighting.current = Lighting::PROFILE_6A;
    lamps.configure(settings);
    lighting.begin();
    lamps.begin();

    UNITY_BEGIN();
    RUN_TEST(testRead);
    RUN_TEST(testMistakes);
    RUN_TEST(testTooMany);
    RUN_TEST(testSteps);
    RUN_TEST(testCover);
    RUN_TEST(testRestoreRun);
    RUN_TEST(testRestoreFade);
    RUN_TEST(testSameTrack);
    RUN_TEST(testStrips);
    RUN_TEST(testClear);
    RUN_TEST(testRounds);
    return UNITY_END();
}
