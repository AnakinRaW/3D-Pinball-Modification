// Tests on the Teensy the event injector, through which a computer fakes the machine's sensors in
// a debug build, with the real break beam, solenoid and IR sensing drivers. The lines go straight
// into the injector, since the test runner holds the USB port.
//
//   pulls  a flipper press reaches the event queue, and pulling the drain beam's pin, the first
//          sense line and an IR channel up and down gives the events of a ball there, and off is
//          taken. An IR channel without an entry refuses its pull
//
// Wiring: nothing on the drain beam's receiver pin and on the first sense line, and nothing on the
// coils' trigger pins, since a pulled sense line fires its coil. The test skips where a board holds
// one of the two input pins. The IR driver reads whatever its converters' bus returns, so its
// channel fails its calibration and still takes the faked value.

#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "core/event-queue.h"
#include "drivers/break-beam.h"
#include "drivers/ir-sensing.h"
#include "drivers/solenoid-driver.h"
#include "host/event-injector.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t BEAM_PIN = 31;     // pin-assignment.md: Receiver output of the ball drain gate
constexpr uint8_t SENSE_PIN = 36;    // pin-assignment.md: Solenoid sense 1
constexpr uint32_t SETTLE_MS = 2;    // a pin's pull charges what little hangs on it
constexpr uint32_t EVENT_MS = 500;   // the wait for an event, many IR cycles and driver ticks
constexpr uint32_t AFTER_MS = 200;   // the wait for an event that must not come
constexpr uint8_t IR_CHANNEL = 0;
constexpr uint16_t IR_CLEAR = 20;   // build values the faked levels take
constexpr uint16_t IR_BALL = 100;
constexpr uint32_t LIMIT_S = 30;
constexpr size_t TEXT = 96;

using test::breakBeam;
using test::irSensing;
using test::solenoids;

// A USB port that keeps the last answer without its line break.
class LastAnswer final : public io::CommandPort {
public:
    size_t read(uint8_t*, size_t) override { return 0; }

    bool answer(const uint8_t* head, size_t headBytes, const uint8_t*, size_t) override {
        size_t n = headBytes < sizeof last - 1 ? headBytes : sizeof last - 1;
        memcpy(last, head, n);
        while (n > 0 && (last[n - 1] == '\n' || last[n - 1] == '\r')) {
            --n;
        }
        last[n] = '\0';
        return true;
    }

    char last[TEXT] = {};
};

static IrFake irFakeOf(InputPull pull) {
    return pull == InputPull::UP     ? IrFake::BALL
           : pull == InputPull::DOWN ? IrFake::CLEAR
                                     : IrFake::OFF;
}

static const EventInjector::Input INPUTS[] = {
    {"beam", [](InputPull pull) { return breakBeam.pull(pull); }},
    {"sense0", [](InputPull pull) { return solenoids.pullSense(0, pull); }},
    {"ir0", [](InputPull pull) { return irSensing.fake(0, irFakeOf(pull)); }},
    {"ir1", [](InputPull pull) { return irSensing.fake(1, irFakeOf(pull)); }},
};

static LastAnswer port;
static EventInjector injector(events, port, INPUTS, sizeof INPUTS / sizeof INPUTS[0]);

// Gets whether nothing holds a pin: its pull-up reads high and its pull-down low.
static bool floating(uint8_t pin) {
    pinMode(pin, INPUT_PULLUP);
    delay(SETTLE_MS);
    const bool high = digitalReadFast(pin) == HIGH;
    pinMode(pin, INPUT_PULLDOWN);
    delay(SETTLE_MS);
    const bool low = digitalReadFast(pin) == LOW;
    pinMode(pin, INPUT);
    return high && low;
}

// Begins the drivers and the injector, and fails or skips the test where one cannot run.
static bool ready() {
    if (!floating(BEAM_PIN) || !floating(SENSE_PIN)) {
        test::skip("a board holds the drain beam's pin or the first sense line");
        return false;
    }
    if (!breakBeam.begin() || !solenoids.begin()) {
        test::fail("the break beam's or the solenoids' begin() false", "true");
        return false;
    }
    const IrChannelEntry entry = {IR_CHANNEL, IR_CLEAR, IR_BALL, 0, IrSensor::NONE, false};
    irSensing.configure(&entry, 1);
    if (!irSensing.begin()) {
        test::fail("the IR sensing's begin() false", "true");
        return false;
    }
    if (!injector.begin()) {
        test::fail("the injector's begin() false", "true");
        return false;
    }
    return true;
}

// Empties the events.
static void drain() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
}

// Waits up to ms for an event of a type, and gets whether it came from the source given.
static bool next(DriverEventType type, uint8_t source, uint32_t ms) {
    const uint32_t t0 = millis();
    DriverEvent e;
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && e.type == type) {
            return e.source == source;
        }
        delay(1);
    }
    return false;
}

// Sends a line and fails the test where the answer differs from the one wanted.
static bool send(const char* line, const char* wanted) {
    port.last[0] = '\0';
    injector.command(line);
    if (strcmp(port.last, wanted) != 0) {
        char seen[TEXT];
        snprintf(seen, sizeof seen, "%s answered \"%s\"", line, port.last);
        test::fail(seen, wanted);
        return false;
    }
    return true;
}

// Sends a line, then fails the test where the event does not follow.
static bool gives(const char* line, DriverEventType type, uint8_t source, const char* name) {
    if (!send(line, "EVENT OK")) {
        return false;
    }
    if (!next(type, source, EVENT_MS)) {
        char seen[TEXT];
        snprintf(seen, sizeof seen, "no %s after %s", name, line);
        test::fail(seen, name);
        return false;
    }
    return true;
}

// Sends a line, then fails the test where an event follows.
static bool quiet(const char* line) {
    if (!send(line, "EVENT OK")) {
        return false;
    }
    DriverEvent e;
    const uint32_t t0 = millis();
    while (millis() - t0 < AFTER_MS) {
        if (events.read(&e, 1) == 1) {
            char seen[TEXT];
            snprintf(seen, sizeof seen, "event type %u after %s", unsigned(e.type), line);
            test::fail(seen, "none");
            return false;
        }
        delay(1);
    }
    return true;
}

static void testPulls() {
    if (!ready()) {
        return;
    }
    solenoids.arm(true);
    drain();
    const bool ok =
        gives("EVENT flipperButton 0 1", DriverEventType::FLIPPER_BUTTON, 0, "FLIPPER_BUTTON") &&
        gives("EVENT PULL beam up", DriverEventType::BALL_DRAINED, 0, "BALL_DRAINED") &&
        quiet("EVENT PULL beam down") &&
        gives("EVENT PULL sense0 up", DriverEventType::SOLENOID_HIT, 0, "SOLENOID_HIT") &&
        quiet("EVENT PULL sense0 down") &&
        gives("EVENT PULL ir0 up", DriverEventType::BALL_DETECTED, IR_CHANNEL, "BALL_DETECTED") &&
        gives("EVENT PULL ir0 down", DriverEventType::BALL_RELEASED, IR_CHANNEL, "BALL_RELEASED") &&
        quiet("EVENT PULL ir0 off") &&
        send("EVENT PULL ir1 up", "EVENT FAIL the driver refused the pull");
    solenoids.arm(false);
    // Without a pull the pins float, so only the answers count.
    if (ok && send("EVENT PULL beam off", "EVENT OK") &&
        send("EVENT PULL sense0 off", "EVENT OK")) {
        test::pass();
    }
}

static const Test TESTS[] = {
    {"event-injector.pulls", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testPulls, nullptr},
};

extern const Program EVENT_INJECTOR = {TESTS, sizeof TESTS / sizeof TESTS[0]};
