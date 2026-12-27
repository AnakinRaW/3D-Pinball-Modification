// Tests on the Teensy whether the contact driver reports the contacts a person closes on the port
// expander's pins that no switch takes, and reports the contacts failed while the bus is lost.
//
//   idle      with every contact open, no CONTACT_CLOSED comes and no part fails
//   inputs    closing each contact on a fitted chip once gives one CONTACT_CLOSED with its pin
//             (asks at the bench)
//   bounce    ten taps on one contact give ten CONTACT_CLOSED (asks at the bench)
//   bus-lost  SDA held at GND for longer than 1 s reports the contacts failed with error flags,
//             and recovered once SDA is free (asks at the bench)
//
// Wiring: either port expander board, or both, on Wire2 and on INT, as pin-assignment.md gives it.
// A contact on the bench is a wire from GND to its pin. A test without an answer from either
// MCP23008 skips. The driver publishes into the firmware's events, and the firmware's device
// monitor watches it. Only this program reads them.

#include <Arduino.h>
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/contacts.h"
#include "io/port-expander.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint32_t IDLE_QUICK_MS = 2000;
constexpr uint32_t IDLE_SOAK_MS = 60000;
constexpr uint32_t TAPS = 10;
constexpr uint32_t AFTER_MS = 2000;   // the wait for an extra event after the last step
constexpr uint32_t STEP_TIMEOUT_MS = 120000;
constexpr uint32_t HELD_MS = 50;   // inputs: a closure a person holds lasts this long at least
// bus-lost: the monitor's 100 ms check and the driver tick's 100 ms read
constexpr uint32_t FAULT_SLACK_MS = 500;
constexpr uint32_t LIMIT_S = 5;
constexpr uint32_t IDLE_SOAK_LIMIT_S = 70;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr size_t TEXT = 96;

using test::contacts;
using test::expander;
static bool watched = false;

// Begins the driver, which works once after the start, and skips or fails the test where that
// cannot work.
static bool ready() {
    if (!contacts.begin()) {
        test::fail("begin() false", "true");
        return false;
    }
    if (contacts.fitted() == 0) {
        test::skip("no MCP23008 answers at 0x20 or 0x21 on Wire2");
        return false;
    }
    return true;
}

// Waits up to ms for the next CONTACT_CLOSED, and gets whether it came.
static bool nextClosed(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && e.type == DriverEventType::CONTACT_CLOSED) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Gets whether an event is the device monitor's report about the contacts.
static bool isContactsFault(const DriverEvent& e) {
    return (e.type == DriverEventType::DEVICE_FAILED ||
            e.type == DriverEventType::DEVICE_RECOVERED) &&
           faultDevice(e.source) == Device::CONTACTS;
}

// Waits up to ms for the monitor's next event about the contacts, and gets whether it came.
static bool nextFault(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && isContactsFault(e)) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Empties the firmware's events.
static void drain() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
}

// Skips the test while a contact is closed.
static bool allOpen() {
    if (contacts.closed() != 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "contacts 0x%04x closed at the start",
                 unsigned(contacts.closed()));
        test::skip(text);
        return false;
    }
    return true;
}

static void testIdle() {
    if (!ready() || !allOpen()) {
        return;
    }
    drain();
    DriverEvent e;
    if (nextClosed(e, test::durationMs(IDLE_QUICK_MS, IDLE_SOAK_MS))) {
        char text[TEXT];
        snprintf(text, sizeof text, "CONTACT_CLOSED from %u", e.source);
        test::fail(text, "none");
        return;
    }
    const Fault f = contacts.failed();
    if (contacts.closed() != 0 || f.parts != 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "closed 0x%04x, failed parts %u", unsigned(contacts.closed()),
                 unsigned(f.parts));
        test::fail(text, "nothing closed, no failed part");
        return;
    }
    test::pass();
}

static void testInputs() {
    if (!ready() || !allOpen()) {
        return;
    }
    char text[TEXT];
    for (uint8_t i = 0; i < io::PortExpander::PINS; ++i) {
        const uint16_t bit = uint16_t(1u << i);
        if ((contacts.pins() & bit) == 0 || !expander.fittedFor(bit)) {
            continue;
        }
        drain();
        snprintf(text, sizeof text, "touch E-%u with the GND wire for a moment", i + 1);
        test::step(text);
        DriverEvent e;
        if (!nextClosed(e, STEP_TIMEOUT_MS) || e.source != i) {
            snprintf(text, sizeof text, "no CONTACT_CLOSED from %u", i);
            test::fail(text, "one with the pin as its source");
            return;
        }
        // A closure a person makes lasts longer than the read that reported it.
        const uint16_t closedAfter = contacts.closed();
        const uint32_t t0 = millis();
        while (contacts.closed() != 0 && millis() - t0 < STEP_TIMEOUT_MS) {
            delay(1);
        }
        const uint32_t heldMs = millis() - t0;
        if (heldMs >= HELD_MS && (closedAfter & bit) == 0) {
            snprintf(text, sizeof text, "closed() 0x%04x right after the event",
                     unsigned(closedAfter));
            test::fail(text, "the pin's bit set while closed");
            return;
        }
        if (nextClosed(e, AFTER_MS)) {
            snprintf(text, sizeof text, "a second CONTACT_CLOSED from %u", e.source);
            test::fail(text, "one per closure");
            return;
        }
        Serial.printf("E-%u: closed for about %lu ms\n", i + 1, heldMs);
    }
    test::pass();
}

static void testBounce() {
    if (!ready() || !allOpen()) {
        return;
    }
    drain();
    // The first contact a chip reads: E-1, or E-11 on the second board alone.
    uint8_t pin = 1;
    while ((contacts.fitted() & io::PortExpander::maskOf(pin)) == 0) {
        ++pin;
    }
    char text[TEXT];
    snprintf(text, sizeof text,
             "tap E-%u with the GND wire %lu times, some slowly, some as fast as possible", pin,
             TAPS);
    test::step(text);
    DriverEvent e;
    for (uint32_t i = 0; i < TAPS; ++i) {
        if (!nextClosed(e, STEP_TIMEOUT_MS)) {
            snprintf(text, sizeof text, "%lu CONTACT_CLOSED", i);
            char wanted[TEXT];
            snprintf(wanted, sizeof wanted, "%lu", TAPS);
            test::fail(text, wanted);
            return;
        }
        Serial.printf("tap %lu at %lu us\n", i + 1, e.time);
    }
    if (nextClosed(e, AFTER_MS)) {
        snprintf(text, sizeof text, "a CONTACT_CLOSED after the %lu taps", TAPS);
        test::fail(text, "none");
        return;
    }
    test::pass();
}

static void testBusLost() {
    if (!ready()) {
        return;
    }
    if (!watched) {
        watched = deviceMonitor.watch(Device::CONTACTS, contacts);
        if (!watched) {
            test::fail("the monitor refused the driver", "taken");
            return;
        }
    }
    char text[TEXT];
    snprintf(text, sizeof text, "hold SDA at GND with a wire for 2 s, then let go");
    test::step(text);
    DriverEvent e;
    if (!nextFault(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::DEVICE_FAILED) {
        test::fail("no DEVICE_FAILED", "DEVICE_FAILED");
        return;
    }
    const uint8_t chip = expander.fitted(0) ? 0 : 1;
    const uint32_t sinceReadMs = (e.time - expander.lastReadUs(chip)) / 1000;
    if (payload<DriverEventType::DEVICE_FAILED>(e) == 0 || faultPart(e.source) != 0 ||
        sinceReadMs < ContactDriver::FAIL_MS ||
        sinceReadMs > ContactDriver::FAIL_MS + FAULT_SLACK_MS) {
        snprintf(text, sizeof text, "part %u, code 0x%08lx, %lu ms after the last read",
                 faultPart(e.source), payload<DriverEventType::DEVICE_FAILED>(e), sinceReadMs);
        test::fail(text, "part 0 with error flags, 1000 to 1500 ms after the last read");
        return;
    }
    if (!nextFault(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::DEVICE_RECOVERED) {
        test::fail("no DEVICE_RECOVERED", "DEVICE_RECOVERED once SDA is free");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"contacts.idle", RunsOn::TEENSY, LIMIT_S, IDLE_SOAK_LIMIT_S, testIdle, nullptr},
    {"contacts.inputs", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testInputs, nullptr},
    {"contacts.bounce", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testBounce, nullptr},
    {"contacts.bus-lost", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testBusLost, nullptr},
};

extern const Program CONTACTS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
