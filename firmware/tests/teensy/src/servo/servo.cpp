// Tests on the bench whether the servo driver moves the seesaw.
//
//   ends   the seesaw reaches both end positions without straining (asks at the bench)
//   quick  moves at the fastest speed turn the seesaw quickly between both end positions (asks
//          at the bench)
//
// Wiring: the SER0049 on pin 1.

#include <Arduino.h>
#include "test-harness.h"
#include "drivers/servo-driver.h"

constexpr uint32_t SETTLE_MS = 1000;   // added to a move's travel time
constexpr uint32_t ENDS_ROUNDS = 3;
constexpr uint32_t ASK_TIMEOUT_MS = 30000;
// the longest the test takes, its settle and travel times summed with room to spare
constexpr uint32_t ENDS_LIMIT_S = 60;

static ServoDriver endsServo;
static ServoDriver quickServo;

// Moves to a target and lets the servo arrive. A test bench, so the program may wait.
static void moveAndSettle(ServoDriver& servo, ServoDriver::Position target) {
    servo.moveTo(target);
    delay(servo.travelMs() + SETTLE_MS);
}

// Gets the verdict from a person's answer.
static void judge(test::Answer answer) {
    switch (answer) {
    case test::Answer::YES:
        test::pass();
        break;
    case test::Answer::NO:
        test::fail("n", "y");
        break;
    case test::Answer::NONE:
        test::skip("no answer");
        break;
    }
}

// ends: a person watches the seesaw over several moves between the two default end positions,
// the ones the machine uses.
static void testEnds() {
    if (!endsServo.begin()) {
        test::fail("begin() false", "begin() true");
        return;
    }
    delay(SETTLE_MS);
    for (uint32_t i = 0; i < ENDS_ROUNDS; ++i) {
        moveAndSettle(endsServo, ServoDriver::Position::END);
        moveAndSettle(endsServo, ServoDriver::Position::START);
    }
    judge(test::ask("Did the seesaw reach each extreme without the servo straining or humming "
                    "against it?",
                    ASK_TIMEOUT_MS));
}

// quick: a person watches the seesaw turn between the default end positions at the fastest speed,
// as the drain jiggles it, and then once more at the config's speed. Each move lasts its travel
// alone, so the seesaw turns back the moment it arrives.
static void testQuick() {
    if (!quickServo.begin()) {
        test::fail("begin() false", "begin() true");
        return;
    }
    delay(SETTLE_MS);
    for (uint32_t i = 0; i < ENDS_ROUNDS; ++i) {
        quickServo.moveTo(ServoDriver::Position::END, ServoDriver::SPEED_MAX_DEG_S);
        delay(quickServo.travelMs(ServoDriver::SPEED_MAX_DEG_S));
        quickServo.moveTo(ServoDriver::Position::START, ServoDriver::SPEED_MAX_DEG_S);
        delay(quickServo.travelMs(ServoDriver::SPEED_MAX_DEG_S));
    }
    delay(SETTLE_MS);
    moveAndSettle(quickServo, ServoDriver::Position::END);
    moveAndSettle(quickServo, ServoDriver::Position::START);
    judge(test::ask("Did the seesaw first turn quickly between both extremes three times, then "
                    "once out and back slowly?",
                    ASK_TIMEOUT_MS));
}

static const Test TESTS[] = {
    {"servo.ends", RunsOn::BENCH, ENDS_LIMIT_S, ENDS_LIMIT_S, testEnds, nullptr},
    {"servo.quick", RunsOn::BENCH, ENDS_LIMIT_S, ENDS_LIMIT_S, testQuick, nullptr},
};

extern const Program SERVO = {TESTS, sizeof TESTS / sizeof TESTS[0]};
