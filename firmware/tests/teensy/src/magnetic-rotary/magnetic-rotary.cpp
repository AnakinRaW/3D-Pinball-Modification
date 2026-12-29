// Tests on the Teensy whether the magnetic rotary sensor driver reads the AS5600 and reports the
// rod's turns.
//
//   reads      with the sensor and the magnet in place, the driver begins and reads it without a
//              fault, and the resting rod gives no event (skipped without the sensor or the
//              magnet)
//   magnet     the magnet sits in the sensor's range: detected, neither too weak nor too strong
//              (a person sets the magnet)
//   turns      three turns clockwise and three back move position() by three turns each way (a
//              person turns the rod at the bench)
//   rocking    once the rod rests, rocking the sea lion within its play gives the rotating sea
//              lion component no shot, and half a turn gives one (a person at the bench)
//   unplugged  the sensor's cable pulled and plugged back: the sensor is reported failed with error
//              flags, and recovered (a person at the bench)
//   missing-at-start  the sensor answers, then the Teensy restarts with the cable pulled:
//              begin() is false, and the sensor counts as failed at once and is reported at the
//              device monitor's first check (a person at the bench)
//
// Wiring: the Grove AS5600 on Wire2, as pin-assignment.md gives it, with the magnet on the rod in
// front of it. The driver and the device monitor publish into the firmware's queue events, which
// only this program reads.

#include <Arduino.h>
#include "core/clock.h"
#include "core/device-monitor.h"
#include "components/rotating-sea-lion.h"
#include "core/event-queue.h"
#include "drivers/magnetic-rotary.h"
#include "test-drivers.h"
#include "test-harness.h"

using Rotary = MagneticRotaryDriver;

constexpr uint32_t READS_MS = 2000;   // four hundred reads
constexpr int32_t TURNS = 3;
/// how far from a whole turn a person stops the rod, an estimate
constexpr int32_t STOP_STEPS = Rotary::STEPS / 8;
constexpr uint32_t ROCK_MS = 10000;
/// rocking: no event for this long counts as a rest before the rocking
constexpr uint32_t QUIET_MS = 1000;
constexpr int32_t DEGREES_PER_TURN = 360;
constexpr uint32_t STEP_TIMEOUT_MS = 60000;
/// a person answers in their own time, and an hour stands for that
constexpr uint32_t ANSWER_MS = 3600000;
constexpr uint32_t US_PER_MS = 1000;
/// missing-at-start: two of the device monitor's checks, so the first has run
constexpr uint32_t MONITOR_MS = 2 * DeviceMonitor::CHECK_US / US_PER_MS;
constexpr uint32_t EVENTS = 64;
constexpr uint32_t READS_LIMIT_S = 10;
constexpr uint32_t BENCH_LIMIT_S = 150;

using test::rotary;
static bool begun = false;
static DriverEvent taken[EVENTS];

// Begins the rotary driver once after the start, and skips the test where the sensor does not
// answer.
static bool ready() {
    if (!begun) {
        begun = rotary.begin();
        if (!begun) {
            test::skip("the sensor does not answer");
        }
    }
    return begun;
}

static void describe(char* out, size_t size, const MagnetState& m) {
    snprintf(out, size, "magnet %d, weak %d, strong %d, gain %u", m.detected, m.tooWeak,
             m.tooStrong, m.agc);
}

// Gets true once the driver is begun with the magnet in front of the sensor. The driver reads the
// magnet once in begin(), so without it the person is asked to set the magnet, and the Teensy
// restarts into the test's resume half.
static bool magnetReady() {
    if (!ready()) {
        return false;
    }
    if (rotary.magnet().detected) {
        return true;
    }
    test::step("set the magnet on the rod in front of the sensor");
    switch (test::ask("Is the magnet in front of the sensor?", ANSWER_MS)) {
    case test::Answer::YES:
        test::restart();
    case test::Answer::NO:
        test::skip("no magnet in front of the sensor");
        return false;
    default:
        test::skip("no answer");
        return false;
    }
}

// The resume half of magnetReady(): the driver begins again, now with the magnet set in place.
static bool magnetSeen() {
    if (!ready()) {
        return false;
    }
    const MagnetState m = rotary.magnet();
    if (!m.detected) {
        char seen[64];
        describe(seen, sizeof seen, m);
        test::fail(seen, "the magnet seen, closer to the sensor");
        return false;
    }
    return true;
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

static void testReads() {
    if (!ready()) {
        return;
    }
    // Without a magnet the driver reports nothing, so a resting rod would pass unseen.
    if (!rotary.magnet().detected) {
        test::skip("no magnet in front of the sensor");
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

static void checkMagnet() {
    const MagnetState m = rotary.magnet();
    char seen[64];
    describe(seen, sizeof seen, m);
    Serial.printf("%s\n", seen);
    if (m.tooWeak || m.tooStrong) {
        test::fail(seen, "neither too weak nor too strong");
        return;
    }
    test::pass();
}

static void testMagnet() {
    if (magnetReady()) {
        checkMagnet();
    }
}

static void resumeMagnet() {
    if (magnetSeen()) {
        checkMagnet();
    }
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

static void checkTurns() {
    char seen[64];
    char wanted[64];
    char text[96];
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

static void testTurns() {
    if (magnetReady()) {
        checkTurns();
    }
}

static void resumeTurns() {
    if (magnetSeen()) {
        checkTurns();
    }
}

// Waits until the rod has given no event for QUIET_MS, so that a movement left from the test
// before, or a hand still on the sea lion, does not count as rocking.
static bool settled() {
    test::step("let go of the sea lion and leave it still");
    const uint32_t t0 = millis();
    DriverEvent e;
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        if (!nextEvent(e, QUIET_MS)) {
            return true;
        }
    }
    return false;
}

// Hands the driver's next event to the sea lion component, and gets whether it made a shot and
// that shot's angle.
static bool shotOf(RotatingSeaLion& lion, const DriverEvent& e, int32_t& degrees) {
    PinballEvents out;
    lion.translate(e, out);
    if (out.count == 0) {
        return false;
    }
    degrees = int32_t(payload<EventType::SEA_LION_SHOT>(out.events[0]));
    return true;
}

static void checkRocking() {
    char seen[64];
    char text[96];
    events.read(taken, EVENTS);
    if (!settled()) {
        test::fail("the rod kept moving", "a rest before the rocking");
        return;
    }
    RotatingSeaLion lion;
    lion.begin(rotary.position());
    const int32_t start = rotary.position();
    snprintf(text, sizeof text,
             "rock the sea lion back and forth within the rod's play for %lu s without turning it",
             ROCK_MS / 1000);
    test::step(text);
    // The rocking may move the reading and give events. It must not give a shot.
    int32_t farthest = 0;
    uint32_t rests = 0;
    DriverEvent e;
    int32_t degrees = 0;
    const uint32_t t0 = millis();
    while (millis() - t0 < ROCK_MS) {
        if (!nextEvent(e, ROCK_MS - (millis() - t0))) {
            break;
        }
        if (e.type == DriverEventType::ROTOR_STOPPED) {
            const int32_t off = int32_t(payload<DriverEventType::ROTOR_STOPPED>(e)) - start;
            farthest = max(farthest, off < 0 ? -off : off);
            rests = rests + 1;
        }
        if (shotOf(lion, e, degrees)) {
            snprintf(seen, sizeof seen, "a shot of %ld degrees while rocking", long(degrees));
            test::fail(seen, "no shot");
            return;
        }
    }
    Serial.printf("rocking: %lu rests, the farthest %.1f degrees from the rest before\n", rests,
                  double(farthest) * DEGREES_PER_TURN / Rotary::STEPS);
    test::step("turn the sea lion by about half a turn, then let it rest");
    const uint32_t t1 = millis();
    while (millis() - t1 < STEP_TIMEOUT_MS) {
        if (!nextEvent(e, STEP_TIMEOUT_MS)) {
            break;
        }
        if (shotOf(lion, e, degrees)) {
            Serial.printf("the turn: a shot of %ld degrees\n", long(degrees));
            test::pass();
            return;
        }
    }
    test::fail("no shot", "a shot of about 180 degrees");
}

static void testRocking() {
    if (magnetReady()) {
        checkRocking();
    }
}

static void resumeRocking() {
    if (magnetSeen()) {
        checkRocking();
    }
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
    if (test::ask("Is the sensor's cable pulled?", ANSWER_MS) != test::Answer::YES) {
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
    {"magnetic-rotary.magnet", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMagnet,
     resumeMagnet},
    {"magnetic-rotary.turns", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testTurns, resumeTurns},
    {"magnetic-rotary.rocking", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testRocking,
     resumeRocking},
    {"magnetic-rotary.unplugged", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testUnplugged,
     nullptr},
    {"magnetic-rotary.missing-at-start", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testMissing,
     resumeMissing},
};

extern const Program MAGNETIC_ROTARY = {TESTS, sizeof TESTS / sizeof TESTS[0]};
