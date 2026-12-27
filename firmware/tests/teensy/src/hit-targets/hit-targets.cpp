// Tests on the Teensy whether the hit targets component reports a target whose contact a person
// holds closed, and no target while every contact is open. The test runs the main loop's part:
// it hands the component every event and calls its update() once per pass.
//
//   idle   with every contact open, no target fails
//   stuck  bell 1's contact held at GND for longer than 3 s reports the bell failed, and recovered
//          once the wire lets go (asks at the bench)
//
// Wiring: either port expander board, or both, on Wire2 and on INT, as pin-assignment.md gives it.
// Bell 1 sits on E-6, and on E-11 where the first MCP23008 does not answer. A contact on the bench
// is a wire from GND to its pin. A test without an answer from either MCP23008 skips. The contact
// driver publishes into the firmware's events, and the firmware's device monitor watches the
// component. Only this program reads them.

#include <Arduino.h>
#include "components/hit-targets.h"
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/contacts.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t E11_SOURCE = 10;   // contacts design: E-11's source
constexpr uint32_t IDLE_QUICK_MS = 2000;
constexpr uint32_t IDLE_SOAK_MS = 60000;
constexpr uint32_t STEP_TIMEOUT_MS = 120000;
constexpr uint32_t US_PER_MS = 1000;
// stuck: the monitor's 100 ms check and a pass of this loop
constexpr uint32_t FAULT_SLACK_MS = 200;
constexpr uint32_t LIMIT_S = 5;
constexpr uint32_t IDLE_SOAK_LIMIT_S = 70;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr size_t TEXT = 112;

using test::contacts;
using test::hitTargets;
static bool begun = false;
static uint8_t bell = 0;   // bell 1's part

// Begins the contact driver and lets the monitor watch the component, once after the start, and
// skips or fails the test where that cannot work.
static bool ready() {
    if (begun) {
        return true;
    }
    if (!contacts.begin()) {
        test::fail("the contact driver's begin() false", "true");
        return false;
    }
    if (contacts.fitted() == 0) {
        test::skip("no MCP23008 answers at 0x20 or 0x21 on Wire2");
        return false;
    }
    if (!hitTargets.fitted(EventType::BELL_HIT, 1)) {
        HitTargets::Settings s;
        s.targets[0] = {E11_SOURCE, EventType::BELL_HIT, 1};
        s.count = 1;
        hitTargets.configure(s);
    }
    while (hitTargets.target(bell).type != EventType::BELL_HIT) {
        ++bell;
    }
    if (!deviceMonitor.watch(Device::HIT_TARGETS, hitTargets)) {
        test::fail("the monitor refused the hit targets", "taken");
        return false;
    }
    begun = true;
    return true;
}

// Gets whether an event is the device monitor's report about the hit targets.
static bool isTargetFault(const DriverEvent& e) {
    return (e.type == DriverEventType::DEVICE_FAILED ||
            e.type == DriverEventType::DEVICE_RECOVERED) &&
           faultDevice(e.source) == Device::HIT_TARGETS;
}

// Runs passes of the main loop for up to ms, and gets whether the monitor reported a hit target
// in that time, which then stands in fault. A CONTACT_CLOSED from bell 1 sets closedUs.
static bool nextFault(DriverEvent& fault, uint32_t ms, uint32_t& closedUs) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        DriverEvent e;
        while (events.read(&e, 1) == 1) {
            if (isTargetFault(e)) {
                fault = e;
                return true;
            }
            if (e.type == DriverEventType::CONTACT_CLOSED &&
                e.source == hitTargets.target(bell).source) {
                closedUs = e.time;
            }
            PinballEvents out;
            hitTargets.translate(e, out);
        }
        PinballEvents out;
        hitTargets.update(nowUs(), out);
        delay(1);
    }
    return false;
}

static void testIdle() {
    if (!ready()) {
        return;
    }
    if (contacts.closed() != 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "contacts 0x%04x closed at the start",
                 unsigned(contacts.closed()));
        test::skip(text);
        return;
    }
    DriverEvent e;
    uint32_t closedUs = 0;
    if (nextFault(e, test::durationMs(IDLE_QUICK_MS, IDLE_SOAK_MS), closedUs)) {
        char text[TEXT];
        snprintf(text, sizeof text, "a fault event of part %u", faultPart(e.source));
        test::fail(text, "none");
        return;
    }
    if (hitTargets.failed().parts != 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "failed parts %u", unsigned(hitTargets.failed().parts));
        test::fail(text, "no failed part");
        return;
    }
    test::pass();
}

static void testStuck() {
    if (!ready()) {
        return;
    }
    char text[TEXT];
    snprintf(text, sizeof text, "hold E-%u at GND with the wire for 5 s, then let go",
             hitTargets.target(bell).source + 1);
    test::step(text);
    DriverEvent e;
    uint32_t closedUs = 0;
    if (!nextFault(e, STEP_TIMEOUT_MS, closedUs) || e.type != DriverEventType::DEVICE_FAILED) {
        test::fail("no DEVICE_FAILED", "DEVICE_FAILED");
        return;
    }
    const uint32_t heldMs = (e.time - closedUs) / US_PER_MS;
    if (faultPart(e.source) != bell || payload<DriverEventType::DEVICE_FAILED>(e) != 0 ||
        closedUs == 0 || heldMs < HitTargets::HOLD_MS ||
        heldMs > HitTargets::HOLD_MS + FAULT_SLACK_MS) {
        snprintf(text, sizeof text, "part %u, code %lu, %lu ms after the closure",
                 faultPart(e.source), payload<DriverEventType::DEVICE_FAILED>(e), heldMs);
        test::fail(text, "bell 1's part with code 0, 3000 to 3200 ms after the closure");
        return;
    }
    if (!nextFault(e, STEP_TIMEOUT_MS, closedUs) || e.type != DriverEventType::DEVICE_RECOVERED ||
        faultPart(e.source) != bell) {
        test::fail("no DEVICE_RECOVERED of bell 1", "DEVICE_RECOVERED once the wire lets go");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"hit-targets.idle", RunsOn::TEENSY, LIMIT_S, IDLE_SOAK_LIMIT_S, testIdle, nullptr},
    {"hit-targets.stuck", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testStuck, nullptr},
};

extern const Program HIT_TARGETS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
