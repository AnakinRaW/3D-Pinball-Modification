#include "backlight.h"
#include "core/pins.h"
#include "logging/debug-log.h"
#include <math.h>

/// The steps of the period that set() rounds to, as analogWrite() takes them at 12 bits.
constexpr uint32_t DUTY_BITS = 12;
constexpr uint32_t DUTY_STEPS = 1u << DUTY_BITS;

void Backlight::switchOff() {
    // The level goes into the pin's output first, so the pin shows high the moment pinMode() hands
    // it from the timer to the plain output.
    digitalWriteFast(pins::BACKLIGHT, HIGH);
    pinMode(pins::BACKLIGHT, OUTPUT);
}

bool Backlight::begin() {
    if (begun) {
        return true;
    }
    analogWriteFrequency(pins::BACKLIGHT, float(PWM_HZ));
    switchOff();
    percent = 0;
    begun = true;
    return true;
}

void Backlight::setLevel(float level) {
    // The comparisons are written so that a level that is no number counts as LEVEL_MIN.
    const float held = level > LEVEL_MAX ? LEVEL_MAX : (level >= LEVEL_MIN ? level : LEVEL_MIN);
    if (held != level) {
        DEBUG_LOG("Backlight::setLevel: a level outside its range, held at its nearer end\n");
    }
    const float span = float(FULL_PERCENT - FLOOR_PERCENT);
    set(uint8_t(lroundf(float(FLOOR_PERCENT) + held * span)));
}

void Backlight::set(uint8_t requested) {
    if (!begun) {
        DEBUG_LOG("Backlight::set: %u %% before begin()\n", requested);
        return;
    }
    if (requested > FULL_PERCENT) {
        DEBUG_LOG("Backlight::set: %u %% held at %u %%\n", requested, FULL_PERCENT);
    }
    percent = requested > FULL_PERCENT ? FULL_PERCENT : requested;
    // The two ends take the plain output, since the timer's longest high time still ends one count
    // before its period does.
    if (percent == 0) {
        switchOff();
        return;
    }
    if (percent == FULL_PERCENT) {
        digitalWriteFast(pins::BACKLIGHT, LOW);
        pinMode(pins::BACKLIGHT, OUTPUT);
        return;
    }
    // A high pin turns the backlight off, so the timer holds the pin high for the share of the
    // period that stays dark.
    const uint32_t dark = FULL_PERCENT - percent;
    const uint32_t duty = (dark * DUTY_STEPS + FULL_PERCENT / 2) / FULL_PERCENT;
    // analogWrite()'s resolution is one setting for every pin, so it is set and put back with
    // interrupts off.
    noInterrupts();
    const uint32_t oldBits = analogWriteResolution(DUTY_BITS);
    analogWrite(pins::BACKLIGHT, static_cast<int>(duty));   // duty is below DUTY_STEPS
    analogWriteResolution(oldBits);
    interrupts();
}
