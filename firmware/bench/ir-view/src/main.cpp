// Live view of one IR sensor for the Teensy 4.1. The IR driver of firmware/src/drivers/ir-sensing.h
// reads the sensor as the firmware does, and the program sends its values over USB, where
// firmware/tools/ir-view.py draws them.
//
// Wiring: the IR board with its isolator board, the sensor on J-S1, which converter U1 reads on
// CH0 as channel 0. The isolator keeps the board's rail away from the Teensy's pins.
// READER = IrReader::TEENSY_ADC reads a sensor on pin 15 instead. That sensor and its emitter
// take their supply from the Teensy's 3V3 pin alone, since a sensor on another rail drives pin 15
// while the Teensy is off.
//
// The program starts without build values and sends the raw values. Two surveys, one with the
// track clear and one with the ball on the sensor, give the build values. The program keeps them
// in RAM2 and restarts, and from then on the driver reports the ball with its thresholds. A
// further restart that keeps the power keeps the values.
//
// Lines it sends, values in hundredths of a converter step:
//   V <ms> <lowest> <highest> <state>                 the values of the last LINE_MS, state 0
//                                                     clear, 1 ball, 2 failed
//   L <clear> <ball> <threshold> <release> <noise>    the levels, once the thresholds stand
//   E <ms> D                                          BALL_DETECTED
//   E <ms> R <stayed ms>                              BALL_RELEASED
//   S <mean> <noise>                                  a survey's result
//   I <text>                                          what the program does
// Commands it takes, one character each:
//   c  surveys the clear track
//   b  surveys the ball on the sensor, then keeps both values and restarts
//   n  forgets the build values and restarts
//
// It starts once the serial port is open.

#include <Arduino.h>
#include <math.h>
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"

constexpr IrReader READER = IrReader::MCP3008;
constexpr uint8_t CHANNEL = 0;   // the bench's one sensor, on J-S1
constexpr uint32_t LINE_MS = 10;
constexpr uint32_t EVENTS = 8;
constexpr float HUNDREDTHS = 100.0f;
constexpr uint8_t FAILED = 2;                  // the state a V line gives a failed channel
constexpr uint32_t BUILT_MAGIC = 0x49524231;   // marks the build values in RAM2 as written
// ARMv7-M Architecture Reference Manual, B3.2.6: AIRCR takes a write only with the key 0x05FA in
// its upper half, and SYSRESETREQ restarts the processor.
constexpr uint32_t AIRCR_VECTKEY = 0x05FA0000;
constexpr uint32_t AIRCR_SYSRESETREQ = 1u << 2;

/// The build values, which a restart leaves in RAM2.
struct alignas(32) BuiltValues {
    uint32_t magic;
    uint16_t clearSteps;
    uint16_t ballSteps;
};
DMAMEM static BuiltValues built;

static IrPhases phases(READER);
static IrSensing driver(phases, events);
static float clearMean = -1.0f;   // the clear survey's mean, below 0 before it

static long hundredths(float value) {
    return lroundf(value * HUNDREDTHS);
}

static void restart() {
    Serial.flush();
    arm_dcache_flush(&built, sizeof built);
    SCB_AIRCR = AIRCR_VECTKEY | AIRCR_SYSRESETREQ;
    while (true) {
    }
}

static bool survey(IrSurvey& result) {
    IrSurvey all[IrSensing::CHANNELS];
    if (!driver.survey(all)) {
        Serial.println("I the survey got no readings");
        return false;
    }
    result = all[CHANNEL];
    Serial.printf("S %ld %ld\n", hundredths(result.mean), hundredths(result.noise));
    return true;
}

static void command(char c) {
    IrSurvey s = {};
    if (c == 'c' && survey(s)) {
        clearMean = s.mean;
        Serial.println("I clear taken, now lay the ball on the sensor and send b");
    } else if (c == 'b') {
        if (clearMean < 0.0f) {
            Serial.println("I send c with the track clear first");
            return;
        }
        if (!survey(s)) {
            return;
        }
        const long clearSteps = lroundf(clearMean);
        const long ballSteps = lroundf(s.mean);
        if (ballSteps <= clearSteps || ballSteps > IrPhases::FULL_SCALE) {
            Serial.printf("I ball %ld not above clear %ld steps, nothing kept\n", ballSteps,
                          clearSteps);
            return;
        }
        built = {BUILT_MAGIC, uint16_t(clearSteps), uint16_t(ballSteps)};
        Serial.printf("I build values clear %ld, ball %ld steps kept, restarting\n", clearSteps,
                      ballSteps);
        restart();
    } else if (c == 'n') {
        built.magic = 0;
        Serial.println("I build values forgotten, restarting");
        restart();
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial) {
    }
    startClock();
    const bool hasValues = built.magic == BUILT_MAGIC;
    // An entry without build values registers the channel, which is then read and surveyed.
    const IrChannelEntry entry = {CHANNEL, hasValues ? built.clearSteps : uint16_t(0),
                                  hasValues ? built.ballSteps : uint16_t(0), 0};
    driver.configure(&entry, 1);
    if (!driver.begin()) {
        Serial.println("I the driver did not start, see the wiring");
        return;
    }
    Serial.printf("I %s bench, phase %lu us, %s\n",
                  READER == IrReader::TEENSY_ADC ? "small" : "converter", driver.phase().phaseUs,
                  hasValues ? "with build values" : "raw values, send c with the track clear");
    IrCalibration cal = {};
    if (hasValues && driver.calibration(CHANNEL, cal) && !cal.failed) {
        Serial.printf("L %ld %ld %ld %ld %ld\n", hundredths(cal.clear), hundredths(cal.ball),
                      hundredths(cal.threshold), hundredths(cal.release),
                      hundredths(driver.noise()));
    } else if (hasValues) {
        Serial.println("I the channel failed its calibration, send n to measure anew");
    }
}

void loop() {
    static uint32_t lineMs = millis();
    static float lowest = INFINITY;
    static float highest = -INFINITY;
    float value = 0;
    if (driver.latest(CHANNEL, value)) {
        lowest = fminf(lowest, value);
        highest = fmaxf(highest, value);
    }
    DriverEvent e[EVENTS];
    const uint32_t n = events.read(e, EVENTS);
    for (uint32_t i = 0; i < n; ++i) {
        if (e[i].type == DriverEventType::BALL_DETECTED) {
            Serial.printf("E %lu D\n", millis());
        } else if (e[i].type == DriverEventType::BALL_RELEASED) {
            Serial.printf("E %lu R %lu\n", millis(), payload<DriverEventType::BALL_RELEASED>(e[i]));
        }
    }
    if (millis() - lineMs >= LINE_MS && highest >= lowest) {
        lineMs = millis();
        uint32_t heldMs = 0;
        const bool failed = (driver.failed().parts & (1u << CHANNEL)) != 0;
        const uint8_t state = driver.getState(CHANNEL, heldMs) == IrState::BALL ? 1
                              : failed                                          ? FAILED
                                                                                : 0;
        Serial.printf("V %lu %ld %ld %u\n", lineMs, hundredths(lowest), hundredths(highest), state);
        lowest = INFINITY;
        highest = -INFINITY;
    }
    while (Serial.available() > 0) {
        command(char(Serial.read()));
    }
}
