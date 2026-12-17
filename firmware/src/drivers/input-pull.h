// Switches the Teensy's pull resistor on an input pin that a driver watches with an interrupt. With
// nothing wired to the pin, the pull alone sets its level, so a computer fakes the sensor behind
// the pin on the bench, and the pin's interrupt sees the change as from the sensor.
#pragma once
#include <stdint.h>

/// The pull on a watched input.
enum class InputPull : uint8_t {
    NONE,   // no pull, as the driver sets the pin up
    UP,     // the Teensy's pull-up
    DOWN,   // the Teensy's pull-down
};

/// Sets the pull of a watched input pin.
///
/// The pin stays an input and keeps its hysteresis, which attachInterrupt() turned on, and its
/// interrupt.
///
/// @param pin   The pin.
/// @param pull  The pull. NONE sets the pin up as the driver did.
void pullInput(uint8_t pin, InputPull pull);
