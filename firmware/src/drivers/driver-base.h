// What every driver shares: the Driver interface, the Fault a driver reports, the FaultSource the
// device monitor asks for it and the driver tick.
//
// driverTick is the one DriverTick every driver attaches to.
//
// Design: docs/firmware/driver-design.md and docs/firmware/error-handling.md.
#pragma once
#include <Arduino.h>
#include <IntervalTimer.h>

using PartMask = uint16_t;

struct Fault {
    PartMask parts;   // one bit per failed part
    uint32_t code;    // the driver's error code, 0 for a driver without error codes
};

/// Anything that reports failed parts of a device to the device monitor, such as a driver.
class FaultSource {
public:
    /// Gets which parts of the device have failed.
    ///
    /// The default reports none, for a source that notes no fault.
    ///
    /// @note  The device monitor calls it on the driver tick, so it only reads and never waits.
    virtual Fault failed() const { return {}; }
};

class Driver : public FaultSource {
public:
    /// Sets the driver up.
    ///
    /// @return  False when the setup fails.
    virtual bool begin() = 0;
};

/// One IntervalTimer, shared by every driver that needs a regular period.
class DriverTick {
public:
    using Callback = teensy::inplace_function<void(void), 16>;   // a lambda capturing this fits

    static constexpr uint32_t PERIOD_US = 5000;   // driver-design.md: the tick's period
    static constexpr uint8_t SLOTS = 8;           // the callbacks it runs at most

    /// Runs @p fn every @p periodUs.
    ///
    /// The first call starts the timer.
    ///
    /// @param fn        The function to run.
    /// @param periodUs  The period in microseconds, a multiple of PERIOD_US.
    /// @return          False when every slot is taken, @p periodUs is no multiple of PERIOD_US
    ///                  or no IntervalTimer is free.
    /// @note            Before the main loop only.
    bool attach(Callback fn, uint32_t periodUs);

private:
    static constexpr uint8_t PRIORITY = 96;   // general-design.md: the driver tick's row

    struct Slot {
        Callback fn;
        uint32_t every;
        uint32_t left;
    };

    /// Counts every slot down and runs the ones that are due.
    ///
    /// @note  Runs in the IntervalTimer's interrupt.
    void tick();

    IntervalTimer timer;
    Slot slots[SLOTS];
    volatile uint8_t count = 0;
};

extern DriverTick driverTick;
