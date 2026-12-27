// Tests on the computer whether the backlight driver drives the backlight's pin as each brightness
// asks. The fake pin keeps what the driver did to it: the plain output's level, or the value and
// the resolution analogWrite() handed to the pin's timer.
//
//   switch-off    switchOff() drives the pin high as a plain output, with no driver begun
//   before-begin  set() before begin() leaves the pin alone, and brightness() gives 0
//   at-start      begin() sets the timer's frequency and turns the backlight off, once
//   levels        0 and 100 % take the plain output, high and low, and every share between them
//                 takes the timer, high for the dark share, at 12 bits, with the resolution put
//                 back
//   range         a brightness above 100 % gives what 100 % gives
//   screen-level  the screen's level spreads from the floor to full brightness, its ends held
//
// One driver serves at-start, levels and range, and at-start begins it.
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/pins.h"
#include "drivers/backlight.h"
#include <math.h>
#include <unity.h>

constexpr uint32_t CORE_BITS = 8;        // the resolution the Teensy core starts analogWrite() at
constexpr uint32_t DUTY_BITS = 12;       // the resolution set() hands the timer its value at
constexpr int QUARTER_DARK = 3072;       // 25 %: 75 % of 4096 steps high
constexpr int ONE_PERCENT_DARK = 4055;   // 1 %: 99 % of 4096 steps, rounded
constexpr int ALMOST_LIT_DARK = 41;      // 99 %: 1 % of 4096 steps, rounded
constexpr uint8_t HALF = 50;
constexpr uint8_t ABOVE_FULL = 101;
constexpr uint8_t MOST = 255;

static Backlight backlight;

void setUp() {
    fakePins[pins::BACKLIGHT] = FakePin{};
    fakeOutputs[pins::BACKLIGHT] = LOW;
    fakeAnalogBits = CORE_BITS;
}

void tearDown() {}

// Checks that the pin is a plain output at a level, with no timer driving it.
static void assertPlain(uint8_t level) {
    TEST_ASSERT_EQUAL_INT(OUTPUT, fakePins[pins::BACKLIGHT].mode);
    TEST_ASSERT_EQUAL_UINT32(level, fakeOutputs[pins::BACKLIGHT]);
    TEST_ASSERT_EQUAL_INT(-1, fakePins[pins::BACKLIGHT].duty);
}

// Checks that the timer drives the pin high for a value at 12 bits, and that the resolution every
// other pin takes is back at the core's.
static void assertTimer(int duty) {
    TEST_ASSERT_EQUAL_INT(duty, fakePins[pins::BACKLIGHT].duty);
    TEST_ASSERT_EQUAL_UINT32(DUTY_BITS, fakePins[pins::BACKLIGHT].dutyBits);
    TEST_ASSERT_EQUAL_UINT32(CORE_BITS, fakeAnalogBits);
}

void testSwitchOff() {
    Backlight::switchOff();
    assertPlain(HIGH);
}

void testBeforeBegin() {
    Backlight fresh;
    fresh.set(HALF);
    TEST_ASSERT_EQUAL_INT(-1, fakePins[pins::BACKLIGHT].mode);
    TEST_ASSERT_EQUAL_INT(-1, fakePins[pins::BACKLIGHT].duty);
    TEST_ASSERT_EQUAL_UINT8(0, fresh.brightness());
}

void testAtStart() {
    TEST_ASSERT_TRUE(backlight.begin());
    TEST_ASSERT_EQUAL_FLOAT(float(Backlight::PWM_HZ), fakePins[pins::BACKLIGHT].frequencyHz);
    assertPlain(HIGH);
    TEST_ASSERT_EQUAL_UINT8(0, backlight.brightness());

    // A second begin() changes neither the brightness nor the pin.
    backlight.set(HALF);
    fakePins[pins::BACKLIGHT].frequencyHz = 0;
    TEST_ASSERT_TRUE(backlight.begin());
    TEST_ASSERT_EQUAL_UINT8(HALF, backlight.brightness());
    TEST_ASSERT_EQUAL_FLOAT(0, fakePins[pins::BACKLIGHT].frequencyHz);
    TEST_ASSERT_NOT_EQUAL(-1, fakePins[pins::BACKLIGHT].duty);
}

void testLevels() {
    backlight.set(Backlight::FULL_PERCENT);
    assertPlain(LOW);
    TEST_ASSERT_EQUAL_UINT8(Backlight::FULL_PERCENT, backlight.brightness());

    backlight.set(0);
    assertPlain(HIGH);
    TEST_ASSERT_EQUAL_UINT8(0, backlight.brightness());

    const uint8_t quarter = Backlight::FULL_PERCENT / 4;
    backlight.set(quarter);
    assertTimer(QUARTER_DARK);
    TEST_ASSERT_EQUAL_UINT8(quarter, backlight.brightness());

    backlight.set(1);
    assertTimer(ONE_PERCENT_DARK);
    backlight.set(Backlight::FULL_PERCENT - 1);
    assertTimer(ALMOST_LIT_DARK);

    // Back to the plain output from the timer.
    backlight.set(Backlight::FULL_PERCENT);
    assertPlain(LOW);
}

void testRange() {
    for (uint8_t percent : {ABOVE_FULL, MOST}) {
        backlight.set(HALF);
        backlight.set(percent);
        assertPlain(LOW);
        TEST_ASSERT_EQUAL_UINT8(Backlight::FULL_PERCENT, backlight.brightness());
    }
}

void testScreenLevel() {
    const float half = (Backlight::LEVEL_MIN + Backlight::LEVEL_MAX) / 2;
    const uint8_t halfway = (Backlight::FLOOR_PERCENT + Backlight::FULL_PERCENT) / 2;
    const float past = Backlight::LEVEL_MAX - Backlight::LEVEL_MIN;
    struct Case {
        float level;
        uint8_t percent;
    };
    const Case cases[] = {
        {Backlight::LEVEL_MIN, Backlight::FLOOR_PERCENT},
        {Backlight::LEVEL_MAX, Backlight::FULL_PERCENT},
        {half, halfway},
        {Backlight::LEVEL_MIN - past, Backlight::FLOOR_PERCENT},
        {Backlight::LEVEL_MAX + past, Backlight::FULL_PERCENT},
        {NAN, Backlight::FLOOR_PERCENT},
    };
    for (const Case& c : cases) {
        backlight.setLevel(c.level);
        TEST_ASSERT_EQUAL_UINT8(c.percent, backlight.brightness());
    }
    // The floor still lights the backlight through the timer.
    backlight.setLevel(Backlight::LEVEL_MIN);
    TEST_ASSERT_NOT_EQUAL(-1, fakePins[pins::BACKLIGHT].duty);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testSwitchOff);
    RUN_TEST(testBeforeBegin);
    RUN_TEST(testAtStart);
    RUN_TEST(testLevels);
    RUN_TEST(testRange);
    RUN_TEST(testScreenLevel);
    return UNITY_END();
}
