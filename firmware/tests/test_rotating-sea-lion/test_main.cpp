// Tests on the computer whether the rotating sea lion component turns the rest positions of the
// magnetic rotary sensor driver into shots and turns. The tests hand it driver events made up as
// the driver publishes them.
//
//   shot          only movements of at least the set angle give SEA_LION_SHOT, both ways, with
//                 the angle in whole degrees and the time of the rest
//   first-rest    the first shot counts from the position begin() takes, also across the wrap of
//                 the positions
//   turns         completedTurn() and turns() follow the shots, and reset() clears them
//   reset-moving  a movement that reset() came into counts for nothing, and its rest starts the
//                 next one
//   other-events  ROTOR_MOVED is taken without an event, and any other event goes on
//   rocking       without setShot(), rests short of 30° from the start give no shot, also when
//                 the reading moved far between them, and a turn past it gives one
//   pieces        rests short of the set angle keep the reference, so a slow turn in pieces adds
//                 up to one shot with its whole angle
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/rotating-sea-lion.h"
#include "drivers/magnetic-rotary.h"
#include <unity.h>

constexpr uint32_t QUARTER = 1024;      // a quarter turn in the driver's steps, 90°
constexpr uint32_t HALF = 2048;         // half a turn, 180°
constexpr uint32_t TURN = 4096;         // a turn, 360°
constexpr uint32_t T_US = 1234567;      // the time of the events
constexpr uint16_t SHOT_DEG = 30;       // shot: the set angle
constexpr uint32_t AT_SHOT = 341;       // shot: 29.97°, which rounds to the set angle
constexpr uint32_t SHORT = 335;         // shot: 29.44°, which rounds below it
constexpr uint32_t PIECE = 114;         // pieces: 10.02°, a third of the set angle
constexpr int32_t START = 5000;         // first-rest: the driver's position at the start
constexpr int32_t BEFORE_WRAP = -100;   // first-rest: a start just below the positions' wrap

static DriverEvent event(DriverEventType type, uint32_t position) {
    return {T_US, type, MagneticRotaryDriver::SENSOR, position};
}

// Hands the component a movement that comes to rest at a position and gets the events it made.
static PinballEvents rest(RotatingSeaLion& lion, uint32_t position) {
    PinballEvents out;
    TEST_ASSERT_TRUE(lion.translate(event(DriverEventType::ROTOR_MOVED, position), out));
    TEST_ASSERT_EQUAL(0, out.count);
    TEST_ASSERT_TRUE(lion.translate(event(DriverEventType::ROTOR_STOPPED, position), out));
    return out;
}

// Rests at a position and requires one shot of an angle.
static void shot(RotatingSeaLion& lion, uint32_t position, int32_t degrees) {
    const PinballEvents out = rest(lion, position);
    TEST_ASSERT_EQUAL(1, out.count);
    TEST_ASSERT_TRUE(out.events[0].type == EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL(0, out.events[0].source);
    TEST_ASSERT_EQUAL_UINT32(T_US, out.events[0].time);
    TEST_ASSERT_EQUAL_INT32(degrees, payload<EventType::SEA_LION_SHOT>(out.events[0]));
}

// Rests at a position and requires no event.
static void noShot(RotatingSeaLion& lion, uint32_t position) {
    TEST_ASSERT_EQUAL(0, rest(lion, position).count);
}

static void testShot() {
    RotatingSeaLion lion;
    lion.begin(0);
    lion.setShot(SHOT_DEG);
    uint32_t at = 0;
    noShot(lion, at += SHORT);
    noShot(lion, at -= SHORT);
    shot(lion, at += AT_SHOT, SHOT_DEG);
    shot(lion, at -= AT_SHOT, -SHOT_DEG);
    shot(lion, at += QUARTER, 90);
    shot(lion, at -= HALF, -180);
    // A shot of two turns keeps its whole angle.
    shot(lion, at += 2 * TURN, 720);
    noShot(lion, at += SHORT);
}

static void testRocking() {
    RotatingSeaLion lion;
    lion.begin(0);
    PinballEvents out;
    // The rod's play moves the reading by up to a quarter turn and back, and it rests a few steps
    // off each time.
    const int32_t rests[] = {12, -26, 49, -36, 24};
    for (const int32_t r : rests) {
        TEST_ASSERT_TRUE(
            lion.translate(event(DriverEventType::ROTOR_MOVED, uint32_t(r) + QUARTER), out));
        TEST_ASSERT_EQUAL(0, out.count);
        noShot(lion, uint32_t(r));
    }
    // A rest just short of the default angle from the start gives no shot, half a turn one.
    TEST_ASSERT_EQUAL_UINT16(SHOT_DEG, RotatingSeaLion::SHOT_DEG);
    noShot(lion, SHORT);
    shot(lion, HALF, 180);
}

static void testPieces() {
    RotatingSeaLion lion;
    lion.begin(0);
    lion.setShot(SHOT_DEG);
    // A slow turn rests three times on the way. The pieces short of the set angle add up, and the
    // shot carries the whole angle from the last shot.
    noShot(lion, PIECE);
    noShot(lion, 2 * PIECE);
    shot(lion, 3 * PIECE, 30);
    noShot(lion, 3 * PIECE + PIECE);
    shot(lion, 3 * PIECE + QUARTER, 90);
    TEST_ASSERT_EQUAL_INT32(0, lion.turns());
}

static void testFirstRest() {
    RotatingSeaLion lion;
    lion.begin(START);
    lion.setShot(SHOT_DEG);
    shot(lion, uint32_t(START) + QUARTER, 90);

    RotatingSeaLion wrapped;
    wrapped.begin(BEFORE_WRAP);
    shot(wrapped, uint32_t(BEFORE_WRAP) + QUARTER, 90);
    shot(wrapped, uint32_t(BEFORE_WRAP), -90);
}

static void testTurns() {
    RotatingSeaLion lion;
    lion.begin(0);
    TEST_ASSERT_FALSE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(0, lion.turns());
    uint32_t at = 0;
    rest(lion, at += 3 * QUARTER);
    TEST_ASSERT_FALSE(lion.completedTurn());
    rest(lion, at += 3 * QUARTER);
    TEST_ASSERT_TRUE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(1, lion.turns());
    rest(lion, at += QUARTER);
    TEST_ASSERT_FALSE(lion.completedTurn());
    rest(lion, at += QUARTER);
    TEST_ASSERT_TRUE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(2, lion.turns());
    // A shot back takes a turn away and completes none.
    rest(lion, at -= HALF);
    TEST_ASSERT_FALSE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(1, lion.turns());
    // A movement short of the set angle adds nothing to the turns.
    lion.setShot(SHOT_DEG);
    rest(lion, at += SHORT);
    rest(lion, at -= SHORT);
    TEST_ASSERT_EQUAL_INT32(1, lion.turns());

    // reset() clears the turns and the progress toward the next, so three quarters complete none.
    lion.reset();
    TEST_ASSERT_FALSE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(0, lion.turns());
    rest(lion, at += 3 * QUARTER);
    TEST_ASSERT_FALSE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(0, lion.turns());

    // Counterclockwise turns count negative.
    lion.reset();
    rest(lion, at -= TURN);
    TEST_ASSERT_TRUE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(-1, lion.turns());
    rest(lion, at -= TURN + HALF);
    TEST_ASSERT_TRUE(lion.completedTurn());
    TEST_ASSERT_EQUAL_INT32(-2, lion.turns());
}

static void testResetMoving() {
    RotatingSeaLion lion;
    lion.begin(0);
    PinballEvents out;
    TEST_ASSERT_TRUE(lion.translate(event(DriverEventType::ROTOR_MOVED, QUARTER), out));
    lion.reset();
    TEST_ASSERT_TRUE(lion.translate(event(DriverEventType::ROTOR_STOPPED, HALF), out));
    TEST_ASSERT_EQUAL(0, out.count);
    TEST_ASSERT_EQUAL_INT32(0, lion.turns());
    shot(lion, HALF + QUARTER, 90);
    // reset() at rest drops nothing.
    lion.reset();
    shot(lion, HALF, -90);
}

static void testOtherEvents() {
    RotatingSeaLion lion;
    lion.begin(0);
    PinballEvents out;
    TEST_ASSERT_TRUE(lion.translate(event(DriverEventType::ROTOR_MOVED, TURN), out));
    TEST_ASSERT_EQUAL(0, out.count);
    TEST_ASSERT_FALSE(lion.translate(event(DriverEventType::DEVICE_FAILED, 1), out));
    TEST_ASSERT_EQUAL(0, out.count);
    TEST_ASSERT_FALSE(lion.translate(event(DriverEventType::BALL_DRAINED, 0), out));
    TEST_ASSERT_EQUAL(0, out.count);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testShot);
    RUN_TEST(testFirstRest);
    RUN_TEST(testTurns);
    RUN_TEST(testResetMoving);
    RUN_TEST(testOtherEvents);
    RUN_TEST(testRocking);
    RUN_TEST(testPieces);
    return UNITY_END();
}
