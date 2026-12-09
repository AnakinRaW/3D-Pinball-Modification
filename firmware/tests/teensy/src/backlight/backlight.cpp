// Tests on the Teensy whether the backlight driver hands its pin to FlexPWM2.1 at the brightness
// set() asks for, and whether a person sees the screen dim.
//
//   registers  begin() sets FlexPWM2.1's period to PWM_HZ, set(25) holds channel A high for 75 %
//              of it with the pin on the timer, and 100 % and 0 % drive the pin low and high as a
//              plain output
//   dim        the screen steps from full brightness down to dark (asks at the bench)
//
// Wiring: registers needs none. dim needs the display board with Q1, R1 and R8 on the
// motherboard, and the display. The program begins no display driver, so the panel shows white,
// which makes the brightness plain to see.

#include <Arduino.h>
#include "drivers/backlight.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t PIN = 5;                // pin-assignment.md: Backlight
constexpr uint32_t SUBMODULE = 1;         // pin-assignment.md: FlexPWM2.1 channel A
constexpr uint32_t MUX_MASK = 0x7;        // IMXRT1060RM, IOMUXC: MUX_MODE in bits 0 to 2
constexpr uint32_t MUX_PWM = 1;           // the core's pwm.c: pin 5, FLEXPWM2_PWMA01 at ALT1
constexpr uint32_t MUX_GPIO = 5;          // the core's digital.c: pinMode() selects ALT5
constexpr uint32_t DUTY_STEPS = 4096;     // the 12-bit steps set() hands the timer
constexpr uint32_t QUARTER_DARK = 3072;   // 25 %: 75 % of 4096 steps high
constexpr uint8_t DIM_STEPS[] = {100, 50, 20, 5, 0};   // dim: the brightness of each step
constexpr uint32_t DIM_STEP_MS = 2000;
constexpr uint32_t US_PER_S = 1000000;
constexpr uint32_t ASK_TIMEOUT_MS = 60000;
constexpr uint32_t REGISTERS_LIMIT_S = 5;
constexpr uint32_t BENCH_LIMIT_S = 120;
constexpr size_t TEXT = 96;

using test::backlight;

// Gets the pin's MUX_MODE.
static uint32_t mux() {
    return *portConfigRegister(PIN) & MUX_MASK;
}

// Checks that the pin is a plain output at a level, and fails the test otherwise.
static bool plain(uint8_t level, const char* what) {
    if (mux() != MUX_GPIO || digitalReadFast(PIN) != level) {
        char seen[TEXT];
        snprintf(seen, sizeof seen, "%s: mux %lu, level %u", what, mux(), digitalReadFast(PIN));
        char wanted[TEXT];
        snprintf(wanted, sizeof wanted, "mux %lu, level %u", MUX_GPIO, level);
        test::fail(seen, wanted);
        return false;
    }
    return true;
}

static void testRegisters() {
    if (!backlight.begin()) {
        test::fail("begin() false", "true");
        return;
    }
    if (!plain(HIGH, "after begin()")) {
        return;
    }
    const uint8_t quarter = Backlight::FULL_PERCENT / 4;
    backlight.set(quarter);
    // The timer loads VAL1 and VAL3 at the end of the running period.
    delayMicroseconds(2 * US_PER_S / Backlight::PWM_HZ);
    const IMXRT_FLEXPWM_t& pwm = IMXRT_FLEXPWM2;
    const uint32_t period = uint32_t(pwm.SM[SUBMODULE].VAL1) + 1;
    const uint32_t wantedPeriod = F_BUS_ACTUAL / Backlight::PWM_HZ;
    const uint32_t high = pwm.SM[SUBMODULE].VAL3;
    const uint32_t wantedHigh = (QUARTER_DARK * period) / DUTY_STEPS;
    const bool enabled = (pwm.OUTEN & FLEXPWM_OUTEN_PWMA_EN(1u << SUBMODULE)) != 0;
    if (period != wantedPeriod || high != wantedHigh || !enabled || mux() != MUX_PWM) {
        char seen[TEXT];
        snprintf(seen, sizeof seen, "period %lu, VAL3 %lu, PWMA %s, mux %lu", period, high,
                 enabled ? "on" : "off", mux());
        char wanted[TEXT];
        snprintf(wanted, sizeof wanted, "period %lu, VAL3 %lu, PWMA on, mux %lu", wantedPeriod,
                 wantedHigh, MUX_PWM);
        test::fail(seen, wanted);
        return;
    }
    backlight.set(Backlight::FULL_PERCENT);
    if (!plain(LOW, "set(100)")) {
        return;
    }
    backlight.set(0);
    if (!plain(HIGH, "set(0)")) {
        return;
    }
    test::pass();
}

static void testDim() {
    if (!backlight.begin()) {
        test::fail("begin() false", "true");
        return;
    }
    test::step("watch the screen: it steps from full brightness through 50, 20 and 5 % to dark");
    for (uint8_t percent : DIM_STEPS) {
        backlight.set(percent);
        delay(DIM_STEP_MS);
    }
    backlight.set(Backlight::FULL_PERCENT);
    const test::Answer a =
        test::ask("Did the screen get dimmer at each step without flicker, and go dark at the end?",
                  ASK_TIMEOUT_MS);
    if (a == test::Answer::YES) {
        test::pass();
    } else {
        test::fail(a == test::Answer::NO ? "answered no" : "no answer", "yes");
    }
}

static const Test TESTS[] = {
    {"backlight.registers", RunsOn::TEENSY, REGISTERS_LIMIT_S, REGISTERS_LIMIT_S, testRegisters,
     nullptr},
    {"backlight.dim", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testDim, nullptr},
};

extern const Program BACKLIGHT = {TESTS, sizeof TESTS / sizeof TESTS[0]};
