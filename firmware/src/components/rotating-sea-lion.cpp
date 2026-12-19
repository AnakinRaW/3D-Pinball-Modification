#include "rotating-sea-lion.h"
#include "drivers/magnetic-rotary.h"
#include <Arduino.h>

constexpr int32_t TURN_STEPS = MagneticRotaryDriver::STEPS;
constexpr int32_t DEGREES_PER_TURN = 360;
constexpr uint8_t SOURCE = 0;   // rotating-sea-lion.md: the source of SEA_LION_SHOT

/// Gets an angle in the driver's steps as whole degrees, rounded to the nearest and a half away
/// from 0.
static int32_t degreesOf(int32_t steps) {
    const int64_t scaled = int64_t(steps) * DEGREES_PER_TURN;
    const int64_t half = TURN_STEPS / 2;
    return int32_t((scaled >= 0 ? scaled + half : scaled - half) / TURN_STEPS);
}

FLASHMEM void RotatingSeaLion::begin(int32_t position) {
    rest = uint32_t(position);
    moving = false;
    dropMovement = false;
}

bool RotatingSeaLion::translate(const DriverEvent& in, PinballEvents& out) {
    out = {};
    if (in.type == DriverEventType::ROTOR_MOVED) {
        moving = true;
        return true;
    }
    if (in.type != DriverEventType::ROTOR_STOPPED) {
        return false;
    }
    const uint32_t position = payload<DriverEventType::ROTOR_STOPPED>(in);
    // The positions wrap at 32 bits, so the difference taken as a signed number is the movement.
    const int32_t steps = int32_t(position - rest);
    moving = false;
    if (dropMovement) {
        dropMovement = false;
        rest = position;
        return true;
    }
    const int32_t degrees = degreesOf(steps);
    const int32_t size = degrees < 0 ? -degrees : degrees;
    // A rest short of the set angle keeps the reference, so rocking that returns counts for
    // nothing and a slow turn in pieces adds up to one shot.
    if (degrees == 0 || size < int32_t(shotDeg)) {
        return true;
    }
    rest = position;
    const int32_t before = turns();
    turnedSteps = turnedSteps + steps;
    const int32_t after = turns();
    // A turn counts only when the shot carries the sea lion a further turn away from where it
    // stood at reset(), so a shot back never completes the turn it undoes.
    completed = (after < 0 ? -after : after) > (before < 0 ? -before : before);
    shot = {in.time, EventType::SEA_LION_SHOT, SOURCE, uint32_t(degrees)};
    out = {&shot, 1};
    return true;
}

int32_t RotatingSeaLion::turns() const {
    return turnedSteps / TURN_STEPS;
}

void RotatingSeaLion::reset() {
    turnedSteps = 0;
    completed = false;
    dropMovement = moving;
}
