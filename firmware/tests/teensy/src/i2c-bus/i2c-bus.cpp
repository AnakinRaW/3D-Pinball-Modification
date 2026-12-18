// Tests on the Teensy whether the I²C bus runs its transfers in turn and reports their errors, on
// Wire with the rotary sensor and on Wire2 with the display module's touch controller.
//
//   no-answer     a transfer to an empty address on Wire ends with the missing answer, and a read
//                 of the rotary sensor after it works
//   probe         the address alone gets an answer from the rotary sensor and none from an empty
//                 address on Wire
//   held-low      SDA held at GND makes the reads of the rotary sensor end with an error or wait,
//                 and the reads work again once SDA is free (a person holds the wire at the bench)
//   wire2-probe   the address alone gets an answer from the controller and none from an empty
//                 address
//   wire2-turns   two transfers to the controller, one requested every tick and one after each
//                 run of the first, each run once per request and without an error
//   wire2-repeat  requests during a run add exactly one run
//   wire2-wait-timeout  a wait the bus's interrupt never answers ends after WAIT_US, and the next
//                 read works
//   wire2-held-low  SCL held at GND ends the reads with the line held low as their error, and
//                 the reads work again once SCL is free (a person holds the wire at the bench)
//
// Wiring: the rotary sensor on Wire and the touch controller on Wire2 through the level converter,
// as pin-assignment.md gives them.

#include <Arduino.h>
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"
#include "test-harness.h"

constexpr uint8_t ROTARY_ADDRESS = 0x36;   // AS5600 datasheet: the slave address
/// No device on Wire answers there: the port expanders take 0x20 and 0x21, the AS5600 0x36.
constexpr uint8_t WIRE_EMPTY_ADDRESS = 0x37;
constexpr uint8_t RAW_ANGLE = 0x0C;   // AS5600 datasheet, register map: RAW ANGLE's high byte
constexpr uint8_t ANGLE_BYTES = 2;
constexpr uint8_t TOUCH_ADDRESS = 0x38;   // design.md: the CST026
constexpr uint8_t EMPTY_ADDRESS = 0x39;   // no device on Wire2 answers there
constexpr uint8_t TD_STATUS = 0x02;       // FT6x06 register map: the number of touches
constexpr uint8_t DEVICE_MODE = 0x00;     // FT6x06 register map: the first register
constexpr uint8_t TOUCH_BYTES = 5;
/// RM LPI2C, MSR: NDF, no acknowledge
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t TURNS_QUICK_MS = 3000;
constexpr uint32_t TURNS_SOAK_MS = 60000;
constexpr uint32_t SETTLE_MS = 10;   // longer than any transfer here
constexpr uint32_t REQUESTS = 3;     // wire2-repeat: the requests during one run
/// RM LPI2C, MSR: PLTF, a line held low past the timeout Wire configures
constexpr uint32_t HELD_LOW = LPI2C_MSR_PLTF;
constexpr uint32_t STEP_TIMEOUT_MS = 60000;   // wire2-held-low: the time for each step
constexpr uint32_t WORKING_MS = 500;          // reads without an error that count as working
/// held-low: no read ending for this long counts as a read waiting for the bus, many times the
/// 5 ms tick that asks for a read
constexpr uint32_t STALL_MS = 100;
constexpr uint32_t LIMIT_S = 10;
constexpr uint32_t HELD_LOW_LIMIT_S = 150;
constexpr uint32_t TURNS_SOAK_LIMIT_S = 75;
/// wire2-wait-timeout: the latest a wait may end past WAIT_US, a decision far above a loop's pass
constexpr uint32_t TIMEOUT_SLACK_US = 1000;

static uint8_t touchBytes[TOUCH_BYTES];
static uint8_t modeByte;
static uint8_t angleBytes[ANGLE_BYTES];

static volatile uint32_t aRequests = 0;
static volatile uint32_t aRuns = 0;
static volatile uint32_t bRuns = 0;
static volatile uint32_t failures = 0;
static volatile uint32_t lastErrors = 0;
static volatile bool turning = false;
static volatile bool holding = false;        // wire2-held-low: its tick asks for reads
static volatile uint32_t seenErrors = 0;     // every error flag a read ended with
static volatile uint32_t lastOkMs = 0;       // millis() at the end of the last working read
static volatile bool angleHolding = false;   // held-low: its tick asks for reads of the sensor
static volatile uint32_t angleRuns = 0;
static volatile uint32_t angleFailures = 0;
static volatile uint32_t angleErrors = 0;   // every error flag a read of the sensor ended with
static volatile uint32_t angleOkMs = 0;     // millis() at the end of the last working read
static volatile uint32_t angleEndMs = 0;    // millis() at the end of the last read

static io::I2cTransfer probeRotary(ROTARY_ADDRESS, nullptr, 0, nullptr, 0, {});
static io::I2cTransfer probeWireEmpty(WIRE_EMPTY_ADDRESS, nullptr, 0, nullptr, 0, {});
static io::I2cTransfer readAngle(ROTARY_ADDRESS, &RAW_ANGLE, 1, angleBytes, ANGLE_BYTES, {});
static io::I2cTransfer tickAngle(ROTARY_ADDRESS, &RAW_ANGLE, 1, angleBytes, ANGLE_BYTES,
                                 [](uint32_t errors) {
                                     angleRuns = angleRuns + 1;
                                     angleEndMs = millis();
                                     if (errors != 0) {
                                         angleFailures = angleFailures + 1;
                                         angleErrors = angleErrors | errors;
                                     } else {
                                         angleOkMs = millis();
                                     }
                                 });
static io::I2cTransfer probeTouch(TOUCH_ADDRESS, nullptr, 0, nullptr, 0, {});
static io::I2cTransfer probeEmpty(EMPTY_ADDRESS, nullptr, 0, nullptr, 0, {});
static io::I2cTransfer readMode(TOUCH_ADDRESS, &DEVICE_MODE, 1, &modeByte, 1, [](uint32_t errors) {
    bRuns = bRuns + 1;
    if (errors != 0) {
        failures = failures + 1;
        lastErrors = errors;
    }
});
static io::I2cTransfer readTouch(TOUCH_ADDRESS, &TD_STATUS, 1, touchBytes, TOUCH_BYTES,
                                 [](uint32_t errors) {
                                     aRuns = aRuns + 1;
                                     if (errors != 0) {
                                         failures = failures + 1;
                                         lastErrors = errors;
                                         seenErrors = seenErrors | errors;
                                     } else {
                                         lastOkMs = millis();
                                     }
                                     if (turning) {
                                         io::wire2Bus.request(readMode);
                                     }
                                 });

static void testNoAnswer() {
    char seen[64];
    const uint32_t empty = io::wireBus.requestAndWait(probeWireEmpty);
    const uint32_t angle = io::wireBus.requestAndWait(readAngle);
    Serial.printf("0x%02x: errors 0x%lx; angle read: errors 0x%lx\n", WIRE_EMPTY_ADDRESS, empty,
                  angle);
    if ((empty & NO_ANSWER) == 0 || angle != 0) {
        snprintf(seen, sizeof seen, "0x%lx and 0x%lx", empty, angle);
        test::fail(seen, "the missing answer and 0");
        return;
    }
    test::pass();
}

static void testProbe() {
    char seen[64];
    const uint32_t answered = io::wireBus.requestAndWait(probeRotary);
    const uint32_t empty = io::wireBus.requestAndWait(probeWireEmpty);
    Serial.printf("0x%02x: errors 0x%lx; 0x%02x: errors 0x%lx\n", ROTARY_ADDRESS, answered,
                  WIRE_EMPTY_ADDRESS, empty);
    if (answered != 0 || (empty & NO_ANSWER) == 0) {
        snprintf(seen, sizeof seen, "0x%lx and 0x%lx", answered, empty);
        test::fail(seen, "0 and the missing answer");
        return;
    }
    test::pass();
}

// held-low: reads the rotary sensor every tick while a person holds SDA at GND and lets it go
// again. A read that SDA catches mid-byte loses its arbitration, and a read that waits for the bus
// stalls until SDA is free, so either counts as the line being held.
static void testHeldLow() {
    char seen[96];
    io::wireBus.attach(tickAngle);
    if (!driverTick.attach(
            [] {
                if (angleHolding) {
                    io::wireBus.request(tickAngle);
                }
            },
            DriverTick::PERIOD_US)) {
        test::fail("the driver tick refused", "attached");
        return;
    }
    angleErrors = 0;
    angleHolding = true;
    delay(SETTLE_MS);
    test::step("hold a wire from GND to pin 18, SDA on Wire, for about a second, then take it "
               "away");
    // The line counts as held once a read failed or no read has ended for STALL_MS.
    uint32_t t0 = millis();
    bool held = false;
    uint32_t longestStallMs = 0;
    while (!held && millis() - t0 < STEP_TIMEOUT_MS) {
        const uint32_t stallMs = millis() - angleEndMs;
        longestStallMs = stallMs > longestStallMs ? stallMs : longestStallMs;
        held = angleFailures != 0 || stallMs >= STALL_MS;
        delay(1);
    }
    if (!held) {
        angleHolding = false;
        test::fail("every read worked", "a read failed or waiting while SDA is held");
        return;
    }
    // The reads work again once none has failed for WORKING_MS while reads keep working.
    uint32_t lastFailures = angleFailures;
    uint32_t steadySince = millis();
    bool working = false;
    t0 = millis();
    while (!working && millis() - t0 < STEP_TIMEOUT_MS) {
        const uint32_t stallMs = millis() - angleEndMs;
        longestStallMs = stallMs > longestStallMs ? stallMs : longestStallMs;
        if (angleFailures != lastFailures) {
            lastFailures = angleFailures;
            steadySince = millis();
        }
        working = millis() - steadySince >= WORKING_MS && millis() - angleOkMs < WORKING_MS;
        delay(1);
    }
    angleHolding = false;
    Serial.printf("error flags 0x%lx, %lu of %lu reads failed, the longest wait %lu ms\n",
                  angleErrors, angleFailures, angleRuns, longestStallMs);
    if (!working) {
        snprintf(seen, sizeof seen, "%lu failed reads, no working read after SDA was free",
                 angleFailures);
        test::fail(seen, "reads working again");
        return;
    }
    test::pass();
}

static void testWire2Probe() {
    char seen[64];
    const uint32_t answered = io::wire2Bus.requestAndWait(probeTouch);
    const uint32_t empty = io::wire2Bus.requestAndWait(probeEmpty);
    Serial.printf("0x%02x: errors 0x%lx; 0x%02x: errors 0x%lx\n", TOUCH_ADDRESS, answered,
                  EMPTY_ADDRESS, empty);
    if (answered != 0 || (empty & NO_ANSWER) == 0) {
        snprintf(seen, sizeof seen, "0x%lx and 0x%lx", answered, empty);
        test::fail(seen, "0 and the missing answer");
        return;
    }
    test::pass();
}

static void testTurns() {
    char seen[96];
    io::wire2Bus.attach(readTouch);
    io::wire2Bus.attach(readMode);
    failures = 0;
    turning = true;
    if (!driverTick.attach(
            [] {
                if (turning) {
                    aRequests = aRequests + 1;
                    io::wire2Bus.request(readTouch);
                }
            },
            DriverTick::PERIOD_US)) {
        test::fail("the driver tick refused", "attached");
        return;
    }
    delay(test::durationMs(TURNS_QUICK_MS, TURNS_SOAK_MS));
    turning = false;
    delay(SETTLE_MS);
    Serial.printf("%lu requests, %lu runs of the touch read, %lu of the mode read, %lu failed, "
                  "last errors 0x%lx\n",
                  aRequests, aRuns, bRuns, failures, lastErrors);
    // A tick of 5 ms outlasts both reads together, so every request finds the bus free.
    if (failures != 0 || aRuns != aRequests || bRuns + 1 < aRuns || bRuns > aRuns) {
        snprintf(seen, sizeof seen, "%lu requests, %lu and %lu runs, %lu failed", aRequests, aRuns,
                 bRuns, failures);
        test::fail(seen, "one run each per request, none failed");
        return;
    }
    test::pass();
}

static void testRepeat() {
    char seen[64];
    io::wire2Bus.attach(readTouch);
    delay(SETTLE_MS);
    const uint32_t before = aRuns;
    noInterrupts();
    for (uint32_t i = 0; i < REQUESTS; ++i) {
        io::wire2Bus.request(readTouch);
    }
    interrupts();
    // The first run starts as the interrupt is let in; more requests during it add one run.
    delayMicroseconds(100);
    for (uint32_t i = 0; i < REQUESTS; ++i) {
        io::wire2Bus.request(readTouch);
    }
    delay(SETTLE_MS);
    const uint32_t runs = aRuns - before;
    Serial.printf("%lu runs\n", runs);
    if (runs != 2 || failures != 0) {
        snprintf(seen, sizeof seen, "%lu runs, %lu failed", runs, failures);
        test::fail(seen, "2 runs");
        return;
    }
    test::pass();
}

static void testWaitTimeout() {
    char seen[96];
    io::wire2Bus.attach(readMode);
    delay(SETTLE_MS);
    // The interrupt never serves the request, so the wait has to give up by itself. Taking the
    // transfer back lets the interrupt in again.
    NVIC_DISABLE_IRQ(IRQ_LPI2C4);
    const uint32_t startedUs = micros();
    const uint32_t blocked = io::wire2Bus.requestAndWait(readMode);
    const uint32_t waitedUs = micros() - startedUs;
    NVIC_ENABLE_IRQ(IRQ_LPI2C4);
    delay(SETTLE_MS);
    const uint32_t free = io::wire2Bus.requestAndWait(readMode);
    Serial.printf("blocked: errors 0x%lx after %lu us; free: errors 0x%lx\n", blocked, waitedUs,
                  free);
    if (blocked != io::I2cBus::TIMED_OUT || waitedUs < io::I2cBus::WAIT_US ||
        waitedUs > io::I2cBus::WAIT_US + TIMEOUT_SLACK_US || free != 0) {
        snprintf(seen, sizeof seen, "0x%lx after %lu us, then 0x%lx", blocked, waitedUs, free);
        test::fail(seen, "TIMED_OUT after WAIT_US, then 0");
        return;
    }
    test::pass();
}

// wire2-held-low: reads every tick while a person holds SCL at GND and lets it go again.
static void testWire2HeldLow() {
    char seen[96];
    io::wire2Bus.attach(readTouch);
    if (!driverTick.attach(
            [] {
                if (holding) {
                    io::wire2Bus.request(readTouch);
                }
            },
            DriverTick::PERIOD_US)) {
        test::fail("the driver tick refused", "attached");
        return;
    }
    seenErrors = 0;
    holding = true;
    test::step("hold a wire from GND to pin 24, SCL on Wire2, for about a second, then take it "
               "away");
    uint32_t t0 = millis();
    while ((seenErrors & HELD_LOW) == 0 && millis() - t0 < STEP_TIMEOUT_MS) {
        delay(1);
    }
    if ((seenErrors & HELD_LOW) == 0) {
        holding = false;
        snprintf(seen, sizeof seen, "error flags 0x%lx", seenErrors);
        test::fail(seen, "the line held low");
        return;
    }
    // The reads work again once no read has failed for WORKING_MS while reads keep working.
    uint32_t lastFailures = failures;
    uint32_t steadySince = millis();
    bool working = false;
    t0 = millis();
    while (!working && millis() - t0 < STEP_TIMEOUT_MS) {
        if (failures != lastFailures) {
            lastFailures = failures;
            steadySince = millis();
        }
        working = millis() - steadySince >= WORKING_MS && millis() - lastOkMs < WORKING_MS;
        delay(1);
    }
    holding = false;
    Serial.printf("error flags 0x%lx, %lu of %lu reads failed\n", seenErrors, failures, aRuns);
    if (!working) {
        test::fail("no working read after SCL was free", "reads working again");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"i2c-bus.no-answer", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testNoAnswer, nullptr},
    {"i2c-bus.probe", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testProbe, nullptr},
    {"i2c-bus.held-low", RunsOn::BENCH, HELD_LOW_LIMIT_S, HELD_LOW_LIMIT_S, testHeldLow, nullptr},
    {"i2c-bus.wire2-probe", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testWire2Probe, nullptr},
    {"i2c-bus.wire2-turns", RunsOn::TEENSY, LIMIT_S, TURNS_SOAK_LIMIT_S, testTurns, nullptr},
    {"i2c-bus.wire2-repeat", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testRepeat, nullptr},
    {"i2c-bus.wire2-wait-timeout", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testWaitTimeout, nullptr},
    {"i2c-bus.wire2-held-low", RunsOn::BENCH, HELD_LOW_LIMIT_S, HELD_LOW_LIMIT_S, testWire2HeldLow,
     nullptr},
};

extern const Program I2C_BUS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
