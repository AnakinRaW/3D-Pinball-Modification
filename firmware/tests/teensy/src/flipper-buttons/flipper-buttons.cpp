// Tests on the Teensy whether the flipper button driver reads the buttons on E-9 and E-10 of the
// port expander's second MCP23008 and reports the presses a person makes.
//
//   at-rest   pressed() gives each button as a separate read of the second MCP23008's GPIO finds
//             it, and buttons left alone publish nothing. Where that chip does not answer,
//             the machine has no flipper buttons and nothing fails
//   presses   slow presses give a press and a release each, and fast presses end on the state the
//             button rests in (asks at the bench)
//
// Wiring: the port expander board on Wire2 and on INT, as pin-assignment.md gives it, and the
// second port expander board with the flipper buttons on E-9 and E-10. presses skips without an
// answer at the second MCP23008's address. The shared driver publishes into the firmware's events,
// which this program reads.

#include <Arduino.h>
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/flipper-buttons.h"
#include "io/i2c-bus.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t SECOND = 0x21;          // port-expander design: the second chip's A0 at VDD
constexpr uint8_t GPIO_REGISTER = 0x09;   // DS20001919F, Table 1-2: GPIO
constexpr uint8_t CHIP_PINS = 8;
constexpr uint32_t REST_MS = 2000;   // at-rest: the time the buttons are left alone
constexpr uint32_t SLOW_PRESSES = 5;
constexpr uint32_t FAST_PRESSES = 10;
constexpr uint32_t QUIET_AFTER_MS = 3000;   // presses: the button counts as left alone after this
constexpr uint32_t STEP_TIMEOUT_MS = 60000;
constexpr uint32_t REST_LIMIT_S = 5;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr uint8_t PRESSED = 1;
constexpr size_t TEXT = 96;

using test::flipperButtons;
static io::I2cTransfer probe(SECOND, nullptr, 0, nullptr, 0, {});
static uint8_t gpioByte = 0;
static io::I2cTransfer readGpio(SECOND, &GPIO_REGISTER, 1, &gpioByte, 1, {});
static bool begun = false;
static const char* const NAMES[FlipperButtons::BUTTONS] = {"left", "right"};

// Gets whether the second MCP23008 answers on Wire2.
static bool secondAnswers() {
    return io::wire2Bus.requestAndWait(probe) == 0;
}

// Begins the driver once after the start, and fails the test where that does not work.
static bool ready() {
    if (begun) {
        return true;
    }
    begun = flipperButtons.begin();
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

// Waits up to ms for the next FLIPPER_BUTTON, and gets whether it came.
static bool nextButton(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && e.type == DriverEventType::FLIPPER_BUTTON) {
            return true;
        }
        delay(1);
    }
    return false;
}

static void testAtRest() {
    // Without the second chip the machine has no flipper buttons, which is no failure.
    if (!begun && !secondAnswers()) {
        if (!flipperButtons.begin() || flipperButtons.fitted()) {
            test::fail("begin() false or fitted() true without the second MCP23008",
                       "begin() true and fitted() false");
            return;
        }
        Serial.printf("no second MCP23008, so there are no flipper buttons\n");
        test::pass();
        return;
    }
    if (!ready()) {
        return;
    }
    drain();
    DriverEvent e;
    if (nextButton(e, REST_MS)) {
        test::fail("a FLIPPER_BUTTON from buttons left alone", "none");
        return;
    }
    char seen[TEXT];
    // The buttons have rested, so no change waits that this read could take from the driver.
    if (io::wire2Bus.requestAndWait(readGpio) != 0) {
        test::fail("the read of the second MCP23008's GPIO failed", "a working read");
        return;
    }
    // A button closes its pin to ground while it is held.
    for (uint8_t b = 0; b < FlipperButtons::BUTTONS; ++b) {
        const uint8_t number =
            b == FlipperButtons::LEFT ? SwitchPins{}.flipperLeft : SwitchPins{}.flipperRight;
        const uint32_t pin = uint32_t(io::PortExpander::maskOf(number)) >> CHIP_PINS;
        const bool fromGpio = (gpioByte & pin) == 0;
        if (flipperButtons.pressed(b) != fromGpio) {
            snprintf(seen, sizeof seen, "%s pressed() %d, GPIO 0x%02x", NAMES[b],
                     flipperButtons.pressed(b), gpioByte);
            test::fail(seen, "pressed where the pin reads low");
            return;
        }
    }
    test::pass();
}

// Asks for slow presses of one button and checks each press and release.
static bool slowPresses(uint8_t button) {
    char text[TEXT];
    char expected[TEXT];
    snprintf(text, sizeof text, "press the %s button %lu times, a second or more between presses",
             NAMES[button], SLOW_PRESSES);
    test::step(text);
    bool last = flipperButtons.pressed(button);
    DriverEvent e;
    for (uint32_t i = 0; i < 2 * SLOW_PRESSES; ++i) {
        if (!nextButton(e, STEP_TIMEOUT_MS) || e.source != button) {
            snprintf(text, sizeof text, "%lu FLIPPER_BUTTON from the %s button", i, NAMES[button]);
            snprintf(expected, sizeof expected, "%lu", 2 * SLOW_PRESSES);
            test::fail(text, expected);
            return false;
        }
        const bool now = payload<DriverEventType::FLIPPER_BUTTON>(e) == PRESSED;
        if (now == last) {
            snprintf(text, sizeof text, "event %lu reports %d again", i + 1, now);
            test::fail(text, "a press and a release by turns");
            return false;
        }
        last = now;
    }
    return true;
}

// Asks for fast presses of one button and checks that the events alternate and end on its state.
static bool fastPresses(uint8_t button) {
    char text[TEXT];
    snprintf(text, sizeof text, "press the %s button %lu times as fast as possible, then leave it",
             NAMES[button], FAST_PRESSES);
    test::step(text);
    bool last = flipperButtons.pressed(button);
    DriverEvent e;
    if (!nextButton(e, STEP_TIMEOUT_MS)) {
        test::fail("no FLIPPER_BUTTON", "one for the first press");
        return false;
    }
    uint32_t count = 0;
    do {
        const bool now = payload<DriverEventType::FLIPPER_BUTTON>(e) == PRESSED;
        if (e.source != button || now == last) {
            snprintf(text, sizeof text, "fast event %lu from %u reports %d", count + 1, e.source,
                     now);
            test::fail(text, "the other state from the same button");
            return false;
        }
        last = now;
        ++count;
    } while (nextButton(e, QUIET_AFTER_MS));
    // A hand presses more often than asked, so the count is printed and not judged.
    Serial.printf("%lu events for the fast presses of the %s button\n", count, NAMES[button]);
    if (last != flipperButtons.pressed(button)) {
        snprintf(text, sizeof text, "the last event %d, pressed() %d", last,
                 flipperButtons.pressed(button));
        test::fail(text, "the last event the pressed()");
        return false;
    }
    return true;
}

static void testPresses() {
    if (!begun && !secondAnswers()) {
        test::skip("no second MCP23008 answers at 0x21 on Wire2");
        return;
    }
    if (!ready()) {
        return;
    }
    drain();
    for (uint8_t b = 0; b < FlipperButtons::BUTTONS; ++b) {
        if (!slowPresses(b) || !fastPresses(b)) {
            return;
        }
    }
    test::pass();
}

static const Test TESTS[] = {
    {"flipper-buttons.at-rest", RunsOn::TEENSY, REST_LIMIT_S, REST_LIMIT_S, testAtRest, nullptr},
    {"flipper-buttons.presses", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testPresses, nullptr},
};

extern const Program FLIPPER_BUTTONS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
