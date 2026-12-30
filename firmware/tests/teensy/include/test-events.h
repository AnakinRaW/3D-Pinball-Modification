// What the test programs read from the firmware's events: the device monitor's reports, and the
// events a test drops before it starts to watch.
#pragma once
#include <Arduino.h>
#include "core/device-monitor.h"
#include "core/event-queue.h"

namespace test {

/// Drops every event that waits.
inline void dropEvents() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
}

/// Gets whether an event is the device monitor's report about a device.
inline bool isFault(const DriverEvent& e, Device device) {
    const bool report =
        e.type == DriverEventType::DEVICE_FAILED || e.type == DriverEventType::DEVICE_RECOVERED;
    return report && faultDevice(e.source) == device;
}

/// Waits for the device monitor's next report about a device and drops the events before it.
/// @param e  Receives the report.
/// @return   false when none came within @p timeoutMs.
inline bool nextFault(DriverEvent& e, Device device, uint32_t timeoutMs) {
    const uint32_t t0 = millis();
    while (millis() - t0 < timeoutMs) {
        if (events.read(&e, 1) == 1 && isFault(e, device)) {
            return true;
        }
        delay(1);
    }
    return false;
}

}   // namespace test
