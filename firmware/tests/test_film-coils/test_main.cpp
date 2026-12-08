// Tests on the computer whether a film's cues fire their coils as the film shows their frames,
// with a fake that notes every coil it is asked to fire.
//
//   cues       each cue fires its coil once, in order, as the film reaches its frame
//   late       a cue fires up to a frame after its own and drops when the film is further on
//   refused    a coil that does not fire drops its cue, and the next cue fires
//   start-stop no cue fires before start() or after stop(), and start() begins at the first cue
//   spaced     cues closer than the longest pull and cues out of order fail the check
//   boot-cues  the boot film's cues lie in order, fire one coil at a time and name the solenoid
//              driver's coils
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/solenoid-driver.h"
#include "host/boot-film-coils.h"
#include "host/film-coils.h"
#include <unity.h>
#include <vector>

constexpr uint32_t PULL_MAX_MS = 200;   // a pull as long as the solenoid driver's longest

static std::vector<uint8_t> fired;
static uint8_t refusedCoil = 0xFF;   // the coil the fake does not fire

static bool fire(uint8_t coil) {
    if (coil == refusedCoil) {
        return false;
    }
    fired.push_back(coil);
    return true;
}

static void assertFired(const std::vector<uint8_t>& wanted) {
    TEST_ASSERT_EQUAL_size_t(wanted.size(), fired.size());
    for (size_t i = 0; i < wanted.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT8(wanted[i], fired[i]);
    }
}

void setUp() {
    fired.clear();
    refusedCoil = 0xFF;
}

void tearDown() {}

static void testCues() {
    const FilmCue cues[] = {{2, 1}, {9, 3}, {20, 2}};
    FilmCoils coils(cues, 3, fire);
    coils.start();
    for (uint32_t frame = 0; frame < 2; ++frame) {
        coils.update(frame);
    }
    assertFired({});
    coils.update(2);
    assertFired({1});
    coils.update(2);
    for (uint32_t frame = 3; frame < 30; ++frame) {
        coils.update(frame);
    }
    assertFired({1, 3, 2});
    TEST_ASSERT_FALSE(coils.active());
}

static void testLate() {
    const FilmCue cues[] = {{5, 0}, {10, 1}, {20, 2}};
    FilmCoils coils(cues, 3, fire);
    coils.start();
    coils.update(5 + FilmCoils::LATE_FRAMES);
    assertFired({0});
    coils.update(10 + FilmCoils::LATE_FRAMES + 1);
    assertFired({0});
    TEST_ASSERT_TRUE(coils.active());
    coils.update(20);
    assertFired({0, 2});
}

static void testRefused() {
    const FilmCue cues[] = {{3, 1}, {12, 2}};
    FilmCoils coils(cues, 2, fire);
    coils.start();
    refusedCoil = 1;
    coils.update(3);
    refusedCoil = 0xFF;
    coils.update(4);
    assertFired({});
    coils.update(12);
    assertFired({2});
}

static void testStartStop() {
    const FilmCue cues[] = {{0, 0}, {10, 3}};
    FilmCoils coils(cues, 2, fire);
    coils.update(0);
    assertFired({});
    TEST_ASSERT_FALSE(coils.active());
    coils.start();
    TEST_ASSERT_TRUE(coils.active());
    coils.update(0);
    assertFired({0});
    coils.stop();
    TEST_ASSERT_FALSE(coils.active());
    coils.update(10);
    assertFired({0});
    coils.start();
    coils.update(0);
    coils.update(10);
    assertFired({0, 0, 3});
}

static void testSpaced() {
    // The frames after the earlier cue's latest firing have to outlast the pull.
    constexpr uint32_t apart = PULL_MAX_MS / FilmCoils::FRAME_MS + FilmCoils::LATE_FRAMES;
    const FilmCue tight[] = {{10, 0}, {10 + apart, 1}};
    const FilmCue enough[] = {{10, 0}, {10 + apart + 1, 1}};
    const FilmCue unordered[] = {{40, 0}, {10, 1}};
    TEST_ASSERT_FALSE(FilmCoils::spaced(tight, 2, PULL_MAX_MS));
    TEST_ASSERT_TRUE(FilmCoils::spaced(enough, 2, PULL_MAX_MS));
    TEST_ASSERT_FALSE(FilmCoils::spaced(unordered, 2, PULL_MAX_MS));
    TEST_ASSERT_TRUE(FilmCoils::spaced(enough, 1, PULL_MAX_MS));
}

static void testBootCues() {
    TEST_ASSERT_TRUE(BOOT_FILM_COIL_COUNT > 0);
    TEST_ASSERT_TRUE(
        FilmCoils::spaced(BOOT_FILM_COILS, BOOT_FILM_COIL_COUNT, SolenoidDriver::PULL_MAX_MS));
    for (size_t i = 0; i < BOOT_FILM_COIL_COUNT; ++i) {
        TEST_ASSERT_TRUE(BOOT_FILM_COILS[i].coil < SolenoidDriver::COILS);
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testCues);
    RUN_TEST(testLate);
    RUN_TEST(testRefused);
    RUN_TEST(testStartStop);
    RUN_TEST(testSpaced);
    RUN_TEST(testBootCues);
    return UNITY_END();
}
