// Tests on the Teensy the event injector, through which a computer fakes the machine's sensors in
// a debug build, with the real break beam, solenoid and IR sensing drivers. The lines go straight
// into the injector, since the test runner holds the USB port.
//
//   pulls  a flipper press reaches the event queue, and pulling the drain beam, the first
//          sense line and an IR channel up and down gives the events of a ball there, and off is
//          taken. An IR channel without an entry refuses its pull
//
// The drain beam sits on an IR channel, so the IR driver begins before the break beam driver, and
// a ball in the beam gives that channel's BALL_DETECTED and BALL_RELEASED beside BALL_DRAINED.
//
// Wiring: nothing on the first sense line and nothing on the coils' trigger pins, since a pulled
// sense line fires its coil. The test skips where a board holds the sense line. The IR driver reads
// whatever its converters' bus returns, and its channels take the faked values whether or not they
// pass the calibration.

#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "core/pins.h"
#include "core/event-queue.h"
#include "drivers/break-beam.h"
#include "drivers/ir-sensing.h"
#include "drivers/solenoid-driver.h"
#include "host/event-injector.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint32_t SETTLE_MS = 2;    // a pin's pull charges what little hangs on it
constexpr uint32_t EVENT_MS = 500;   // the wait for an event, many IR cycles and driver ticks
constexpr uint32_t AFTER_MS = 200;   // the wait for an event that must not come
constexpr uint8_t IR_CHANNEL = 0;
constexpr uint16_t IR_CLEAR = 20;   // build values the faked levels take
constexpr uint16_t IR_BALL = 100;
constexpr uint8_t BEAM_CHANNEL = 15;
constexpr uint16_t BEAM_CLEAR = 800;   // a ball breaks the beam, so its value lies under the clear
constexpr uint16_t BEAM_BALL = 10;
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
    if (!floating(pins::SOLENOID_SENSES[0])) {
        test::skip("a board holds the first sense line");
        return false;
    }
    const IrChannelEntry entries[] = {
        {IR_CHANNEL, IR_CLEAR, IR_BALL, 0, IrSensor::NONE, false},
        {BEAM_CHANNEL, BEAM_CLEAR, BEAM_BALL, 1, IrSensor::DRAIN, true}};
    irSensing.configure(entries, sizeof entries / sizeof entries[0]);
    if (!irSensing.begin()) {
        test::fail("the IR sensing's begin() false", "true");
        return false;
    }
    if (!breakBeam.begin() || !solenoids.begin()) {
        test::fail("the break beam's or the solenoids' begin() false", "true");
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
    // A beam channel without its sensor reads near zero, which is a ball. The faked clear value
    // releases it, and the break beam driver takes the next ball as a new one.
    if (!send("EVENT PULL beam down", "EVENT OK")) {
        return;
    }
    delay(AFTER_MS);
    solenoids.arm(true);
    drain();
    const bool ok =
        gives("EVENT flipperButton 0 1", DriverEventType::FLIPPER_BUTTON, 0, "FLIPPER_BUTTON") &&
        gives("EVENT PULL beam up", DriverEventType::BALL_DRAINED, 0, "BALL_DRAINED") &&
        gives("EVENT PULL beam down", DriverEventType::BALL_RELEASED, BEAM_CHANNEL,
              "BALL_RELEASED") &&
        gives("EVENT PULL sense0 up", DriverEventType::SOLENOID_HIT, 0, "SOLENOID_HIT") &&
        quiet("EVENT PULL sense0 down") &&
        gives("EVENT PULL ir0 up", DriverEventType::BALL_DETECTED, IR_CHANNEL, "BALL_DETECTED") &&
        gives("EVENT PULL ir0 down", DriverEventType::BALL_RELEASED, IR_CHANNEL, "BALL_RELEASED") &&
        quiet("EVENT PULL ir0 off") &&
        send("EVENT PULL ir1 up", "EVENT FAIL the driver refused the pull");
    solenoids.arm(false);
    // Without a pull the sense line floats and the beam's channel reads its converter again, so
    // only the answers count.
    if (ok && send("EVENT PULL beam off", "EVENT OK") &&
        send("EVENT PULL sense0 off", "EVENT OK")) {
        test::pass();
    }
}

static const Test TESTS[] = {
    {"event-injector.pulls", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testPulls, nullptr},
};

extern const Program EVENT_INJECTOR = {TESTS, sizeof TESTS / sizeof TESTS[0]};
