// Tests on the Teensy whether the I²C bus runs its transfers in turn and reports their errors, on
// Wire2 with the rotary sensor and on Wire with the display module's touch controller.
//
//   no-answer     a transfer to an empty address on Wire2 ends with the missing answer, and a read
//                 of the rotary sensor after it works
//   turns         a read of the rotary sensor every tick and a read of the port expander after
//                 each one ends, each run once per request, and the sensor's read never waits
//                 for more than one read of the expander
//   probe         the address alone gets an answer from the rotary sensor and none from an empty
//                 address on Wire2
//   held-low      SDA held at GND makes the reads of the rotary sensor end with an error or wait,
//                 and the reads work again once SDA is free (a person holds the wire at the bench)
//   touch-probe   the address alone gets an answer from the controller and none from an empty
//                 address
//   touch-turns   two transfers to the controller, one requested every tick and one after each
//                 run of the first, each run once per request and without an error
//   touch-repeat  requests during a run add exactly one run
//   touch-wait-timeout  a wait the bus's interrupt never answers ends after WAIT_US, and the next
//                 read works
//   touch-held-low  SCL held at GND ends the reads with the line held low as their error, and
//                 the reads work again once SCL is free (a person holds the wire at the bench)
//
// Wiring: the rotary sensor and either port expander on Wire2, and the touch controller on Wire
// through the level converter, as pin-assignment.md gives them. turns skips without the expander.

#include <Arduino.h>
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"
#include "test-harness.h"

constexpr uint8_t ROTARY_ADDRESS = 0x36;   // AS5600 datasheet: the slave address
/// No device on Wire2 answers there: the port expanders take 0x20 and 0x21, the AS5600 0x36.
constexpr uint8_t SENSOR_EMPTY_ADDRESS = 0x37;
constexpr uint8_t RAW_ANGLE = 0x0C;   // AS5600 datasheet, register map: RAW ANGLE's high byte
constexpr uint8_t ANGLE_BYTES = 2;
/// port-expander design: A0 to A2 at GND for the first chip, A0 at VDD for the second
constexpr uint8_t EXPANDER_ADDRESSES[] = {0x20, 0x21};
constexpr uint8_t GPIO_REGISTER = 0x09;   // DS20001919F, Table 1-2: GPIO
constexpr uint8_t TOUCH_ADDRESS = 0x38;   // design.md: the CST026
constexpr uint8_t EMPTY_ADDRESS = 0x39;   // no device on Wire answers there
constexpr uint8_t TD_STATUS = 0x02;       // FT6x06 register map: the number of touches
constexpr uint8_t DEVICE_MODE = 0x00;     // FT6x06 register map: the first register
constexpr uint8_t TOUCH_BYTES = 5;
/// RM LPI2C, MSR: NDF, no acknowledge
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t TURNS_QUICK_MS = 3000;
constexpr uint32_t TURNS_SOAK_MS = 60000;
constexpr uint32_t SETTLE_MS = 10;   // longer than any transfer here
constexpr uint32_t REQUESTS = 3;     // touch-repeat: the requests during one run
/// RM LPI2C, MSR: PLTF, a line held low past the timeout Wire configures
constexpr uint32_t HELD_LOW = LPI2C_MSR_PLTF;
constexpr uint32_t STEP_TIMEOUT_MS = 60000;   // touch-held-low: the time for each step
constexpr uint32_t WORKING_MS = 500;          // reads without an error that count as working
/// held-low: no read ending for this long counts as a read waiting for the bus, many times the
/// 5 ms tick that asks for a read
constexpr uint32_t STALL_MS = 100;
constexpr uint32_t LIMIT_S = 10;
constexpr uint32_t HELD_LOW_LIMIT_S = 150;
constexpr uint32_t TURNS_SOAK_LIMIT_S = 75;
constexpr uint32_t ALONE_READS = 20;   // turns: the reads each chip's read is timed over alone
/// turns: what a wait may take past one read of each chip, a decision for the interrupt's start
constexpr uint32_t TURN_SLACK_US = 100;
/// touch-wait-timeout: the latest a wait may end past WAIT_US, a decision far above a loop's pass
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
static volatile bool holding = false;        // touch-held-low: its tick asks for reads
static volatile uint32_t seenErrors = 0;     // every error flag a read ended with
static volatile uint32_t lastOkMs = 0;       // millis() at the end of the last working read
static volatile bool angleHolding = false;   // held-low: its tick asks for reads of the sensor
static volatile uint32_t angleRuns = 0;
static volatile uint32_t angleFailures = 0;
static volatile uint32_t angleErrors = 0;   // every error flag a read of the sensor ended with
static volatile uint32_t angleOkMs = 0;     // millis() at the end of the last working read
static volatile uint32_t angleEndMs = 0;    // millis() at the end of the last read

static uint8_t gpioByte;
static volatile bool sensorTurning = false;   // turns: the tick and the expander's end ask again
static volatile uint32_t turnRequests = 0;    // turns: the sensor's requests
static volatile uint32_t turnRuns = 0;        // turns: the sensor's runs
static volatile uint32_t expanderRequests = 0;
static volatile uint32_t expanderRuns = 0;
static volatile uint32_t turnFailures = 0;
static volatile uint32_t turnErrors = 0;
static volatile uint32_t requestedUs = 0;     // turns: micros() at the sensor's last request
static volatile uint32_t longestWaitUs = 0;   // turns: the longest from a request to its end

static io::I2cTransfer* expander = nullptr;   // turns: the read of the expander that answered
static uint8_t expanderAddress = 0;

static void expanderDone(uint32_t errors) {
    expanderRuns = expanderRuns + 1;
    if (errors != 0) {
        turnFailures = turnFailures + 1;
        turnErrors = turnErrors | errors;
    }
    if (sensorTurning) {
        expanderRequests = expanderRequests + 1;
        io::wire2Bus.request(*expander);
    }
}

static io::I2cTransfer readExpanders[] = {
    {EXPANDER_ADDRESSES[0], &GPIO_REGISTER, 1, &gpioByte, 1, expanderDone},
    {EXPANDER_ADDRESSES[1], &GPIO_REGISTER, 1, &gpioByte, 1, expanderDone},
};
static io::I2cTransfer probeExpanders[] = {
    {EXPANDER_ADDRESSES[0], nullptr, 0, nullptr, 0, {}},
    {EXPANDER_ADDRESSES[1], nullptr, 0, nullptr, 0, {}},
};
static io::I2cTransfer turnAngle(ROTARY_ADDRESS, &RAW_ANGLE, 1, angleBytes, ANGLE_BYTES,
                                 [](uint32_t errors) {
                                     turnRuns = turnRuns + 1;
                                     const uint32_t waitedUs = micros() - requestedUs;
                                     longestWaitUs =
                                         waitedUs > longestWaitUs ? waitedUs : longestWaitUs;
                                     if (errors != 0) {
                                         turnFailures = turnFailures + 1;
                                         turnErrors = turnErrors | errors;
                                     }
                                 });
static io::I2cTransfer probeRotary(ROTARY_ADDRESS, nullptr, 0, nullptr, 0, {});
static io::I2cTransfer probeSensorEmpty(SENSOR_EMPTY_ADDRESS, nullptr, 0, nullptr, 0, {});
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
                                         io::wireBus.request(readMode);
                                     }
                                 });

static void testNoAnswer() {
    char seen[64];
    const uint32_t empty = io::wire2Bus.requestAndWait(probeSensorEmpty);
    const uint32_t angle = io::wire2Bus.requestAndWait(readAngle);
    Serial.printf("0x%02x: errors 0x%lx; angle read: errors 0x%lx\n", SENSOR_EMPTY_ADDRESS, empty,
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
    const uint32_t answered = io::wire2Bus.requestAndWait(probeRotary);
    const uint32_t empty = io::wire2Bus.requestAndWait(probeSensorEmpty);
    Serial.printf("0x%02x: errors 0x%lx; 0x%02x: errors 0x%lx\n", ROTARY_ADDRESS, answered,
                  SENSOR_EMPTY_ADDRESS, empty);
    if (answered != 0 || (empty & NO_ANSWER) == 0) {
        snprintf(seen, sizeof seen, "0x%lx and 0x%lx", answered, empty);
        test::fail(seen, "0 and the missing answer");
        return;
    }
    test::pass();
}

/// Gets the longest of ALONE_READS reads of a transfer that has the bus alone, in microseconds.
static uint32_t longestAloneUs(io::I2cTransfer& t) {
    uint32_t longest = 0;
    for (uint32_t i = 0; i < ALONE_READS; ++i) {
        const uint32_t startedUs = micros();
        if (io::wire2Bus.requestAndWait(t) != 0) {
            return 0;
        }
        const uint32_t tookUs = micros() - startedUs;
        longest = tookUs > longest ? tookUs : longest;
    }
    return longest;
}

// turns: the expander's read asks again each time it ends, so the bus always has it waiting, and
// the tick asks for the sensor's read between. The bus takes the transfers in turn, so the
// sensor's read waits for one read of the expander at most.
static void testSensorTurns() {
    char seen[128];
    expander = nullptr;
    for (size_t i = 0; i < sizeof readExpanders / sizeof readExpanders[0]; ++i) {
        if (expander == nullptr && io::wire2Bus.requestAndWait(probeExpanders[i]) == 0) {
            expander = &readExpanders[i];
            expanderAddress = EXPANDER_ADDRESSES[i];
        }
    }
    if (expander == nullptr) {
        test::skip("no MCP23008 answers at 0x20 or 0x21 on Wire2");
        return;
    }
    if (io::wire2Bus.requestAndWait(probeRotary) != 0) {
        test::skip("no AS5600 answers on Wire2");
        return;
    }
    io::wire2Bus.attach(turnAngle);
    io::wire2Bus.attach(*expander);
    const uint32_t angleUs = longestAloneUs(turnAngle);
    const uint32_t expanderUs = longestAloneUs(*expander);
    if (angleUs == 0 || expanderUs == 0) {
        test::fail("a read alone failed", "both reads alone work");
        return;
    }
    turnFailures = 0;
    turnRuns = 0;
    expanderRuns = 0;
    longestWaitUs = 0;
    sensorTurning = true;
    if (!driverTick.attach(
            [] {
                if (sensorTurning) {
                    turnRequests = turnRequests + 1;
                    requestedUs = micros();
                    io::wire2Bus.request(turnAngle);
                }
            },
            DriverTick::PERIOD_US)) {
        sensorTurning = false;
        test::fail("the driver tick refused", "attached");
        return;
    }
    expanderRequests = 1;
    io::wire2Bus.request(*expander);
    delay(test::durationMs(TURNS_QUICK_MS, TURNS_SOAK_MS));
    sensorTurning = false;
    delay(SETTLE_MS);
    const uint32_t boundUs = angleUs + expanderUs + TURN_SLACK_US;
    Serial.printf("sensor: %lu requests, %lu runs, alone %lu us, longest wait %lu us; expander at "
                  "0x%02x: %lu requests, %lu runs, alone %lu us; %lu failed, errors %lu\n",
                  turnRequests, turnRuns, angleUs, longestWaitUs, expanderAddress, expanderRequests,
                  expanderRuns, expanderUs, turnFailures, turnErrors);
    if (turnFailures != 0 || turnRuns != turnRequests || expanderRuns != expanderRequests) {
        snprintf(seen, sizeof seen, "%lu and %lu requests, %lu and %lu runs, %lu failed",
                 turnRequests, expanderRequests, turnRuns, expanderRuns, turnFailures);
        test::fail(seen, "one run per request, none failed");
        return;
    }
    if (longestWaitUs > boundUs) {
        snprintf(seen, sizeof seen, "a wait of %lu us past %lu us", longestWaitUs, boundUs);
        test::fail(seen, "one read of the expander and the sensor's own at most");
        return;
    }
    test::pass();
}

// held-low: reads the rotary sensor every tick while a person holds SDA at GND and lets it go
// again. A read that SDA catches mid-byte loses its arbitration, and a read that waits for the bus
// stalls until SDA is free, so either counts as the line being held.
static void testHeldLow() {
    char seen[96];
    io::wire2Bus.attach(tickAngle);
    if (!driverTick.attach(
            [] {
                if (angleHolding) {
                    io::wire2Bus.request(tickAngle);
                }
            },
            DriverTick::PERIOD_US)) {
        test::fail("the driver tick refused", "attached");
        return;
    }
    angleErrors = 0;
    angleHolding = true;
    delay(SETTLE_MS);
    test::step("hold a wire from GND to pin 25, SDA on Wire2, for about a second, then take it "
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

static void testTouchProbe() {
    char seen[64];
    const uint32_t answered = io::wireBus.requestAndWait(probeTouch);
    const uint32_t empty = io::wireBus.requestAndWait(probeEmpty);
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
    io::wireBus.attach(readTouch);
    io::wireBus.attach(readMode);
    failures = 0;
    turning = true;
    if (!driverTick.attach(
            [] {
                if (turning) {
                    aRequests = aRequests + 1;
                    io::wireBus.request(readTouch);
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
    io::wireBus.attach(readTouch);
    delay(SETTLE_MS);
    const uint32_t before = aRuns;
    noInterrupts();
    for (uint32_t i = 0; i < REQUESTS; ++i) {
        io::wireBus.request(readTouch);
    }
    interrupts();
    // The first run starts as the interrupt is let in; more requests during it add one run.
    delayMicroseconds(100);
    for (uint32_t i = 0; i < REQUESTS; ++i) {
        io::wireBus.request(readTouch);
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
    io::wireBus.attach(readMode);
    delay(SETTLE_MS);
    // The interrupt never serves the request, so the wait has to give up by itself. Taking the
    // transfer back lets the interrupt in again.
    NVIC_DISABLE_IRQ(IRQ_LPI2C1);
    const uint32_t startedUs = micros();
    const uint32_t blocked = io::wireBus.requestAndWait(readMode);
    const uint32_t waitedUs = micros() - startedUs;
    NVIC_ENABLE_IRQ(IRQ_LPI2C1);
    delay(SETTLE_MS);
    const uint32_t free = io::wireBus.requestAndWait(readMode);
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

// touch-held-low: reads every tick while a person holds SCL at GND and lets it go again.
static void testTouchHeldLow() {
    char seen[96];
    io::wireBus.attach(readTouch);
    if (!driverTick.attach(
            [] {
                if (holding) {
                    io::wireBus.request(readTouch);
                }
            },
            DriverTick::PERIOD_US)) {
        test::fail("the driver tick refused", "attached");
        return;
    }
    seenErrors = 0;
    holding = true;
    test::step("hold a wire from GND to pin 19, SCL on Wire, for about a second, then take it "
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
    {"i2c-bus.turns", RunsOn::TEENSY, LIMIT_S, TURNS_SOAK_LIMIT_S, testSensorTurns, nullptr},
    {"i2c-bus.held-low", RunsOn::BENCH, HELD_LOW_LIMIT_S, HELD_LOW_LIMIT_S, testHeldLow, nullptr},
    {"i2c-bus.touch-probe", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testTouchProbe, nullptr},
    {"i2c-bus.touch-turns", RunsOn::TEENSY, LIMIT_S, TURNS_SOAK_LIMIT_S, testTurns, nullptr},
    {"i2c-bus.touch-repeat", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testRepeat, nullptr},
    {"i2c-bus.touch-wait-timeout", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testWaitTimeout, nullptr},
    {"i2c-bus.touch-held-low", RunsOn::BENCH, HELD_LOW_LIMIT_S, HELD_LOW_LIMIT_S, testTouchHeldLow,
     nullptr},
};

extern const Program I2C_BUS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
