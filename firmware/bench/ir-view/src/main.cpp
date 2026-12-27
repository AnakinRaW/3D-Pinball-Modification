// Live view of two IR sensors for the Teensy 4.1. The IR driver of
// firmware/src/drivers/ir-sensing.h reads the sensors as the firmware does, and the program sends
// their values over USB, where firmware/tools/ir-view.py draws them.
//
// Wiring: the IR board with its isolator board, the sensors on J-S1 and J-S2, which converter U1
// reads on CH0 and CH1 as channels 0 and 1. The isolator keeps the board's rail away from the
// Teensy's pins. A build with IR_SMALL_BENCH reads the sensors on pins 15 and 16 with the Teensy's
// ADC instead. Those sensors and their emitters take their supply from the Teensy's 3V3 pin
// alone, since a sensor on another rail drives a pin while the Teensy is off.
//
// The program starts without build values and sends the raw values. A survey with the track clear
// and one with the ball at a sensor give that sensor's build values. A sensor whose ball value
// lies below its clear value, such as a break beam, is read inverted. The program keeps the values
// in the Teensy's EEPROM and restarts after each ball survey, and from then on the driver reports
// the ball with its thresholds. The values outlast a restart and a loss of power.
//
// Lines it sends, values in hundredths of a converter step, <i> the sensor, 0 or 1:
//   V <i> <ms> <lowest> <highest> <state>                 the values of the last LINE_MS, state
//                                                         0 clear, 1 ball, 2 failed
//   L <i> <clear> <ball> <threshold> <release> <noise>    the levels, once the thresholds stand
//   E <i> <ms> D                                          BALL_DETECTED
//   E <i> <ms> R <stayed ms>                              BALL_RELEASED
//   S <i> <mean> <noise>                                  a survey's result
//   I <text>                                              what the program does
// Commands it takes, one character each:
//   c  surveys the clear track at both sensors
//   1  surveys the ball at sensor 0, then keeps its values and restarts
//   2  surveys the ball at sensor 1, then keeps its values and restarts
//   n  forgets the build values and restarts
//
// It starts once the serial port is open.

#include <Arduino.h>
#include <EEPROM.h>
#include <math.h>
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"

// TODO(IR board): delete with IrReader::TEENSY_ADC.
#if defined(IR_SMALL_BENCH)
constexpr IrReader READER = IrReader::TEENSY_ADC;
#else
constexpr IrReader READER = IrReader::MCP3008;
#endif
constexpr uint8_t CHANNELS[] = {0, 1};   // the bench's sensors, J-S1 and J-S2 or pins 15 and 16
constexpr uint8_t COUNT = sizeof CHANNELS;
constexpr uint8_t DRAIN =
    1;   // the channel that takes the drain's rule, as the machine's beam does
constexpr uint32_t LINE_MS = 10;
constexpr uint32_t EVENTS = 8;
constexpr float HUNDREDTHS = 100.0f;
constexpr uint8_t FAILED = 2;                  // the state a V line gives a failed channel
constexpr uint32_t BUILT_MAGIC = 0x49524232;   // marks the build values in the EEPROM as written
constexpr int BUILT_AT = 0;                    // the build values' address in the EEPROM
// ARMv7-M Architecture Reference Manual, B3.2.6: AIRCR takes a write only with the key 0x05FA in
// its upper half, and SYSRESETREQ restarts the processor.
constexpr uint32_t AIRCR_VECTKEY = 0x05FA0000;
constexpr uint32_t AIRCR_SYSRESETREQ = 1u << 2;

/// The build values, which the EEPROM keeps over a restart. A sensor whose ball value equals its
/// clear value has no ball survey yet.
struct BuiltValues {
    uint32_t magic;
    bool cleared;   // the clear survey stands
    uint16_t clearSteps[COUNT];
    uint16_t ballSteps[COUNT];
};
static BuiltValues built;

static IrPhases phases(READER);
static IrSensing driver(phases, events);

static long hundredths(float value) {
    return lroundf(value * HUNDREDTHS);
}

static void restart() {
    EEPROM.put(BUILT_AT, built);
    Serial.flush();
    SCB_AIRCR = AIRCR_VECTKEY | AIRCR_SYSRESETREQ;
    while (true) {
    }
}

static bool survey(IrSurvey (&all)[IrSensing::CHANNELS]) {
    if (!driver.survey(all)) {
        Serial.println("I the survey got no readings");
        return false;
    }
    for (uint8_t i = 0; i < COUNT; ++i) {
        Serial.printf("S %u %ld %ld\n", i, hundredths(all[CHANNELS[i]].mean),
                      hundredths(all[CHANNELS[i]].noise));
    }
    return true;
}

static void surveyClear() {
    IrSurvey all[IrSensing::CHANNELS] = {};
    if (!survey(all)) {
        return;
    }
    if (built.magic != BUILT_MAGIC) {
        built = {};
        built.magic = BUILT_MAGIC;
    }
    for (uint8_t i = 0; i < COUNT; ++i) {
        const bool hasBall = built.cleared && built.ballSteps[i] != built.clearSteps[i];
        built.clearSteps[i] = uint16_t(lroundf(all[CHANNELS[i]].mean));
        if (!hasBall) {
            built.ballSteps[i] = built.clearSteps[i];
        }
    }
    built.cleared = true;
    Serial.println("I clear taken, now put the ball at a sensor and send 1 or 2");
}

static void surveyBall(uint8_t i) {
    if (built.magic != BUILT_MAGIC || !built.cleared) {
        Serial.println("I send c with the track clear first");
        return;
    }
    IrSurvey all[IrSensing::CHANNELS] = {};
    if (!survey(all)) {
        return;
    }
    const long ballSteps = lroundf(all[CHANNELS[i]].mean);
    if (ballSteps == built.clearSteps[i] || ballSteps > IrPhases::FULL_SCALE || ballSteps < 0) {
        Serial.printf("I ball %ld apart from clear %u steps at sensor %u, nothing kept\n",
                      ballSteps, built.clearSteps[i], i);
        return;
    }
    built.ballSteps[i] = uint16_t(ballSteps);
    Serial.printf("I sensor %u: clear %u, ball %ld steps kept, restarting\n", i,
                  built.clearSteps[i], ballSteps);
    restart();
}

static void command(char c) {
    if (c == 'c') {
        surveyClear();
    } else if (c == '1' || c == '2') {
        surveyBall(uint8_t(c - '1'));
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
    EEPROM.get(BUILT_AT, built);
    startClock();
    const bool hasValues = built.magic == BUILT_MAGIC && built.cleared;
    // An entry without build values registers the channel, which is then read and surveyed.
    IrChannelEntry entries[COUNT] = {};
    for (uint8_t i = 0; i < COUNT; ++i) {
        const uint16_t clear = hasValues ? built.clearSteps[i] : uint16_t(0);
        const uint16_t ball = hasValues ? built.ballSteps[i] : uint16_t(0);
        // The drain's beam is inverted: a ball lowers its value.
        entries[i] = {
            CHANNELS[i], clear, ball, i, CHANNELS[i] == DRAIN ? IrSensor::DRAIN : IrSensor::NONE,
            ball < clear};
    }
    driver.configure(entries, COUNT);
    if (!driver.begin()) {
        Serial.println("I the driver did not start, see the wiring");
        return;
    }
    Serial.printf("I %s bench, phase %lu us, %s\n",
                  READER == IrReader::TEENSY_ADC ? "small" : "converter", driver.phase().phaseUs,
                  hasValues ? "with build values" : "raw values, send c with the track clear");
    for (uint8_t i = 0; i < COUNT; ++i) {
        IrCalibration cal = {};
        if (driver.calibration(CHANNELS[i], cal) && !cal.failed) {
            Serial.printf("L %u %ld %ld %ld %ld %ld\n", i, hundredths(cal.clear),
                          hundredths(cal.ball), hundredths(cal.threshold), hundredths(cal.release),
                          hundredths(driver.noise()));
        }
    }
}

static int8_t indexOf(uint8_t channel) {
    for (uint8_t i = 0; i < COUNT; ++i) {
        if (CHANNELS[i] == channel) {
            return int8_t(i);
        }
    }
    return -1;
}

void loop() {
    static uint32_t lineMs = millis();
    static float lowest[COUNT] = {INFINITY, INFINITY};
    static float highest[COUNT] = {-INFINITY, -INFINITY};
    for (uint8_t i = 0; i < COUNT; ++i) {
        float value = 0;
        if (driver.latest(CHANNELS[i], value)) {
            lowest[i] = fminf(lowest[i], value);
            highest[i] = fmaxf(highest[i], value);
        }
    }
    DriverEvent e[EVENTS];
    const uint32_t n = events.read(e, EVENTS);
    for (uint32_t k = 0; k < n; ++k) {
        const int8_t i = indexOf(e[k].source);
        if (i < 0) {
            continue;
        }
        if (e[k].type == DriverEventType::BALL_DETECTED) {
            Serial.printf("E %d %lu D\n", i, millis());
        } else if (e[k].type == DriverEventType::BALL_RELEASED) {
            Serial.printf("E %d %lu R %lu\n", i, millis(),
                          payload<DriverEventType::BALL_RELEASED>(e[k]));
        }
    }
    if (millis() - lineMs >= LINE_MS) {
        lineMs = millis();
        for (uint8_t i = 0; i < COUNT; ++i) {
            if (highest[i] < lowest[i]) {
                continue;
            }
            uint32_t heldMs = 0;
            const bool failed = (driver.failed().parts & (1u << CHANNELS[i])) != 0;
            const uint8_t state = driver.getState(CHANNELS[i], heldMs) == IrState::BALL ? 1
                                  : failed                                              ? FAILED
                                                                                        : 0;
            Serial.printf("V %u %lu %ld %ld %u\n", i, lineMs, hundredths(lowest[i]),
                          hundredths(highest[i]), state);
            lowest[i] = INFINITY;
            highest[i] = -INFINITY;
        }
    }
    while (Serial.available() > 0) {
        command(char(Serial.read()));
    }
}
