#include "backlight.h"
#include "logging/debug-log.h"

constexpr uint8_t PIN = 5;   // pin-assignment.md: Backlight
/// The steps of the period that set() rounds to, as analogWrite() takes them at 12 bits.
constexpr uint32_t DUTY_BITS = 12;
constexpr uint32_t DUTY_STEPS = 1u << DUTY_BITS;

void Backlight::switchOff() {
    // The level goes into the pin's output first, so the pin shows high the moment pinMode() hands
    // it from the timer to the plain output.
    digitalWriteFast(PIN, HIGH);
    pinMode(PIN, OUTPUT);
}

bool Backlight::begin() {
    if (begun) {
        return true;
    }
    analogWriteFrequency(PIN, float(PWM_HZ));
    switchOff();
    percent = 0;
    begun = true;
    return true;
}

void Backlight::set(uint8_t requested) {
    if (!begun) {
        DEBUG_LOG("Backlight::set: %u %% before begin()\n", requested);
        return;
    }
    percent = requested > FULL_PERCENT ? FULL_PERCENT : requested;
    // The two ends take the plain output, since the timer's longest high time still ends one count
    // before its period does.
    if (percent == 0) {
        switchOff();
        return;
    }
    if (percent == FULL_PERCENT) {
        digitalWriteFast(PIN, LOW);
        pinMode(PIN, OUTPUT);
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
    analogWrite(PIN, static_cast<int>(duty));   // duty is below DUTY_STEPS
    analogWriteResolution(oldBits);
    interrupts();
}
