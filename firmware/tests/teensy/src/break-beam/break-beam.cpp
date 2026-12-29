// Tests on the Teensy whether the break beam driver reports the balls a person passes through the
// beam and a ball held in it, as the IR driver reads the beam on the small bench.
//
//   pass    ten passes of a ball give ten BALL_DRAINED (asks at the bench)
//   failed  a ball held in the beam is reported failed after 5 s, and recovered once it is out
//           (asks at the bench)
//
// Wiring: the small bench of the IR driver's tests. The beam's receiver sits on pin 15 or on pin 16
// with 4.7 kOhm to GND, which the Teensy's ADC reads as input 0 or 1, and its emitter
// through 220 Ohm on the LED switch. Both take their supply from the Teensy's 3V3 pin alone. The
// emitter pulses in infrared while a test runs.
//
// The first test that runs measures the beam: clear, with a ball in it and clear again, as a
// person sets it up. The input whose value falls with the ball is the beam, and its two values
// become its build values. An IR driver with that entry naming the drain then carries the break
// beam driver. Both are made here, since the shared ones read the converters. The firmware's device
// monitor watches the break beam driver, and both drivers publish into the firmware's event queue.

#include <Arduino.h>
#include <math.h>
#include <new>
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/break-beam.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t INPUTS = IrPhases::ADC_INPUTS;   // the small bench's two inputs
constexpr float MIN_CLEAR_STEPS = 20.0f;   // a lit receiver reads at least this over the dark
constexpr float BALL_SHARE = 0.5f;         // a ball in the beam takes it under this share of clear
constexpr float BACK_SHARE = 0.8f;         // a ball taken out brings it back over this share
constexpr float STABLE_STEPS = 2.0f;       // two surveys this close agree
constexpr uint32_t PASSES = 10;
constexpr uint32_t AFTER_MS = 2000;   // pass: the wait for an extra event after the last pass
constexpr uint32_t STEP_TIMEOUT_MS = 120000;
// failed: the monitor's 100 ms check and a ball that flickers as it settles in the beam
constexpr uint32_t FAULT_SLACK_MS = 1000;
constexpr uint32_t HOLD_S = 6;   // failed: longer than BreakBeamDriver::FAIL_MS
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr float HUNDREDTHS = 100.0f;
constexpr size_t TEXT = 96;

// TODO(IR board): read the beam through the converters, since IrReader::TEENSY_ADC goes.
static IrPhases smallPhases(IrReader::TEENSY_ADC);

// The drivers are made once they are needed, since a driver begins once and the surveyor has to
// give the phases back before the beam's driver takes them.
alignas(IrSensing) EXTMEM static uint8_t surveyorRoom[sizeof(IrSensing)];
alignas(IrSensing) EXTMEM static uint8_t sensingRoom[sizeof(IrSensing)];
alignas(BreakBeamDriver) EXTMEM static uint8_t beamRoom[sizeof(BreakBeamDriver)];
static BreakBeamDriver* beam = nullptr;
static bool measured = false;   // the first test measured the beam, whatever came of it
static bool watched = false;
static char seen[TEXT];
static char wanted[TEXT];

static long hundredths(float value) {
    return lroundf(value * HUNDREDTHS);
}

// Surveys both inputs, and fails the test where no readings arrive.
static bool surveyBoth(IrSensing& driver, float (&means)[INPUTS]) {
    IrSurvey all[IrSensing::CHANNELS];
    if (!driver.survey(all)) {
        test::fail("survey() false", "the readings arrive");
        return false;
    }
    for (uint8_t i = 0; i < INPUTS; ++i) {
        means[i] = all[i].mean;
    }
    return true;
}

// Surveys until one input has fallen under BALL_SHARE of its clear value in two surveys that agree,
// and gets that input. Fails the test where that does not happen in time.
static bool findBall(IrSensing& driver, const float (&clear)[INPUTS], uint8_t& input, float& ball) {
    float before[INPUTS] = {-1.0f, -1.0f};
    float means[INPUTS] = {};
    const uint32_t t0 = millis();
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        if (!surveyBoth(driver, means)) {
            return false;
        }
        for (uint8_t i = 0; i < INPUTS; ++i) {
            const bool fallen = clear[i] >= MIN_CLEAR_STEPS && means[i] <= clear[i] * BALL_SHARE;
            if (fallen && fabsf(means[i] - before[i]) <= STABLE_STEPS) {
                input = i;
                ball = means[i];
                return true;
            }
            before[i] = fallen ? means[i] : -1.0f;
        }
    }
    snprintf(seen, sizeof seen, "clear %ld and %ld, with the ball %ld and %ld hundredths",
             hundredths(clear[0]), hundredths(clear[1]), hundredths(means[0]),
             hundredths(means[1]));
    test::fail(seen, "the beam's input under half its clear value");
    return false;
}

// Surveys until the input is back over BACK_SHARE of its clear value, and fails the test otherwise.
static bool waitClear(IrSensing& driver, uint8_t input, float clear) {
    const uint32_t t0 = millis();
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        float means[INPUTS];
        if (!surveyBoth(driver, means)) {
            return false;
        }
        if (means[input] >= clear * BACK_SHARE) {
            return true;
        }
    }
    test::fail("the beam stays dark", "its value back near clear once the ball is out");
    return false;
}

// Measures the beam once, then begins an IR driver with its build values and the break beam
// driver on it. Fails the test where a step fails, and skips it where an earlier test failed.
static bool ready() {
    if (measured) {
        if (beam == nullptr) {
            test::skip("the beam was not measured, so the program needs a restart");
        }
        return beam != nullptr;
    }
    measured = true;
    IrSensing& surveyor = *new (surveyorRoom) IrSensing(smallPhases, events);
    const IrChannelEntry blank[INPUTS] = {{0, 0, 0, 0, IrSensor::NONE, false},
                                          {1, 0, 0, 1, IrSensor::NONE, false}};
    surveyor.configure(blank, INPUTS);
    if (!surveyor.begin()) {
        test::fail("the surveyor's begin() false", "true");
        return false;
    }
    test::step("leave the beam clear, with no ball in the gate");
    float clear[INPUTS];
    if (!surveyBoth(surveyor, clear)) {
        return false;
    }
    if (clear[0] < MIN_CLEAR_STEPS && clear[1] < MIN_CLEAR_STEPS) {
        snprintf(seen, sizeof seen, "%ld and %ld hundredths of a step", hundredths(clear[0]),
                 hundredths(clear[1]));
        snprintf(wanted, sizeof wanted, "one input at %ld at least", hundredths(MIN_CLEAR_STEPS));
        test::fail(seen, wanted);
        return false;
    }
    test::step("put a ball into the beam and leave it there");
    uint8_t input = 0;
    float ball = 0.0f;
    if (!findBall(surveyor, clear, input, ball)) {
        return false;
    }
    test::step("take the ball out of the beam");
    if (!waitClear(surveyor, input, clear[input])) {
        return false;
    }
    Serial.printf("beam on input %u: clear %ld, ball %ld hundredths of a step\n", input,
                  hundredths(clear[input]), hundredths(ball));
    smallPhases.end();
    IrSensing& sensing = *new (sensingRoom) IrSensing(smallPhases, events);
    const IrChannelEntry entry = {
        input, uint16_t(lroundf(clear[input])), uint16_t(lroundf(ball)), 0, IrSensor::DRAIN, true};
    sensing.configure(&entry, 1);
    if (!sensing.begin()) {
        test::fail("the IR driver's begin() false", "true");
        return false;
    }
    BreakBeamDriver* made = new (beamRoom) BreakBeamDriver(events, sensing);
    if (!made->begin()) {
        test::fail("begin() false", "true");
        return false;
    }
    beam = made;
    return true;
}

// Waits up to ms for the next BALL_DRAINED, and gets whether it came.
static bool nextBall(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && e.type == DriverEventType::BALL_DRAINED) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Gets whether an event is the device monitor's report about the break beam.
static bool isBeamFault(const DriverEvent& e) {
    const bool fault =
        e.type == DriverEventType::DEVICE_FAILED || e.type == DriverEventType::DEVICE_RECOVERED;
    return fault && faultDevice(e.source) == Device::BREAK_BEAM;
}

// Waits up to ms for the monitor's next event about the break beam, and gets whether it came.
static bool nextFault(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && isBeamFault(e)) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Empties the event queue, and fails the test where the beam is not clear.
static bool startClear() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
    if (beam->blocked()) {
        test::fail("blocked() true with the beam clear", "false");
        return false;
    }
    return true;
}

static void testPass() {
    if (!ready() || !startClear()) {
        return;
    }
    snprintf(seen, sizeof seen, "pass a ball through the beam %lu times, some slowly, some fast",
             PASSES);
    test::step(seen);
    DriverEvent e;
    for (uint32_t i = 0; i < PASSES; ++i) {
        if (!nextBall(e, STEP_TIMEOUT_MS)) {
            snprintf(seen, sizeof seen, "%lu BALL_DRAINED", i);
            snprintf(wanted, sizeof wanted, "%lu", PASSES);
            test::fail(seen, wanted);
            return;
        }
        Serial.printf("pass %lu at %lu us\n", i + 1, e.time);
    }
    if (nextBall(e, AFTER_MS)) {
        snprintf(seen, sizeof seen, "a BALL_DRAINED after the %lu passes", PASSES);
        test::fail(seen, "none");
        return;
    }
    if (beam->blocked()) {
        test::fail("blocked() true with the ball out", "false");
        return;
    }
    test::pass();
}

static void testFailed() {
    if (!ready()) {
        return;
    }
    if (!watched) {
        watched = deviceMonitor.watch(Device::BREAK_BEAM, *beam);
        if (!watched) {
            test::fail("the monitor refused the driver", "taken");
            return;
        }
    }
    if (!startClear()) {
        return;
    }
    snprintf(seen, sizeof seen, "hold a ball in the beam for %lu s, then take it out", HOLD_S);
    test::step(seen);
    DriverEvent e;
    if (!nextBall(e, STEP_TIMEOUT_MS)) {
        test::fail("no BALL_DRAINED", "one as the ball breaks the beam");
        return;
    }
    const uint32_t brokeUs = e.time;
    if (!nextFault(e, BreakBeamDriver::FAIL_MS + FAULT_SLACK_MS) ||
        e.type != DriverEventType::DEVICE_FAILED) {
        test::fail("no DEVICE_FAILED", "DEVICE_FAILED");
        return;
    }
    const uint32_t afterMs = (e.time - brokeUs) / 1000;
    if (afterMs < BreakBeamDriver::FAIL_MS || afterMs > BreakBeamDriver::FAIL_MS + FAULT_SLACK_MS) {
        snprintf(seen, sizeof seen, "DEVICE_FAILED %lu ms after the break", afterMs);
        snprintf(wanted, sizeof wanted, "%lu to %lu ms", BreakBeamDriver::FAIL_MS,
                 BreakBeamDriver::FAIL_MS + FAULT_SLACK_MS);
        test::fail(seen, wanted);
        return;
    }
    if (!nextFault(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::DEVICE_RECOVERED) {
        test::fail("no DEVICE_RECOVERED", "DEVICE_RECOVERED once the ball is out");
        return;
    }
    if (beam->blocked()) {
        test::fail("blocked() true after DEVICE_RECOVERED", "false");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"break-beam.pass", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testPass, nullptr},
    {"break-beam.failed", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testFailed, nullptr},
};

extern const Program BREAK_BEAM = {TESTS, sizeof TESTS / sizeof TESTS[0]};
