// Reports how far the sea lion rod turns. The driver reads the AS5600 on the rod's end through the
// I²C bus every driver tick, adds up the steps between two readings and publishes the position
// whenever the rod moves and once it comes to rest. The reads run in the background, so no caller
// ever waits for the sensor.
//
// The driver also tells at the start whether the magnet sits at the right gap. It reports the
// sensor failed when the sensor is missing at the start or stops answering later.
//
// Design: docs/firmware/drivers/magnetic-rotary.md.
#pragma once
#include <Arduino.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"

/// What the AS5600 said about the magnet at begin().
struct MagnetState {
    bool detected;    // a magnet is there
    bool tooWeak;     // the gain is at its maximum, so the magnet is too far away
    bool tooStrong;   // the gain is at its minimum, so the magnet is too close
    uint8_t agc;      // the gain the AS5600 settled on, 0 to 128, lower for a stronger field
};

class MagneticRotaryDriver : public Driver {
public:
    static constexpr int32_t STEPS = 4096;   // AS5600 datasheet: 12 bits to a turn
    /// The steps between two published positions.
    static constexpr int32_t DEAD_STEPS = 12;   // magnetic-rotary model: n_dead
    /// The reads within DEAD_STEPS that count as a rest.
    static constexpr uint32_t STILL_READS = 4;   // magnetic-rotary model: n_still
    /// The time without a working read after which the sensor counts as failed.
    static constexpr uint32_t FAIL_MS = 1000;   // magnetic-rotary model: t_fail
    static constexpr uint8_t SENSOR = 0;        // the source of the events, the build's one sensor

    /// Creates a driver that reads the AS5600 on @p bus.
    ///
    /// @param bus     The I²C bus of the AS5600.
    /// @param queue   The event queue that begin() attaches ROTOR_MOVED and ROTOR_STOPPED to.
    /// @param ticker  The driver tick that begin() attaches the reads to.
    MagneticRotaryDriver(io::I2cBus& bus, EventQueue& queue, DriverTick& ticker);

    /// Reads what the AS5600 says about the magnet and the rod's first angle, and starts reading
    /// the angle every driver tick.
    ///
    /// From then on the driver publishes ROTOR_MOVED once the position lies DEAD_STEPS from the
    /// position last published, and ROTOR_STOPPED once a movement has stayed within DEAD_STEPS for
    /// STILL_READS reads. Each event carries the position. An event that finds the queue full is
    /// sent after a later read, with the position the driver has by then. Without a magnet the
    /// driver reads on and publishes nothing. A second call returns what the first returned.
    ///
    /// @return  False when the AS5600 does not answer, the event queue takes no further queue or
    ///          the driver tick is full. A silent AS5600 then counts as failed, see failed().
    /// @note    The main task calls it before the main loop. It waits for three transfers on the
    ///          bus.
    bool begin() override;

    /// Gets the steps the rod has turned since begin(), STEPS to a turn.
    ///
    /// The count rises in the direction the module's DIR switch counts up. It wraps as a uint32_t
    /// would, so two positions are compared as int32_t(a - b).
    ///
    /// @return  0 before begin(), after a failed begin() and without a magnet.
    /// @note    Any task may call it.
    int32_t position() const { return int32_t(steps); }

    /// Gets what the AS5600 said about the magnet at begin().
    ///
    /// @return  All false and a gain of 0 before begin() and after a failed begin().
    MagnetState magnet() const { return found; }

    /// Gets part 0 as failed from a begin() the AS5600 did not answer on, or once no read has
    /// worked for FAIL_MS since begin() succeeded.
    ///
    /// A sensor silent at begin() stays failed until the next start. After a successful begin()
    /// the part works again with the next working read. The code holds the LPI2C error flags of
    /// the last failed read.
    Fault failed() const override;

private:
    /// Ends a read in the bus's interrupt: adds the step since the last reading and publishes.
    ///
    /// @param errors  The controller's error flags, 0 when the read worked.
    void done(uint32_t errors);

    /// Publishes the position once it lies DEAD_STEPS from the one last published, and the rest
    /// once a movement has stayed within DEAD_STEPS for STILL_READS reads.
    ///
    /// @param now  The end of the read, from nowUs().
    void report(uint32_t now);

    /// The events of eight reads at one event each, a power of two. A longer stall of the main
    /// loop loses no movement, since the next event carries the whole position
    static constexpr uint32_t QUEUE_DEPTH = 8;
    static constexpr uint8_t ANGLE_BYTES = 2;

    io::I2cBus& bus;
    EventQueue& queue;
    DriverTick& ticker;
    uint8_t statusByte = 0;
    uint8_t agcByte = 0;
    uint8_t angleBytes[ANGLE_BYTES] = {};   // RAW ANGLE, high byte first
    io::I2cTransfer readStatus;
    io::I2cTransfer readAgc;
    io::I2cTransfer pointAtAngle;   // writes the pointer to RAW ANGLE and reads the first angle
    io::I2cTransfer readAngle;      // reads RAW ANGLE, where the pointer stays
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;

    bool begun = false;
    volatile bool begunOk = false;   // the driver tick reads it
    bool missing = false;            // the AS5600 did not answer at begin()
    MagnetState found = {};
    volatile uint32_t steps = 0;        // the position, moved by the bus's interrupt
    volatile uint32_t lastGoodUs = 0;   // nowUs() at the end of the last working read
    volatile uint32_t lastErrors = 0;   // the error flags of the last failed read

    // what the bus's interrupt alone keeps about the rod
    uint16_t lastAngle = 0;    // the angle of the last working read
    uint32_t published = 0;    // the position the last event carried
    bool failing = false;      // the last read failed
    bool moving = false;       // a ROTOR_MOVED has gone out since the last ROTOR_STOPPED
    uint32_t stillReads = 0;   // the reads within DEAD_STEPS since the last ROTOR_MOVED
};
