// The name of every driver event type, as a replay file and the Arcade write it, such as
// "solenoidHit" for SOLENOID_HIT. A replay recorded on the machine and a run recorded in the
// Arcade name the types alike, so either plays back on the other.
#pragma once
#include "core/event-queue.h"
#include <stddef.h>

/// The names of the driver event types, in the order of DriverEventType.
inline constexpr const char* DRIVER_EVENT_NAMES[] = {
    "deviceFailed",   "deviceRecovered", "touchDown",    "touchMoved",
    "touchHeld",      "touchUp",         "soundEnded",   "ballDrained",
    "toggleSwitched", "rotorMoved",      "rotorStopped", "solenoidHit",
    "contactClosed",  "flipperButton",   "ballDetected", "ballReleased",
};

/// How many names DRIVER_EVENT_NAMES holds.
inline constexpr size_t DRIVER_EVENT_NAME_COUNT =
    sizeof DRIVER_EVENT_NAMES / sizeof DRIVER_EVENT_NAMES[0];

static_assert(DRIVER_EVENT_NAME_COUNT == size_t(DriverEventType::BALL_RELEASED) + 1,
              "every driver event type has a name");

/// Gets the name of a driver event type.
///
/// @return  The name, "unknown" for a number no type has.
inline const char* driverEventName(DriverEventType type) {
    const size_t i = size_t(type);
    return i < DRIVER_EVENT_NAME_COUNT ? DRIVER_EVENT_NAMES[i] : "unknown";
}
