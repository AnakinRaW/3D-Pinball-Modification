// Tests on the Teensy whether the controls driver reads the toggle switch on E-3 of the port
// expander and reports the flips a person makes.
//
//   at-rest   position() gives E-3 as a separate read of the MCP23008's GPIO finds it, and a switch
//             left alone publishes nothing
//   position  position() gives the position printed on the switch (asks at the bench)
//   flips     slow flips give one TOGGLE_SWITCHED each, and fast flips end on the position the
//             switch rests in (asks at the bench)
//
// Wiring: the port expander board on Wire2 and on INT, as pin-assignment.md gives it. position and
// flips need the stock toggle switch on E-3 and GND of the port expander board, as the controls
// design wires it. A test without an answer at the MCP23008's address skips. The shared driver
// publishes into the firmware's events, which this program reads.

#include <Arduino.h>
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/toggle-switch.h"
#include "io/i2c-bus.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t ADDRESS = 0x20;         // port-expander design: A0 to A2 at GND
constexpr uint8_t GPIO_REGISTER = 0x09;   // DS20001919F, Table 1-2: GPIO
constexpr uint32_t REST_MS = 2000;        // at-rest: the time the switch is left alone
constexpr uint32_t SLOW_FLIPS = 5;
constexpr uint32_t FAST_FLIPS = 10;
constexpr uint32_t QUIET_AFTER_MS = 3000;   // flips: the switch counts as left alone after this
constexpr uint32_t STEP_TIMEOUT_MS = 60000;
constexpr uint32_t REST_LIMIT_S = 5;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr size_t TEXT = 96;

using test::toggleSwitch;
static io::I2cTransfer probe(ADDRESS, nullptr, 0, nullptr, 0, {});
static uint8_t gpioByte = 0;
static io::I2cTransfer readGpio(ADDRESS, &GPIO_REGISTER, 1, &gpioByte, 1, {});
static bool begun = false;

// Begins the driver once after the start, and skips or fails the test where that cannot work.
static bool ready() {
    if (begun) {
        return true;
    }
    if (io::wire2Bus.requestAndWait(probe) != 0) {
        test::skip("no MCP23008 answers at 0x20 on Wire2");
        return false;
    }
    begun = toggleSwitch.begin();
    if (!begun) {
        test::fail("begin() false", "true");
    }
    return begun;
}

// Drops every event the firmware's events hold.
static void drain() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
}

// Waits up to ms for the next TOGGLE_SWITCHED, and gets whether it came.
static bool nextFlip(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && e.type == DriverEventType::TOGGLE_SWITCHED) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Asks a person to set the switch to a position and waits until position() gives it.
static bool setTo(uint8_t wanted) {
    char text[TEXT];
    snprintf(text, sizeof text, "set the switch to the position printed %u", wanted);
    test::step(text);
    const uint32_t t0 = millis();
    while (toggleSwitch.position() != wanted) {
        if (millis() - t0 >= STEP_TIMEOUT_MS) {
            snprintf(text, sizeof text, "position() %u", toggleSwitch.position());
            char expected[TEXT];
            snprintf(expected, sizeof expected, "%u", wanted);
            test::fail(text, expected);
            return false;
        }
        delay(1);
    }
    return true;
}

static void testAtRest() {
    if (!ready()) {
        return;
    }
    drain();
    DriverEvent e;
    if (nextFlip(e, REST_MS)) {
        test::fail("a TOGGLE_SWITCHED from a switch left alone", "none");
        return;
    }
    // The switch has rested, so no change waits that this read could take from the driver.
    if (io::wire2Bus.requestAndWait(readGpio) != 0) {
        test::fail("the read of GPIO failed", "a working read");
        return;
    }
    // The switch closes E-3 to ground in position 1.
    const uint8_t fromGpio =
        (gpioByte & io::PortExpander::maskOf(SwitchPins{}.toggle)) == 0 ? 1 : 0;
    if (toggleSwitch.position() != fromGpio) {
        char seen[TEXT];
        snprintf(seen, sizeof seen, "position() %u, GPIO 0x%02x", toggleSwitch.position(),
                 gpioByte);
        test::fail(seen, "1 where E-3 reads low, else 0");
        return;
    }
    test::pass();
}

static void testPosition() {
    if (!ready()) {
        return;
    }
    if (!setTo(1)) {
        return;
    }
    drain();
    if (!setTo(0)) {
        return;
    }
    DriverEvent e;
    if (!nextFlip(e, STEP_TIMEOUT_MS) || payload<DriverEventType::TOGGLE_SWITCHED>(e) != 0) {
        test::fail("no TOGGLE_SWITCHED with position 0", "one as the switch reaches 0");
        return;
    }
    test::pass();
}

static void testFlips() {
    if (!ready()) {
        return;
    }
    drain();
    char text[TEXT];
    char expected[TEXT];
    snprintf(text, sizeof text, "flip the switch %lu times, a second or more between flips",
             SLOW_FLIPS);
    test::step(text);
    uint8_t last = toggleSwitch.position();
    DriverEvent e;
    for (uint32_t i = 0; i < SLOW_FLIPS; ++i) {
        if (!nextFlip(e, STEP_TIMEOUT_MS)) {
            snprintf(text, sizeof text, "%lu TOGGLE_SWITCHED", i);
            snprintf(expected, sizeof expected, "%lu", SLOW_FLIPS);
            test::fail(text, expected);
            return;
        }
        const uint8_t moved = payload<DriverEventType::TOGGLE_SWITCHED>(e);
        if (moved == last) {
            snprintf(text, sizeof text, "flip %lu reports %u again", i + 1, moved);
            test::fail(text, "the other position");
            return;
        }
        last = moved;
        Serial.printf("flip %lu to %u at %lu us\n", i + 1, moved, e.time);
    }
    // The fast flips follow at once, so a person who goes on without a pause stays inside the
    // test.
    snprintf(text, sizeof text, "flip the switch %lu times as fast as possible, then leave it",
             FAST_FLIPS);
    test::step(text);
    if (!nextFlip(e, STEP_TIMEOUT_MS)) {
        test::fail("no TOGGLE_SWITCHED", "one for the first flip");
        return;
    }
    uint32_t count = 0;
    do {
        const uint8_t moved = payload<DriverEventType::TOGGLE_SWITCHED>(e);
        if (moved == last) {
            snprintf(text, sizeof text, "fast flip event %lu reports %u again", count + 1, moved);
            test::fail(text, "the other position");
            return;
        }
        last = moved;
        ++count;
    } while (nextFlip(e, QUIET_AFTER_MS));
    Serial.printf("%lu events for the fast flips\n", count);
    // A hand flips more often than asked, so the count is printed and not judged. Bounce shows as
    // a position reported twice in a row, which the loop above fails.
    if (last != toggleSwitch.position()) {
        snprintf(text, sizeof text, "the last event %u, position() %u", last,
                 toggleSwitch.position());
        test::fail(text, "the last event the position()");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"controls.at-rest", RunsOn::TEENSY, REST_LIMIT_S, REST_LIMIT_S, testAtRest, nullptr},
    {"controls.position", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testPosition, nullptr},
    {"controls.flips", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testFlips, nullptr},
};

extern const Program CONTROLS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
