// Tests on the Teensy whether the magnetic rotary sensor driver reads the AS5600 and reports the
// rod's turns.
//
//   reads      with the sensor and the magnet in place, the driver begins and reads it without a
//              fault, and the resting rod gives no event
//   magnet     the magnet sits at the right gap: detected, neither too weak nor too strong, the
//              gain in the middle half of its range
//   turns      three turns clockwise and three back move position() by three turns each way (a
//              person turns the rod at the bench)
//   dead-band  rocking the sea lion within the rod's play gives no event, and a turn of a few
//              degrees gives ROTOR_MOVED and one ROTOR_STOPPED at the rest (a person at the
//              bench)
//   unplugged  the sensor's cable pulled and plugged back: the sensor is reported failed with error
//              flags, and recovered (a person at the bench)
//   missing-at-start  the sensor answers, then the Teensy restarts with the cable pulled:
//              begin() is false, and the sensor counts as failed at once and is reported at the
//              device monitor's first check (a person at the bench)
//
// Wiring: the Grove AS5600 on Wire, as pin-assignment.md gives it, with the magnet on the rod in
// front of it. The driver and the device monitor publish into the firmware's queue events, which
// only this program reads.

#include <Arduino.h>
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/magnetic-rotary.h"
#include "test-drivers.h"
#include "test-harness.h"

using Rotary = MagneticRotaryDriver;

constexpr uint32_t READS_MS = 2000;   // four hundred reads
/// AS5600 datasheet, AGC register: the gain runs from 0 to 128 in the 3.3 V mode, and its middle
/// half lies from 32 to 96
constexpr uint8_t GAIN_LOW = 32;
constexpr uint8_t GAIN_HIGH = 96;
constexpr int32_t TURNS = 3;
/// how far from a whole turn a person stops the rod, an estimate
constexpr int32_t STOP_STEPS = Rotary::STEPS / 8;
constexpr uint32_t ROCK_MS = 10000;
constexpr uint32_t QUIET_MS = 1000;   // dead-band: no event after the rest
constexpr uint32_t STEP_TIMEOUT_MS = 60000;
constexpr uint32_t US_PER_MS = 1000;
/// missing-at-start: two of the device monitor's checks, so the first has run
constexpr uint32_t MONITOR_MS = 2 * DeviceMonitor::CHECK_US / US_PER_MS;
constexpr uint32_t EVENTS = 64;
constexpr uint32_t READS_LIMIT_S = 10;
constexpr uint32_t BENCH_LIMIT_S = 150;

using test::rotary;
static bool begun = false;
static DriverEvent taken[EVENTS];

// Begins the rotary driver once after the start.
static bool ready() {
    if (!begun) {
        begun = rotary.begin();
        if (!begun) {
            test::fail("begin() false", "true with the sensor connected");
        }
    }
    return begun;
}

// Waits for the next event of the driver and gets it.
static bool nextEvent(DriverEvent& e, uint32_t timeoutMs) {
    const uint32_t t0 = millis();
    while (millis() - t0 < timeoutMs) {
        if (events.read(&e, 1) == 1) {
            return true;
        }
        delay(1);
    }
    return false;
}

static const char* nameOf(DriverEventType t) {
    switch (t) {
    case DriverEventType::ROTOR_MOVED:
        return "ROTOR_MOVED";
    case DriverEventType::ROTOR_STOPPED:
        return "ROTOR_STOPPED";
    default:
        return "another event";
    }
}

static void testReads() {
    if (!ready()) {
        return;
    }
    // Without a magnet the driver reports nothing, so a resting rod would pass unseen.
    if (!rotary.magnet().detected) {
        test::fail("no magnet seen", "the magnet in front of the sensor");
        return;
    }
    events.read(taken, EVENTS);
    const int32_t start = rotary.position();
    delay(READS_MS);
    const Fault f = rotary.failed();
    const uint32_t n = events.read(taken, EVENTS);
    const int32_t moved = rotary.position() - start;
    Serial.printf("failed parts %u, code 0x%lx, %lu events, moved %ld steps\n", f.parts, f.code, n,
                  long(moved));
    if (f.parts != 0) {
        test::fail("the sensor reported failed", "no failed part");
        return;
    }
    if (n != 0 || moved >= Rotary::DEAD_STEPS || moved <= -Rotary::DEAD_STEPS) {
        test::fail("a movement", "none, nobody turns the rod");
        return;
    }
    test::pass();
}

static void testMagnet() {
    if (!ready()) {
        return;
    }
    const MagnetState m = rotary.magnet();
    Serial.printf("magnet %d, too weak %d, too strong %d, gain %u\n", m.detected, m.tooWeak,
                  m.tooStrong, m.agc);
    if (!m.detected || m.tooWeak || m.tooStrong || m.agc < GAIN_LOW || m.agc > GAIN_HIGH) {
        char seen[64];
        char wanted[64];
        snprintf(seen, sizeof seen, "magnet %d, weak %d, strong %d, gain %u", m.detected, m.tooWeak,
                 m.tooStrong, m.agc);
        snprintf(wanted, sizeof wanted, "a magnet, gain %u to %u", GAIN_LOW, GAIN_HIGH);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// Waits for a ROTOR_STOPPED within STOP_STEPS of @p target, and gets the last position seen.
static bool restAt(int32_t target, int32_t& last) {
    const uint32_t t0 = millis();
    DriverEvent e;
    last = rotary.position();
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        if (!nextEvent(e, STEP_TIMEOUT_MS)) {
            return false;
        }
        if (e.type != DriverEventType::ROTOR_STOPPED) {
            continue;
        }
        last = int32_t(payload<DriverEventType::ROTOR_STOPPED>(e));
        const int32_t off = last - target;
        if (off < STOP_STEPS && off > -STOP_STEPS) {
            return true;
        }
    }
    return false;
}

static void testTurns() {
    char seen[64];
    char wanted[64];
    char text[96];
    if (!ready()) {
        return;
    }
    events.read(taken, EVENTS);
    const int32_t start = rotary.position();
    const int32_t targets[] = {start + TURNS * Rotary::STEPS, start};
    const char* const ways[] = {"clockwise, seen from above", "back, counterclockwise"};
    for (uint32_t i = 0; i < sizeof targets / sizeof targets[0]; ++i) {
        snprintf(text, sizeof text, "turn the rod %ld whole turns %s, then let it rest",
                 long(TURNS), ways[i]);
        test::step(text);
        int32_t last = 0;
        if (!restAt(targets[i], last)) {
            snprintf(seen, sizeof seen, "%s: the rod rests at %ld", ways[i], long(last - start));
            snprintf(wanted, sizeof wanted, "%ld within %ld steps", long(targets[i] - start),
                     long(STOP_STEPS));
            test::fail(seen, wanted);
            return;
        }
        Serial.printf("%s: the rod rests at %ld\n", ways[i], long(last - start));
    }
    test::pass();
}

static void testDeadBand() {
    char seen[64];
    char text[96];
    if (!ready()) {
        return;
    }
    events.read(taken, EVENTS);
    snprintf(text, sizeof text,
             "rock the sea lion back and forth within the rod's play for %lu s without turning it",
             ROCK_MS / 1000);
    test::step(text);
    DriverEvent e;
    if (nextEvent(e, ROCK_MS)) {
        snprintf(seen, sizeof seen, "%s while rocking", nameOf(e.type));
        test::fail(seen, "no event");
        return;
    }
    test::step("turn the sea lion by a few degrees, then let it rest");
    if (!nextEvent(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::ROTOR_MOVED) {
        test::fail("no ROTOR_MOVED", "ROTOR_MOVED");
        return;
    }
    do {
        if (!nextEvent(e, STEP_TIMEOUT_MS)) {
            test::fail("no ROTOR_STOPPED", "ROTOR_STOPPED");
            return;
        }
    } while (e.type == DriverEventType::ROTOR_MOVED);
    if (e.type != DriverEventType::ROTOR_STOPPED) {
        test::fail(nameOf(e.type), "ROTOR_STOPPED");
        return;
    }
    const int32_t rest = int32_t(payload<DriverEventType::ROTOR_STOPPED>(e));
    DriverEvent after;
    if (nextEvent(after, QUIET_MS)) {
        snprintf(seen, sizeof seen, "%s after ROTOR_STOPPED", nameOf(after.type));
        test::fail(seen, "no further event");
        return;
    }
    const int32_t off = rotary.position() - rest;
    Serial.printf("ROTOR_STOPPED at %ld, position() %ld\n", long(rest), long(rotary.position()));
    if (off >= Rotary::DEAD_STEPS || off <= -Rotary::DEAD_STEPS) {
        snprintf(seen, sizeof seen, "position() %ld steps from the rest", long(off));
        test::fail(seen, "within DEAD_STEPS");
        return;
    }
    test::pass();
}

// ---- unplugged and missing-at-start

// Waits for the device monitor's next event about the rotary sensor.
static bool nextFault(DriverEvent& e, uint32_t timeoutMs) {
    const uint32_t t0 = millis();
    while (millis() - t0 < timeoutMs) {
        if (events.read(&e, 1) == 1 &&
            (e.type == DriverEventType::DEVICE_FAILED ||
             e.type == DriverEventType::DEVICE_RECOVERED) &&
            faultDevice(e.source) == Device::ROTARY_SENSOR) {
            return true;
        }
        delay(1);
    }
    return false;
}

static void testUnplugged() {
    if (!ready()) {
        return;
    }
    if (!deviceMonitor.watch(Device::ROTARY_SENSOR, rotary)) {
        test::fail("the monitor refused the sensor", "taken");
        return;
    }
    test::step("pull the sensor's cable for a few seconds, then plug it back in");
    DriverEvent e;
    if (!nextFault(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::DEVICE_FAILED) {
        test::fail("no DEVICE_FAILED for the rotary sensor", "DEVICE_FAILED");
        return;
    }
    const uint32_t code = payload<DriverEventType::DEVICE_FAILED>(e);
    Serial.printf("DEVICE_FAILED with the error flags 0x%lx\n", code);
    if (!nextFault(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::DEVICE_RECOVERED) {
        test::fail("no DEVICE_RECOVERED after the cable came back", "DEVICE_RECOVERED");
        return;
    }
    if (code == 0) {
        test::fail("DEVICE_FAILED with no error flags", "the flags of the failed read");
        return;
    }
    test::pass();
}

// The driver begins once after the start, so the test restarts the Teensy with the cable pulled.
static void testMissing() {
    // The sensor has to answer before the cable is pulled, or a Teensy without a sensor would pass.
    if (!ready()) {
        return;
    }
    test::step("pull the sensor's cable and leave it out");
    if (test::ask("Is the sensor's cable pulled?", STEP_TIMEOUT_MS) != test::Answer::YES) {
        test::fail("the cable not pulled", "pulled");
        return;
    }
    test::restart();
}

static void resumeMissing() {
    char seen[64];
    const bool begunOk = rotary.begin();
    const Fault f = rotary.failed();
    Serial.printf("begin() %d, failed parts %u, code 0x%lx\n", begunOk, f.parts, f.code);
    if (begunOk || f.parts != 1 || f.code == 0) {
        snprintf(seen, sizeof seen, "begin() %d, parts %u, code 0x%lx", begunOk, f.parts, f.code);
        test::fail(seen, "begin() false, part 0 with the error flags of the failed read");
        return;
    }
    if (!deviceMonitor.watch(Device::ROTARY_SENSOR, rotary)) {
        test::fail("the monitor refused the sensor", "taken");
        return;
    }
    DriverEvent e;
    const bool reported = nextFault(e, MONITOR_MS) && e.type == DriverEventType::DEVICE_FAILED;
    test::step("plug the sensor's cable back in");
    if (!reported) {
        test::fail("no DEVICE_FAILED at the monitor's first check", "DEVICE_FAILED");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"magnetic-rotary.reads", RunsOn::TEENSY, READS_LIMIT_S, READS_LIMIT_S, testReads, nullptr},
    {"magnetic-rotary.magnet", RunsOn::BENCH, READS_LIMIT_S, READS_LIMIT_S, testMagnet, nullptr},
    {"magnetic-rotary.turns", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testTurns, nullptr},
    {"magnetic-rotary.dead-band", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testDeadBand,
     nullptr},
    {"magnetic-rotary.unplugged", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testUnplugged,
     nullptr},
    {"magnetic-rotary.missing-at-start", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMissing,
     resumeMissing},
};

extern const Program MAGNETIC_ROTARY = {TESTS, sizeof TESTS / sizeof TESTS[0]};
