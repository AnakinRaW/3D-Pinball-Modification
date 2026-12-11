// Tests on the bench whether the servo driver moves the seesaw.
//
//   ends  the seesaw reaches both end positions without straining (asks at the bench)
//
// Wiring: the SER0049 on pin 0.

#include <Arduino.h>
#include "test-harness.h"
#include "drivers/servo-driver.h"

constexpr uint32_t SETTLE_MS = 1000;   // added to a move's travel time
constexpr uint32_t ENDS_ROUNDS = 3;
constexpr uint32_t ASK_TIMEOUT_MS = 30000;
// the longest the test takes, its settle and travel times summed with room to spare
constexpr uint32_t ENDS_LIMIT_S = 60;

static ServoDriver endsServo;

// Moves to a target and lets the servo arrive. A test bench, so the program may wait.
static void moveAndSettle(ServoDriver& servo, ServoDriver::Position target) {
    servo.moveTo(target);
    delay(servo.travelMs() + SETTLE_MS);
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
    switch (test::ask("Did the seesaw reach each extreme without the servo straining or humming "
                      "against it?",
                      ASK_TIMEOUT_MS)) {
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

static const Test TESTS[] = {
    {"servo.ends", RunsOn::BENCH, ENDS_LIMIT_S, ENDS_LIMIT_S, testEnds, nullptr},
};

extern const Program SERVO = {TESTS, sizeof TESTS / sizeof TESTS[0]};
