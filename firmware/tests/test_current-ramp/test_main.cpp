// Tests on the computer whether the current ramp spreads a rise over its frames and lets a fall
// through at once.
//
//   rise          a frame may draw at most one part in the frames above the last frame's draw
//   fall          a frame that draws less than the last goes out at the draw it asks for
//   three-frames  a step from dark to the cap reaches the cap at the third frame
//   cap           no limit lies above the cap, also after a draw above it
//   one-frame     a ramp of 0 or 1 frames lets a frame rise to the cap at once
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/current-ramp.h"
#include <unity.h>

constexpr uint8_t FRAMES = 3;              // the lighting's ramp
constexpr uint32_t CAP_MW = 10000;         // the 3 A profile's 2000 mA at 5 V
constexpr uint32_t STEP_MW = 3333;         // a third of the cap, rounded down
constexpr uint32_t DARK_MW = 30;           // ten dark LEDs
constexpr uint32_t PART_MW = 4000;         // a frame between dark and the cap
constexpr uint32_t ABOVE_CAP_MW = 12000;   // a draw above the cap, as after a smaller profile
constexpr uint32_t TOP_MW = 0xFFFFFFF0;    // a draw at the top of the range, which a sum overflows

void setUp() {}

void tearDown() {}

// Sends frames that ask for a draw, each at what the ramp allows, and gets the last draw.
static uint32_t sendAsking(CurrentRamp& ramp, uint32_t askMw, uint8_t frames) {
    for (uint8_t i = 0; i < frames; ++i) {
        const uint32_t limitMw = ramp.limitMw(CAP_MW);
        ramp.sent(askMw < limitMw ? askMw : limitMw);
    }
    return ramp.drawnMw();
}

static void testRise() {
    CurrentRamp ramp(FRAMES);
    ramp.sent(DARK_MW);
    TEST_ASSERT_EQUAL_UINT32(DARK_MW + STEP_MW, ramp.limitMw(CAP_MW));
    ramp.sent(PART_MW);
    TEST_ASSERT_EQUAL_UINT32(PART_MW + STEP_MW, ramp.limitMw(CAP_MW));
    TEST_ASSERT_TRUE(STEP_MW * FRAMES <= CAP_MW);
}

static void testFall() {
    CurrentRamp ramp(FRAMES);
    ramp.sent(CAP_MW);
    TEST_ASSERT_EQUAL_UINT32(DARK_MW, sendAsking(ramp, DARK_MW, 1));
    TEST_ASSERT_EQUAL_UINT32(DARK_MW + STEP_MW, ramp.limitMw(CAP_MW));
}

static void testThreeFrames() {
    CurrentRamp ramp(FRAMES);
    ramp.sent(DARK_MW);
    TEST_ASSERT_EQUAL_UINT32(DARK_MW + STEP_MW, sendAsking(ramp, CAP_MW, 1));
    TEST_ASSERT_EQUAL_UINT32(DARK_MW + 2 * STEP_MW, sendAsking(ramp, CAP_MW, 1));
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, sendAsking(ramp, CAP_MW, 1));
}

static void testCap() {
    CurrentRamp ramp(FRAMES);
    ramp.sent(CAP_MW);
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, ramp.limitMw(CAP_MW));
    ramp.sent(ABOVE_CAP_MW);
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, ramp.limitMw(CAP_MW));
    ramp.sent(TOP_MW);
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, ramp.limitMw(CAP_MW));
    ramp.sent(CAP_MW - 1);
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, ramp.limitMw(CAP_MW));
}

static void testOneFrame() {
    CurrentRamp none(0);
    CurrentRamp one(1);
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, none.limitMw(CAP_MW));
    TEST_ASSERT_EQUAL_UINT32(CAP_MW, one.limitMw(CAP_MW));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testRise);
    RUN_TEST(testFall);
    RUN_TEST(testThreeFrames);
    RUN_TEST(testCap);
    RUN_TEST(testOneFrame);
    return UNITY_END();
}
